#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace darkcraft::recording {

using Timestamp = std::chrono::microseconds;
Timestamp now() noexcept;

struct VideoFrame {
    std::span<const std::byte> bgra;
    unsigned width{};
    unsigned height{};
    std::size_t stride{};
    Timestamp timestamp{};
};

struct PcmBlock {
    std::span<const std::int16_t> interleaved;
    Timestamp timestamp{}; // Time of the first sample frame.
};

struct Config {
    std::filesystem::path directory;
    std::filesystem::path ffmpeg = L"ffmpeg.exe";
    unsigned inputWidth = 1280;
    unsigned inputHeight = 720;
    unsigned width = 1280;
    unsigned height = 720;
    unsigned fps = 30;
    unsigned crf = 24;
    unsigned bitrateKbps = 0; // Zero selects CRF.
    unsigned sampleRate = 48000;
    unsigned channels = 2;
    unsigned videoSlots = 4;
    unsigned audioSlots = 16;
    unsigned maxAudioFrames = 2048;
    std::uintmax_t minimumFreeBytes = 128ull << 20;
};

enum class State { idle, starting, recording, finalizing, saved, failed };
enum class Submit { accepted, dropped, invalid, inactive };

struct Status {
    State state{};
    std::uint64_t droppedFrames{};
    std::uint64_t droppedAudioBlocks{};
    std::filesystem::path file;
    std::string error;
};

class Recorder {
public:
    Recorder();
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // Serialize lifecycle calls on the owner thread. Producers may run concurrently.
    bool start(Config config, Timestamp epoch);
    Submit submitVideo(const VideoFrame& frame) noexcept;
    Submit submitAudio(const PcmBlock& block) noexcept;
    void stop(Timestamp end);
    Status status() const;
    void wait(); // Call after stop, or after observing a terminal state.

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace darkcraft::recording
