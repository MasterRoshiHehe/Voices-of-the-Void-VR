// WAV file reader (pure, no Windows): finds the "fmt " and "data" chunks of a RIFF/WAVE file.
// Used for the user's own sound files (tear_stretch.wav), played with XAudio2 (wav_player.hpp).
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace wav {

struct Info {
    bool ok = false;
    std::string why;            // why it can't be played (for the log)
    size_t fmt_at = 0, fmt_len = 0;   // the fmt chunk body = a WAVEFORMATEX(-EXTENSIBLE) as stored
    size_t data_at = 0, data_len = 0;
    uint16_t format = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    float seconds = 0;
};

inline uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
inline uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

inline Info parse(const std::vector<uint8_t>& b) {
    Info i;
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0) { i.why = "not a WAV file (RIFF/WAVE header missing)"; return i; }
    size_t at = 12;
    while (at + 8 <= b.size()) {
        const uint32_t len = u32(b.data() + at + 4);
        const size_t body = at + 8;
        const size_t avail = body <= b.size() ? b.size() - body : 0;
        if (std::memcmp(b.data() + at, "fmt ", 4) == 0 && len >= 16 && len <= avail) { i.fmt_at = body; i.fmt_len = len; }
        if (std::memcmp(b.data() + at, "data", 4) == 0) { i.data_at = body; i.data_len = len <= avail ? len : avail; }
        at = body + len + (len & 1);
    }
    if (i.fmt_len == 0) { i.why = "no fmt chunk"; return i; }
    if (i.data_len == 0) { i.why = "no sound data"; return i; }
    const uint8_t* f = b.data() + i.fmt_at;
    i.format = u16(f); i.channels = u16(f + 2); i.rate = u32(f + 4); i.bits = u16(f + 14);
    uint16_t sub = i.format;
    if (i.format == 0xFFFE && i.fmt_len >= 26) sub = u16(f + 24);   // WAVE_FORMAT_EXTENSIBLE: sub-format GUID starts with the tag
    if (sub != 1 && sub != 3) { i.why = "compressed WAV (format " + std::to_string(sub) + "); save it as PCM 16-bit"; return i; }
    if (i.channels == 0 || i.channels > 2 || i.rate == 0 || (i.bits != 8 && i.bits != 16 && i.bits != 24 && i.bits != 32)) { i.why = "unsupported channels/rate/bits"; return i; }
    const uint32_t frame = i.channels * (i.bits / 8);
    i.data_len -= i.data_len % frame;
    i.seconds = (float)i.data_len / (float)(frame * i.rate);
    i.ok = i.data_len > 0;
    if (!i.ok) i.why = "no whole sample frames";
    return i;
}

}  // namespace wav
