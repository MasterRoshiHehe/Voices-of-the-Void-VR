// Haunt page of the VR menu: a remote for the separate Haunt mod (UE4SS Lua, F:\Moddings\VOTV\Haunt).
// No code link between the mods: both read/write %LOCALAPPDATA%\VotV\haunt_settings.txt (key=value) and this page
// appends commands ("test whisper_behind", "panic") to haunt_inbox.txt, which the Haunt mod reads every 0.5 s.
// VR menu keys are "haunt.<key>" (settings_rows.hpp); without the Haunt mod installed nothing happens.
#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include "settings_menu.hpp"

namespace haunt {
namespace fs = std::filesystem;

inline fs::path dir() { const char* l = std::getenv("LOCALAPPDATA"); return fs::path(l ? l : ".") / "VotV"; }
inline fs::path settings_file() { return dir() / "haunt_settings.txt"; }
inline fs::path inbox_file() { return dir() / "haunt_inbox.txt"; }

// Test buttons: VR action id kActHauntTest + index -> inbox "test <id>" (ids as in the Haunt mod's TESTS table).
// Index = scare order of the Haunt menu: 0-6 sounds/flicker/door/spawn, 7-17 scare types 5-15, 18 random, 19+ types 18+.
inline const char* const kTests[] = { "whisper_behind", "footsteps_left", "laugh_right", "scream_far", "flicker", "door", "spawn",
    "figure", "ghost", "sting", "breath", "stalker", "switch", "power", "throw", "knock", "email", "hunt", "random",
    "lights_out", "trip", "flashlight_flicker",   // 19-21: scare types 18-20
    "tip", "moved", "bang", "cupboard", "cupboards",   // 22-26: scare types 21-25
    "water", "light_on", "doorside",   // 27-29: scare types 26-28
    "chase", "false_hunt", "lockdown", "storm", "dont_look", "mannequin", "ceiling", "eyes", "presence", "fog_hunt",   // 30-39: scare types 29-38
    "atv_light", "atv_moved", "atv_engine",   // 40-42: scare types 39-41
    "interference", "interf_reset", "asmongold" };   // 43-45: scare 42, its reset, scare 43
constexpr int kTestCount = 46;

inline std::string read_all(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }

// Haunt file -> menu values (called when the menu opens, so flat-menu changes show here). Returns keys read.
inline int import_into(vmenu::Store& st) {
    const std::string text = read_all(settings_file());
    if (text.empty()) return 0;
    int n = 0;
    for (auto& [k, v] : vmenu::Store::parse(text)) { st.user["haunt." + k] = v; ++n; }
    return n;
}

// Menu values -> Haunt file (keeps keys this page doesn't show). Returns false when the file can't be written.
inline bool export_from(const vmenu::Store& st) {
    std::map<std::string, std::string> m = vmenu::Store::parse(read_all(settings_file()));
    for (auto& [k, v] : st.user) if (k.rfind("haunt.", 0) == 0) m[k.substr(6)] = v;
    std::string out = "# Haunt settings (autosaved by the Haunt menu: F7 in game, or VR menu > Haunt)\n";
    for (auto& [k, v] : m) out += k + "=" + v + "\n";
    std::error_code ec; fs::create_directories(dir(), ec);
    std::ofstream f(settings_file(), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << out;
    return true;
}

inline bool send(const std::string& cmd) {
    std::error_code ec; fs::create_directories(dir(), ec);
    std::ofstream f(inbox_file(), std::ios::binary | std::ios::app);
    if (!f) return false;
    f << cmd << " from=vrmenu\n";
    return true;
}
}  // namespace haunt
