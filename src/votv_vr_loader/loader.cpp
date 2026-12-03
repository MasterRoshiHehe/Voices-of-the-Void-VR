// VotV VR loader: starts the VR mod (UEVR + our plugins/scripts) from a UE4SS mod, so r2modman "Start modded"
// runs VR + all Thunderstore mods with no .bat and no injector.
//
// UE4SS loads Mods/<name>/dlls/main.dll and calls start_mod(). We return nullptr (UE4SS then treats the mod as
// "not started" and never calls into it: CppMod.cpp guards every call with `if (m_mod)`), so this file does not
// depend on any UE4SS header or version. start_mod only starts one worker thread, which does what UEVRInjector
// does (UEVR-Frontend MainWindow.xaml.cs): load <runtime>.dll, then UEVRBackend.dll, into this process.
//
// Files next to this mod (Mods/<name>/):
//   dlls/main.dll        this file
//   UEVR/                UEVRBackend.dll, openxr_loader.dll, openvr_api.dll (UEVR 1.05, MIT)
//   profile/             copied over %APPDATA%\UnrealVRMod\<exe>\ each start (scripts\, plugins\)
//   profile_seed/        copied only where the file is missing (config.txt: first-run UEVR settings)
//   votv_vr.txt          settings (below); votv_vr_loader.log is written here
// votv_vr.txt keys: enabled=1, delay_s=15 (after the game window appears, as the launcher), runtime=openxr|openvr,
//   uevr_dir=<path> (default <mod>\UEVR), profile_dir=<path> (default <mod>\profile),
//   dev_repo=<dev folder> (dev only: take UEVR, scripts and built plugins live from there; set by pack-thunderstore.ps1).
// If the process has VOTVVR_INJECTOR=1 (Play-VOTV-VR.bat injects itself) or UEVR is already loaded, it does nothing.
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <chrono>
#include <cstdio>
#include <cstdarg>

namespace fs = std::filesystem;

static fs::path g_mod_dir;
static FILE* g_log = nullptr;

static void logf(const char* fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a);
    fputc('\n', g_log); fflush(g_log);
}

static std::map<std::string, std::string> read_kv(const fs::path& p) {
    std::map<std::string, std::string> kv;
    std::ifstream f(p);
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string s) {
            while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t')) s.pop_back();
            size_t i = 0; while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
            return s.substr(i);
        };
        kv[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return kv;
}

static fs::path persistent_dir() {
    // Same folder UEVR uses: %APPDATA%\UnrealVRMod\<exe stem> (UEVR Framework::get_persistent_dir).
    wchar_t appdata[MAX_PATH]{};
    SHGetSpecialFolderPathW(nullptr, appdata, CSIDL_APPDATA, FALSE);
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return fs::path(appdata) / L"UnrealVRMod" / fs::path(exe).stem();
}

static int copy_tree(const fs::path& src, const fs::path& dst, bool overwrite) {
    int n = 0;
    std::error_code ec;
    if (!fs::exists(src, ec)) return 0;
    for (auto& e : fs::recursive_directory_iterator(src, ec)) {
        if (!e.is_regular_file()) continue;
        auto rel = fs::relative(e.path(), src, ec);
        auto to = dst / rel;
        if (!overwrite && fs::exists(to, ec)) continue;
        fs::create_directories(to.parent_path(), ec);
        if (fs::copy_file(e.path(), to, fs::copy_options::overwrite_existing, ec)) ++n;
        else logf("could not copy %s: %s", rel.string().c_str(), ec.message().c_str());
    }
    return n;
}

static void set_runtime(const fs::path& cfg, const std::string& dll) {
    // UEVR reads Frontend_RequestedRuntime from its config.txt (VR.cpp initialize_openvr); the injector writes it.
    std::ifstream in(cfg);
    std::string all, line; bool found = false;
    while (std::getline(in, line)) {
        if (line.rfind("Frontend_RequestedRuntime=", 0) == 0) { line = "Frontend_RequestedRuntime=" + dll; found = true; }
        all += line + "\n";
    }
    in.close();
    if (!found) all += "Frontend_RequestedRuntime=" + dll + "\n";
    std::ofstream out(cfg, std::ios::trunc);
    out << all;
}

struct FindWin { DWORD pid; HWND hwnd; };
static BOOL CALLBACK enum_cb(HWND h, LPARAM lp) {
    auto* f = reinterpret_cast<FindWin*>(lp);
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid != f->pid || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t cls[64]{}; GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"UnrealWindow") != 0) return TRUE;
    f->hwnd = h; return FALSE;
}

