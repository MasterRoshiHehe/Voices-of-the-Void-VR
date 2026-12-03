// VOTV VR: Claude on an in-game computer screen, the Windows side: find (or start) the Claude desktop app's window,
// size it to the in-game screen's shape, copy its picture on its own thread, and drive the real mouse in it.
// Ported from the Sims 4 VR mod's claudescreen.cpp (handoff section 9A): PrintWindow with PW_RENDERFULLCONTENT (works
// with the window behind the game), BitBlt fallback after 15 black pictures, mouse cursor drawn into the picture,
// COLORONCOLOR scaling, paced, stops when the screen is closed. Only the window of the process named claude.exe is
// ever read (nothing else on the desktop), keys are never read or logged, nothing goes over the network.
#pragma once
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace claudecap {

struct DpiScope {
    DPI_AWARENESS_CONTEXT old = nullptr;
    DpiScope() { old = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); }
    ~DpiScope() { if (old) SetThreadDpiAwarenessContext(old); }
};

inline std::wstring exe_name_of(HWND h) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    std::wstring out;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t buf[MAX_PATH]; DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, buf, &n)) { out = buf; auto s = out.find_last_of(L"\\/"); if (s != std::wstring::npos) out = out.substr(s + 1); }
        CloseHandle(p);
    }
    return out;
}

// Largest visible, unowned, titled top-level window of the process named `exe` (minimised ones count, last).
inline HWND find_app_window(const std::wstring& exe) {
    struct Ctx { const std::wstring* exe; HWND best; long long area; bool best_min; } c{&exe, nullptr, -1, true};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = (Ctx*)lp;
        if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) != nullptr || GetWindowTextLengthW(h) == 0) return TRUE;
        if (_wcsicmp(exe_name_of(h).c_str(), c->exe->c_str()) != 0) return TRUE;
        RECT r{}; GetWindowRect(h, &r);
        const bool mn = IsIconic(h) != 0;
        const long long a = (long long)(r.right - r.left) * (r.bottom - r.top);
        if (a < 200 * 150 && !mn) return TRUE;
        if (c->best == nullptr || (c->best_min && !mn) || (mn == c->best_min && a > c->area)) { c->best = h; c->area = a; c->best_min = mn; }
        return TRUE;
    }, (LPARAM)&c);
    return c.best;
}

class Capture {
public:
    ~Capture() { stop(); }

    // Start (or resize) the capture: picture w x h pixels, fps pictures a second.
    void start(int w, int h, int fps) {
        want_w_ = w; want_h_ = h; fps_ = std::clamp(fps, 2, 60);
        if (running_) return;
        running_ = true;
        th_ = std::thread([this] { run(); });
    }
    // Stop capturing; the window gets its old size and place back.
    void stop() {
        if (!running_) return;
        running_ = false;
        if (th_.joinable()) th_.join();
    }
    bool running() const { return running_; }
    HWND window() const { return hwnd_.load(); }

    // Messages from the capture thread, taken on the game thread (the mod's log isn't thread-safe).
    void drain(std::vector<std::string>& out) { std::scoped_lock lk(msg_mtx_); while (!msgs_.empty()) { out.push_back(msgs_.front()); msgs_.pop_front(); } }

    // Newest picture (BGRA, top-down, alpha 255). Calls f(data, w, h) under the lock when it is newer than seq.
    template <class F> bool with_frame(uint64_t& seq, F&& f) {
        std::scoped_lock lk(frame_mtx_);
        if (frame_seq_ == seq || frame_.empty()) return false;
        f(frame_.data(), frame_w_, frame_h_);
        seq = frame_seq_;
        return true;
    }

