// Plays the user's own WAV file (wav.hpp) through XAudio2 (part of Windows), with live volume and pitch.
// A flat 2D sound: the game can't load audio files at runtime, so it doesn't go through the game's mixer.
#pragma once
#include <windows.h>
#include <xaudio2.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "wav.hpp"

namespace wavplay {

class Player {
public:
    ~Player() { close(); }
    // Loads the file again when it changed on disk. Returns false (why = reason) when it can't be played.
    bool load(const std::filesystem::path& p, std::string& why) {
        std::error_code ec;
        const auto mt = std::filesystem::last_write_time(p, ec);
        if (ec) { close_voice(); bytes_.clear(); why = "file not found: " + p.string(); return false; }
        if (!bytes_.empty() && mt == mtime_ && path_ == p) { why = info_.why; return info_.ok; }
        close_voice();
        std::ifstream f(p, std::ios::binary);
        bytes_.assign(std::istreambuf_iterator<char>(f), {});
        mtime_ = mt; path_ = p;
        info_ = wav::parse(bytes_);
        why = info_.ok ? "loaded " + p.string() + " (" + std::to_string(info_.channels) + " ch, " + std::to_string(info_.rate) + " Hz, " + std::to_string(info_.bits) + " bit, " + std::to_string(info_.seconds).substr(0, 4) + " s)" : info_.why;
        changed_ = true;
        return info_.ok;
    }
    // Start playing (loop = repeat until stop). Restarts from the beginning if already playing.
    bool play(bool loop, float vol, float pitch) {
        if (!info_.ok || !voice(true)) return false;
        src_->Stop(0);
        src_->FlushSourceBuffers();
        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = (UINT32)info_.data_len;
        buf.pAudioData = bytes_.data() + info_.data_at;
        buf.Flags = XAUDIO2_END_OF_STREAM;
        buf.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
        if (FAILED(src_->SubmitSourceBuffer(&buf))) return false;
        set(vol, pitch);
        playing_ = SUCCEEDED(src_->Start(0));
        return playing_;
    }
    void set(float vol, float pitch) {
        if (src_ == nullptr) return;
        src_->SetVolume(vol);
        src_->SetFrequencyRatio(pitch < 0.25f ? 0.25f : pitch > 2.f ? 2.f : pitch);
    }
    void stop() { if (src_ != nullptr && playing_) { src_->Stop(0); src_->FlushSourceBuffers(); } playing_ = false; }
    bool playing() const { return playing_; }
    void close() { close_voice(); if (master_) { master_->DestroyVoice(); master_ = nullptr; } if (xa_) { xa_->Release(); xa_ = nullptr; } }

private:
    std::vector<uint8_t> bytes_;
    wav::Info info_;
    std::filesystem::file_time_type mtime_{};
    std::filesystem::path path_;
    bool changed_ = false, playing_ = false;
    IXAudio2* xa_ = nullptr;
    IXAudio2MasteringVoice* master_ = nullptr;
    IXAudio2SourceVoice* src_ = nullptr;

    bool voice(bool) {
        if (xa_ == nullptr) {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // may already be set up on this thread; either is fine
            if (FAILED(XAudio2Create(&xa_, 0, XAUDIO2_DEFAULT_PROCESSOR))) { xa_ = nullptr; return false; }
            if (FAILED(xa_->CreateMasteringVoice(&master_))) { xa_->Release(); xa_ = nullptr; return false; }
        }
        if (src_ != nullptr && !changed_) return true;
        close_voice();
        changed_ = false;
        if (FAILED(xa_->CreateSourceVoice(&src_, reinterpret_cast<const WAVEFORMATEX*>(bytes_.data() + info_.fmt_at), 0, 2.f))) { src_ = nullptr; return false; }
        return true;
    }
    void close_voice() { if (src_) { src_->Stop(0); src_->DestroyVoice(); src_ = nullptr; } playing_ = false; }
};

}  // namespace wavplay