static void worker() {
    auto kv = read_kv(g_mod_dir / "votv_vr.txt");
    auto get = [&](const char* k, const char* d) { auto it = kv.find(k); return it == kv.end() ? std::string(d) : it->second; };
    if (get("enabled", "1") == "0") { logf("VR not started: enabled=0 in votv_vr.txt"); return; }
    char env[8]{};
    if (GetEnvironmentVariableA("VOTVVR_INJECTOR", env, sizeof env) && env[0] == '1') {
        logf("VR not started here: Play-VOTV-VR.bat started the game and injects UEVR itself (VOTVVR_INJECTOR=1)");
        return;
    }
    if (GetModuleHandleW(L"UEVRBackend.dll")) { logf("VR not started here: UEVR is already loaded"); return; }

    // dev_repo=<VR mod dev folder>: use that folder's current UEVR, scripts and built plugins, so every build there
    // is live on the next Start modded (no re-import). Players' packages have no dev_repo.
    fs::path dev = get("dev_repo", "");
    fs::path uevr = !get("uevr_dir", "").empty() ? fs::path(get("uevr_dir", ""))
                  : !dev.empty() ? dev / "tools" / "UEVR" / "1.05" / "UEVR" : g_mod_dir / "UEVR";
    fs::path prof_src = get("profile_dir", "").empty() ? g_mod_dir / "profile" : fs::path(get("profile_dir", ""));
    int dev_files = 0;
    if (!dev.empty()) {
        auto pd = persistent_dir();
        std::error_code e2;
        fs::create_directories(pd / "plugins", e2);
        dev_files += copy_tree(dev / "profile" / "VotV-Win64-Shipping" / "scripts", pd / "scripts", true);
        for (const wchar_t* p : {L"votv_controls", L"votv_pointer"}) {
            auto from = dev / "build" / p / (std::wstring(p) + L".dll");
            if (fs::copy_file(from, pd / "plugins" / (std::wstring(p) + L".dll"), fs::copy_options::overwrite_existing, e2)) ++dev_files;
            else logf("dev: could not copy %s: %s", from.string().c_str(), e2.message().c_str());
        }
        logf("dev: %d files taken from %s (scripts + built plugins)", dev_files, dev.string().c_str());
    }
    bool xr = get("runtime", "openxr") != "openvr";
    const char* rt = xr ? "openxr_loader.dll" : "openvr_api.dll";
    int delay = atoi(get("delay_s", "15").c_str());
    auto pdir = persistent_dir();
    std::error_code ec;
    fs::create_directories(pdir, ec);
    int seeded = copy_tree(g_mod_dir / "profile_seed", pdir, false);
    int synced = copy_tree(prof_src, pdir, true);
    set_runtime(pdir / "config.txt", rt);
    logf("settings: runtime=%s delay_s=%d uevr_dir=%s profile=%s -> %s (%d files updated, %d first-run files added)",
         rt, delay, uevr.string().c_str(), prof_src.string().c_str(), pdir.string().c_str(), synced, seeded);

    FindWin f{GetCurrentProcessId(), nullptr};
    auto t0 = std::chrono::steady_clock::now();
    while (!f.hwnd) {
        EnumWindows(enum_cb, reinterpret_cast<LPARAM>(&f));
        if (f.hwnd) break;
        if (std::chrono::steady_clock::now() - t0 > std::chrono::minutes(3)) { logf("VR not started: no game window after 3 minutes"); return; }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    logf("game window is up; starting VR in %d s (same wait as the launcher)", delay);
    std::this_thread::sleep_for(std::chrono::seconds(delay));

    auto rt_path = uevr / rt;
    HMODULE m1 = LoadLibraryW(rt_path.c_str());
    if (!m1) { logf("VR not started: could not load %s (error %lu)", rt_path.string().c_str(), GetLastError()); return; }
    auto be = uevr / "UEVRBackend.dll";
    HMODULE m2 = LoadLibraryW(be.c_str());
    if (!m2) { logf("VR not started: could not load %s (error %lu)", be.string().c_str(), GetLastError()); return; }
    logf("UEVR loaded (%s + UEVRBackend.dll); its own log: %s", rt, (pdir / "log.txt").string().c_str());
}

extern "C" __declspec(dllexport) void* start_mod() {
    static bool started = false;
    if (started) return nullptr;
    started = true;
    // Two copies of this mod in one profile (imported zip + dev folder): only the first one runs.
    CreateMutexW(nullptr, FALSE, (L"VotVVR_Loader_" + std::to_wstring(GetCurrentProcessId())).c_str());
    if (GetLastError() == ERROR_ALREADY_EXISTS) return nullptr;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&start_mod), &self);
    wchar_t p[MAX_PATH]{};
    GetModuleFileNameW(self, p, MAX_PATH);
    g_mod_dir = fs::path(p).parent_path().parent_path();   // Mods/<name>/dlls/main.dll -> Mods/<name>
    g_log = _wfopen((g_mod_dir / L"votv_vr_loader.log").c_str(), L"w");
    logf("VotV VR loader started by UE4SS (mod folder %s)", g_mod_dir.string().c_str());
    std::thread(worker).detach();
    return nullptr;   // UE4SS: "not started", no further calls into this DLL
}

extern "C" __declspec(dllexport) void uninstall_mod(void*) {}