    // ---- input into the real window (game thread) ----
    // Laser at u, v (0..1 from the top-left of the picture) -> the real cursor over that point of the window.
    bool point(float u, float v) {
        HWND h = hwnd_.load();
        if (h == nullptr || !IsWindow(h)) return false;
        DpiScope dpi;
        RECT rc{}; GetClientRect(h, &rc);
        POINT pt{(LONG)std::lround(std::clamp(u, 0.f, 1.f) * (rc.right - 1)), (LONG)std::lround(std::clamp(v, 0.f, 1.f) * (rc.bottom - 1))};
        ClientToScreen(h, &pt);
        POINT cur{}; GetCursorPos(&cur);
        if (std::abs(cur.x - pt.x) <= 1 && std::abs(cur.y - pt.y) <= 1) return true;
        return SetCursorPos(pt.x, pt.y) != 0;
    }
    static bool button(bool left, bool down) {
        INPUT in{}; in.type = INPUT_MOUSE;
        in.mi.dwFlags = left ? (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP) : (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);
        return SendInput(1, &in, sizeof(in)) == 1;
    }
    static bool wheel(int delta) {
        if (delta == 0) return true;
        INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_WHEEL; in.mi.mouseData = (DWORD)delta;
        return SendInput(1, &in, sizeof(in)) == 1;
    }
    // Keep the real mouse inside the Claude window while it has the front (as the Sims 4 mod): a game window that locked
    // the cursor to itself would otherwise keep every laser move and click out of Claude.
    void clip(bool on) {
        DpiScope dpi;
        HWND h = hwnd_.load();
        RECT before{}; GetClipCursor(&before);
        RECT r{};
        if (on && h != nullptr && IsWindow(h)) { GetClientRect(h, &r); POINT a{0, 0}, b{r.right, r.bottom}; ClientToScreen(h, &a); ClientToScreen(h, &b); r = {a.x, a.y, b.x, b.y}; ClipCursor(&r); }
        else ClipCursor(nullptr);
        RECT after{}; GetClipCursor(&after);
        say("claude screen: mouse %s (cursor area was %ld,%ld..%ld,%ld, now %ld,%ld..%ld,%ld)", on ? "kept inside Claude" : "free again",
            before.left, before.top, before.right, before.bottom, after.left, after.top, after.right, after.bottom);
    }
    // Where a click at u, v lands: wanted point, real cursor, which program's window is under it, the front window's program.
    std::string where(float u, float v) {
        DpiScope dpi;
        HWND h = hwnd_.load();
        RECT rc{}; if (h) GetClientRect(h, &rc);
        POINT want{(LONG)std::lround(u * (rc.right - 1)), (LONG)std::lround(v * (rc.bottom - 1))};
        if (h) ClientToScreen(h, &want);
        POINT cur{}; GetCursorPos(&cur);
        HWND under = WindowFromPoint(cur), fg = GetForegroundWindow();
        auto nm = [](HWND w) { std::wstring n = w ? exe_name_of(GetAncestor(w, GA_ROOT)) : L"none"; return std::string(n.begin(), n.end()); };
        char b[300];
        snprintf(b, sizeof b, "u %.2f v %.2f: wanted %ld,%ld, cursor at %ld,%ld, under it %s%s, front %s", u, v, want.x, want.y, cur.x, cur.y, nm(under).c_str(),
                 under && GetAncestor(under, GA_ROOT) == h ? " (the Claude window)" : " (NOT the Claude window)", nm(fg).c_str());
        return b;
    }
    bool foreground() const { HWND h = hwnd_.load(); return h != nullptr && GetForegroundWindow() == h; }

    // Bring a window to the front. Windows lets the foreground process do it directly; from the background the input
    // threads are attached first (Sims 4 log 692: SetForegroundWindow alone was refused).
    static bool to_front(HWND h, std::string& how) {
        if (h == nullptr || !IsWindow(h)) { how = "no window"; return false; }
        if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
        if (SetForegroundWindow(h) && GetForegroundWindow() == h) { how = "direct"; return true; }
        HWND fg = GetForegroundWindow();
        const DWORD me = GetCurrentThreadId(), other = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        const bool att = other != 0 && other != me && AttachThreadInput(me, other, TRUE);
        BringWindowToTop(h);
        SetForegroundWindow(h);
        if (att) AttachThreadInput(me, other, FALSE);
        const bool ok = GetForegroundWindow() == h;
        how = ok ? "attached input" : "refused by Windows";
        return ok;
    }

private:
    std::atomic<bool> running_{false};
    std::atomic<int> want_w_{1280}, want_h_{800}, fps_{15};
    std::atomic<HWND> hwnd_{nullptr};
    std::thread th_;
    std::mutex frame_mtx_, msg_mtx_;
    std::vector<uint32_t> frame_;
    int frame_w_ = 0, frame_h_ = 0;
    uint64_t frame_seq_ = 0;
    std::deque<std::string> msgs_;

    void say(const char* fmt, ...) {
        char b[400];
        va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
        std::scoped_lock lk(msg_mtx_);
        if (msgs_.size() < 50) msgs_.push_back(b);
    }

    static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    // The Claude desktop app's usual install path, else its claude:// link (the app registers it).
    void launch() {
        wchar_t la[MAX_PATH]{};
        GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
        std::wstring exe = std::wstring(la) + L"\\AnthropicClaude\\claude.exe";
        if (GetFileAttributesW(exe.c_str()) != INVALID_FILE_ATTRIBUTES) {
            const auto r = (INT_PTR)ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNOACTIVATE);
            say("claude screen: Claude app not open, starting it (%%LOCALAPPDATA%%\\AnthropicClaude\\claude.exe): %s", r > 32 ? "ok" : "FAILED");
            return;
        }
        const auto r = (INT_PTR)ShellExecuteW(nullptr, L"open", L"claude://", nullptr, nullptr, SW_SHOWNOACTIVATE);
        say("claude screen: Claude app not open and not at the usual path, opening claude:// instead: %s", r > 32 ? "ok" : "FAILED (is the Claude desktop app installed?)");
    }

    void run() {
        DpiScope dpi;
        WINDOWPLACEMENT saved{}; saved.length = sizeof saved;
        HWND placed = nullptr;
        int placed_w = 0, placed_h = 0;
        bool launched = false, warned = false;
        double launch_t = 0, stat_t = now_ms();
        int black = 0, n_pics = 0;
        bool bitblt = false;
        double cost_sum = 0, cost_max = 0;
        HDC screen = GetDC(nullptr);
        HDC src_dc = CreateCompatibleDC(screen), dst_dc = CreateCompatibleDC(screen);
        HBITMAP src_bmp = nullptr, dst_bmp = nullptr;
        void *src_px = nullptr, *dst_px = nullptr;
        int src_w = 0, src_h = 0, dst_w = 0, dst_h = 0;
        auto dib = [&](HDC dc, HBITMAP& bmp, void*& px, int w, int h) {
            if (bmp) { DeleteObject(bmp); bmp = nullptr; }
            BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0);
            if (bmp) SelectObject(dc, bmp);
        };
        while (running_) {
            const double t0 = now_ms();
            HWND h = hwnd_.load();
            if (h == nullptr || !IsWindow(h)) {
                h = find_app_window(L"claude.exe");
                if (h == nullptr) {
                    hwnd_ = nullptr;
                    if (!launched) { launched = true; launch_t = t0; launch(); }
                    else if (!warned && t0 - launch_t > 30000) { warned = true; say("claude screen: no Claude window 30 s after starting it"); }
                    Sleep(500);
                    continue;
                }
                hwnd_ = h;
                saved.length = sizeof saved;
                GetWindowPlacement(h, &saved);
                placed = nullptr;
                wchar_t title[128]{}; GetWindowTextW(h, title, 127);
                say("claude screen: found the Claude window (title length %d)%s", (int)wcslen(title), IsIconic(h) ? ", minimised: restoring it" : "");
            }
            const int ww = want_w_, wh = want_h_;
            if (placed != h || placed_w != ww || placed_h != wh) {
                if (IsIconic(h)) ShowWindow(h, SW_SHOWNOACTIVATE);
                if (IsZoomed(h)) ShowWindow(h, SW_SHOWNOACTIVATE);
                RECT wr{}, cr{}; GetWindowRect(h, &wr); GetClientRect(h, &cr);
                const int fw = (wr.right - wr.left) - cr.right, fh = (wr.bottom - wr.top) - cr.bottom;
                SetWindowPos(h, nullptr, 0, 0, ww + fw, wh + fh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                // keep it on its monitor
                HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{}; mi.cbSize = sizeof mi; GetMonitorInfoW(mon, &mi);
                GetWindowRect(h, &wr);
                int x = std::clamp((int)wr.left, (int)mi.rcWork.left, std::max((int)mi.rcWork.left, (int)mi.rcWork.right - (int)(wr.right - wr.left)));
                int y = std::clamp((int)wr.top, (int)mi.rcWork.top, std::max((int)mi.rcWork.top, (int)mi.rcWork.bottom - (int)(wr.bottom - wr.top)));
                if (x != wr.left || y != wr.top) SetWindowPos(h, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                GetClientRect(h, &cr);
                say("claude screen: Claude window sized to %dx%d for the screen's shape (got %ldx%ld)", ww, wh, cr.right, cr.bottom);
                placed = h; placed_w = ww; placed_h = wh;
            }
            RECT cr{}; GetClientRect(h, &cr);
            const int cw = std::max(1L, cr.right), ch = std::max(1L, cr.bottom);
            if (cw != src_w || ch != src_h) { src_w = cw; src_h = ch; dib(src_dc, src_bmp, src_px, cw, ch); }
            if (ww != dst_w || wh != dst_h) { dst_w = ww; dst_h = wh; dib(dst_dc, dst_bmp, dst_px, ww, wh); }
            bool got = false;
            if (src_bmp && dst_bmp) {
                if (!bitblt) got = PrintWindow(h, src_dc, PW_CLIENTONLY | 0x2 /*PW_RENDERFULLCONTENT*/) != 0;
                else if (HDC wdc = GetDC(h)) { got = BitBlt(src_dc, 0, 0, cw, ch, wdc, 0, 0, SRCCOPY | CAPTUREBLT) != 0; ReleaseDC(h, wdc); }
                if (got && !bitblt) {   // black picture check, sampled 8x8
                    const auto* p = (const uint32_t*)src_px;
                    bool any = false;
                    for (int j = 0; j < 8 && !any; ++j) for (int i = 0; i < 8 && !any; ++i) any = (p[(size_t)(ch * (2 * j + 1) / 16) * cw + cw * (2 * i + 1) / 16] & 0xFFFFFF) != 0;
                    black = any ? 0 : black + 1;
                    if (black >= 15) { bitblt = true; say("claude screen: 15 black pictures in a row from PrintWindow, copying from the screen instead (BitBlt)"); }
                }
            }
            if (got) {
                CURSORINFO ci{}; ci.cbSize = sizeof ci;
                if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && ci.hCursor) {
                    POINT p = ci.ptScreenPos; ScreenToClient(h, &p);
                    ICONINFO ii{};
                    if (p.x >= 0 && p.y >= 0 && p.x < cw && p.y < ch && GetIconInfo(ci.hCursor, &ii)) {
                        DrawIconEx(src_dc, p.x - (int)ii.xHotspot, p.y - (int)ii.yHotspot, ci.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
                        if (ii.hbmMask) DeleteObject(ii.hbmMask);
                        if (ii.hbmColor) DeleteObject(ii.hbmColor);
                    }
                }
                SetStretchBltMode(dst_dc, COLORONCOLOR);
                if (cw == ww && ch == wh) BitBlt(dst_dc, 0, 0, ww, wh, src_dc, 0, 0, SRCCOPY);
                else StretchBlt(dst_dc, 0, 0, ww, wh, src_dc, 0, 0, cw, ch, SRCCOPY);
                GdiFlush();
                auto* d = (uint32_t*)dst_px;
                const size_t n = (size_t)ww * wh;
                {
                    std::scoped_lock lk(frame_mtx_);
                    frame_.resize(n);
                    for (size_t i = 0; i < n; ++i) frame_[i] = d[i] | 0xFF000000u;
                    frame_w_ = ww; frame_h_ = wh; ++frame_seq_;
                }
                ++n_pics;
                const double c = now_ms() - t0;
                cost_sum += c; cost_max = std::max(cost_max, c);
            }
            if (t0 - stat_t > 30000) {
                say("claude screen: %d pictures of %dx%d in the last %.0f s, %.1f ms each on average, %.1f ms at most (own thread, not the game's), %s",
                    n_pics, ww, wh, (t0 - stat_t) / 1000.0, n_pics ? cost_sum / n_pics : 0.0, cost_max, bitblt ? "BitBlt" : "PrintWindow");
                stat_t = t0; n_pics = 0; cost_sum = 0; cost_max = 0;
            }
            const double spent = now_ms() - t0, period = 1000.0 / fps_;
            if (spent < period) Sleep((DWORD)(period - spent));
        }
        HWND h = hwnd_.load();
        if (h != nullptr && IsWindow(h) && placed == h) {
            if (saved.showCmd == SW_SHOWNORMAL || saved.showCmd == SW_NORMAL) saved.showCmd = SW_SHOWNOACTIVATE;
            else if (saved.showCmd == SW_SHOWMINIMIZED) saved.showCmd = SW_SHOWMINNOACTIVE;
            SetWindowPlacement(h, &saved); say("claude screen: Claude window got its old size and place back"); }
        hwnd_ = nullptr;
        if (src_bmp) DeleteObject(src_bmp);
        if (dst_bmp) DeleteObject(dst_bmp);
        DeleteDC(src_dc); DeleteDC(dst_dc); ReleaseDC(nullptr, screen);
        std::scoped_lock lk(frame_mtx_);
        frame_.clear(); frame_w_ = frame_h_ = 0;
    }
};

}  // namespace claudecap
