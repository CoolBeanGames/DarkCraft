#include "recorder.hpp"
#include "ffmpeg_process.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace darkcraft::recording {
namespace {

using namespace std::chrono_literals;
using Bytes = std::vector<std::byte>;
using detail::Process;
constexpr std::int64_t ticksPerSecond = 1000000;
constexpr auto maximumDuration = 4h;
constexpr std::uint64_t memoryLimit = 256ull << 20;

template<class Buffer>
struct Slot {
    Buffer data;
    Timestamp time;
    std::size_t used{};
};

template<class Buffer>
struct Ring {
    std::vector<Slot<Buffer>> slots;
    std::size_t head{};
    std::size_t count{};

    void allocate(std::size_t capacity, std::size_t elements) {
        slots.resize(capacity);
        for (auto& slot : slots) slot.data.resize(elements);
        head = count = 0;
    }

    Slot<Buffer>* next() {
        if (count == slots.size()) return nullptr;
        return &slots[(head + count) % slots.size()];
    }

    void pop(Slot<Buffer>& output) {
        std::swap(output, slots[head]);
        head = (head + 1) % slots.size();
        --count;
    }
};

std::size_t videoBytes(const Config& c) {
    return std::size_t{c.inputWidth} * c.inputHeight * 4;
}

bool valid(const Config& c, Timestamp epoch) {
    const auto dimension = [](unsigned n) { return n >= 2 && n <= 4096; };
    constexpr std::array aacRates{8000u, 11025u, 12000u, 16000u, 22050u, 24000u,
                                  32000u, 44100u, 48000u, 64000u, 88200u, 96000u};
    if (!dimension(c.inputWidth) || !dimension(c.inputHeight) ||
        !dimension(c.width) || !dimension(c.height) || c.width % 2 || c.height % 2 ||
        !c.fps || c.fps > 120 || c.crf > 51 || c.bitrateKbps > 100000 ||
        std::find(aacRates.begin(), aacRates.end(), c.sampleRate) == aacRates.end() ||
        c.channels < 1 || c.channels > 2 ||
        c.videoSlots < 1 || c.videoSlots > 64 || c.audioSlots < 1 || c.audioSlots > 128 ||
        c.maxAudioFrames < 1 || c.maxAudioFrames > 16384 ||
        c.directory.empty() || c.ffmpeg.empty() || epoch < Timestamp::zero() ||
        epoch > Timestamp::max() - maximumDuration)
        return false;
    return (std::uint64_t{c.videoSlots} + 2) * videoBytes(c)
         + (std::uint64_t{c.audioSlots} + 1) * c.maxAudioFrames * c.channels * 2 <= memoryLimit;
}

void checkSpace(const Config& c, std::uintmax_t extra = 0) {
    const auto available = std::filesystem::space(c.directory).available;
    if (available < c.minimumFreeBytes || available - c.minimumFreeBytes < extra)
        throw std::runtime_error("Insufficient free disk space for recording");
}

struct Staging {
    std::filesystem::path directory;
    std::filesystem::path destination;

    explicit Staging(const Config& c) {
        static std::atomic<unsigned> sequence{};
        const auto time = std::chrono::system_clock::now().time_since_epoch().count();
        for (;;) {
            const auto name = L"DarkCraft-" + std::to_wstring(time)
                + L"-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(sequence++);
            destination = c.directory / (name + L".mp4");
            auto candidate = c.directory / (name + L".partial");
            if (!std::filesystem::exists(destination) && std::filesystem::create_directory(candidate)) {
                directory = std::move(candidate);
                break;
            }
        }
    }

    ~Staging() {
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
    }
};

std::wstring sizeString(unsigned width, unsigned height) {
    return std::to_wstring(width) + L"x" + std::to_wstring(height);
}

std::filesystem::path resolveFfmpeg(const std::filesystem::path& executable) {
    if (executable.has_parent_path()) return std::filesystem::absolute(executable);
    const DWORD required = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring path(required, L'\0');
    if (!required || !GetEnvironmentVariableW(L"PATH", path.data(), required))
        throw std::runtime_error("Cannot find FFmpeg on PATH");
    std::wstring resolved(32768, L'\0');
    const DWORD length = SearchPathW(path.c_str(), executable.c_str(), L".exe",
                                     static_cast<DWORD>(resolved.size()), resolved.data(), nullptr);
    if (!length || length >= resolved.size()) throw std::runtime_error("Cannot find FFmpeg on PATH");
    resolved.resize(length);
    return resolved;
}

std::vector<std::wstring> videoArgs(const Config& c, const std::filesystem::path& output) {
    const auto rate = c.bitrateKbps ? std::to_wstring(c.bitrateKbps) + L"k" : std::to_wstring(c.crf);
    return {L"-hide_banner", L"-loglevel", L"error", L"-nostdin", L"-n", L"-f", L"rawvideo",
            L"-pixel_format", L"bgra", L"-video_size", sizeString(c.inputWidth, c.inputHeight),
            L"-framerate", std::to_wstring(c.fps), L"-i", L"pipe:0", L"-an",
            L"-vf", L"scale=" + std::to_wstring(c.width) + L":" + std::to_wstring(c.height) + L",setsar=1",
            L"-c:v", L"libx264", L"-preset", L"veryfast", L"-pix_fmt", L"yuv420p",
            c.bitrateKbps ? L"-b:v" : L"-crf", rate, L"-movflags", L"+faststart", output.native()};
}

class PcmFile {
public:
    PcmFile(const Config& config, std::filesystem::path path)
        : config_(config), path_(std::move(path)) {}

    void append(std::int64_t index, std::span<const std::int16_t> samples) {
        const auto overlap = std::max<std::int64_t>(written_ - index, 0);
        if (overlap >= static_cast<std::int64_t>(samples.size() / config_.channels)) return;
        if (!file_.is_open()) {
            file_.open(path_, std::ios::binary | std::ios::out | std::ios::trunc);
            if (!file_) throw std::runtime_error("Cannot open recording PCM staging file");
        }
        padTo(index);
        write(samples.subspan(static_cast<std::size_t>(overlap) * config_.channels));
    }

    bool finish(std::int64_t frames) {
        if (!file_.is_open()) return false;
        padTo(frames);
        file_.close();
        if (!file_) throw std::runtime_error("Cannot finalize recording PCM staging file");
        if (frames < written_)
            std::filesystem::resize_file(path_, frames * config_.channels * sizeof(std::int16_t));
        return true;
    }

private:
    void padTo(std::int64_t end) {
        static constexpr std::array<std::int16_t, 8192> silence{};
        while (written_ < end) {
            const auto frames = std::min<std::int64_t>(end - written_, silence.size() / config_.channels);
            write(std::span(silence).first(static_cast<std::size_t>(frames) * config_.channels));
        }
    }

    void write(std::span<const std::int16_t> samples) {
        if (written_ >= nextSpaceCheck_) {
            checkSpace(config_, samples.size_bytes());
            nextSpaceCheck_ = written_ + config_.sampleRate;
        }
        file_.write(reinterpret_cast<const char*>(samples.data()), samples.size_bytes());
        if (!file_) throw std::runtime_error("Cannot write recording PCM staging file");
        written_ += static_cast<std::int64_t>(samples.size() / config_.channels);
    }

    const Config& config_;
    std::filesystem::path path_;
    std::ofstream file_;
    std::int64_t written_{};
    std::int64_t nextSpaceCheck_{};
};

} // namespace

Timestamp now() noexcept {
    return std::chrono::duration_cast<Timestamp>(std::chrono::steady_clock::now().time_since_epoch());
}

struct Recorder::Impl {
    using Samples = std::vector<std::int16_t>;
    mutable std::mutex mutex;
    std::condition_variable ready;
    std::thread worker;
    std::atomic<State> state{State::idle};
    std::atomic<std::uint64_t> droppedFrames{};
    std::atomic<std::uint64_t> droppedAudio{};
    Config config;
    Timestamp epoch{};
    Timestamp end{};
    Timestamp lastVideo{-1};
    Timestamp lastAudio{-1};
    Ring<Bytes> video;
    Ring<Samples> audio;
    std::filesystem::path file;
    std::string error;

    void run() noexcept;
    void encode();
};

Recorder::Recorder() : impl_(std::make_unique<Impl>()) {}

Recorder::~Recorder() {
    stop(now());
    wait();
}

bool Recorder::start(Config config, Timestamp epoch) {
    auto& i = *impl_;
    const auto state = i.state.load();
    if (state == State::starting || state == State::recording || state == State::finalizing) return false;
    wait();
    std::lock_guard lock(i.mutex);
    i.file.clear();
    i.error.clear();
    i.droppedFrames = 0;
    i.droppedAudio = 0;
    if (!valid(config, epoch)) {
        i.error = "Invalid recording configuration, epoch or queue memory budget";
        i.state = State::failed;
        return false;
    }
    i.config = std::move(config);
    i.epoch = epoch;
    i.lastVideo = Timestamp{-1};
    i.lastAudio = Timestamp{-1};
    i.state = State::starting;
    try {
        i.worker = std::thread([&i] { i.run(); });
    } catch (const std::exception& e) {
        i.error = e.what();
        i.state = State::failed;
        return false;
    }
    return true;
}

Submit Recorder::submitVideo(const VideoFrame& frame) noexcept {
    auto& i = *impl_;
    if (i.state != State::recording) return Submit::inactive;
    std::unique_lock lock(i.mutex, std::try_to_lock);
    if (!lock) {
        ++i.droppedFrames;
        return Submit::dropped;
    }
    if (i.state != State::recording) return Submit::inactive;
    const auto row = std::size_t{i.config.inputWidth} * 4;
    if (frame.width != i.config.inputWidth || frame.height != i.config.inputHeight ||
        frame.stride < row || frame.bgra.size() < row ||
        (frame.height - 1) > (frame.bgra.size() - row) / frame.stride ||
        frame.timestamp < i.epoch || frame.timestamp >= i.epoch + maximumDuration ||
        frame.timestamp <= i.lastVideo)
        return Submit::invalid;

    auto* slot = i.video.next();
    if (!slot) {
        ++i.droppedFrames;
        return Submit::dropped;
    }
    for (unsigned y = 0; y < frame.height; ++y)
        std::memcpy(slot->data.data() + y * row, frame.bgra.data() + y * frame.stride, row);
    slot->time = i.lastVideo = frame.timestamp;
    ++i.video.count;
    lock.unlock();
    i.ready.notify_one();
    return Submit::accepted;
}

Submit Recorder::submitAudio(const PcmBlock& block) noexcept {
    auto& i = *impl_;
    if (i.state != State::recording) return Submit::inactive;
    std::unique_lock lock(i.mutex, std::try_to_lock);
    if (!lock) {
        ++i.droppedAudio;
        return Submit::dropped;
    }
    if (i.state != State::recording) return Submit::inactive;
    const auto size = block.interleaved.size();
    if (!size || size % i.config.channels || size / i.config.channels > i.config.maxAudioFrames ||
        block.timestamp < i.epoch || block.timestamp >= i.epoch + maximumDuration ||
        block.timestamp <= i.lastAudio)
        return Submit::invalid;

    auto* slot = i.audio.next();
    if (!slot) {
        ++i.droppedAudio;
        return Submit::dropped;
    }
    std::copy(block.interleaved.begin(), block.interleaved.end(), slot->data.begin());
    slot->time = i.lastAudio = block.timestamp;
    slot->used = size;
    ++i.audio.count;
    lock.unlock();
    i.ready.notify_one();
    return Submit::accepted;
}

void Recorder::stop(Timestamp end) {
    auto& i = *impl_;
    {
        std::lock_guard lock(i.mutex);
        if (i.state != State::starting && i.state != State::recording) return;
        i.end = std::clamp(end, i.epoch, i.epoch + maximumDuration);
        i.state = State::finalizing;
    }
    i.ready.notify_one();
}

Status Recorder::status() const {
    auto& i = *impl_;
    std::lock_guard lock(i.mutex);
    return {i.state, i.droppedFrames, i.droppedAudio, i.file, i.error};
}

void Recorder::wait() {
    if (impl_->worker.joinable()) impl_->worker.join();
}

void Recorder::Impl::run() noexcept {
    try {
        encode();
        std::lock_guard lock(mutex);
        state = State::saved;
    } catch (const std::exception& e) {
        std::lock_guard lock(mutex);
        error = e.what();
        state = State::failed;
    }
    // Queues are inaccessible once terminal. Release capacity on the worker.
    video = {};
    audio = {};
}

void Recorder::Impl::encode() {
    config.directory = std::filesystem::absolute(config.directory);
    config.ffmpeg = resolveFfmpeg(config.ffmpeg);
    std::filesystem::create_directories(config.directory);
    checkSpace(config);
    Staging staging(config);
    const auto intermediate = staging.directory / L"video.mp4";
    const auto pcmPath = staging.directory / L"game.pcm";
    const auto log = staging.directory / L"ffmpeg.log";
    Process encoder;
    encoder.launch(config.ffmpeg, videoArgs(config, intermediate), log, true);

    video.allocate(config.videoSlots, videoBytes(config));
    audio.allocate(config.audioSlots, std::size_t{config.maxAudioFrames} * config.channels);
    Slot<Bytes> videoInput{Bytes(videoBytes(config))};
    Slot<Samples> audioInput{Samples(std::size_t{config.maxAudioFrames} * config.channels)};
    Bytes held(videoBytes(config));
    PcmFile pcm(config, pcmPath);
    {
        std::lock_guard lock(mutex);
        if (state == State::starting) state = State::recording;
    }

    bool haveVideo = false;
    std::int64_t written = 0;
    std::int64_t heldIndex = 0;
    const auto emitUntil = [&](std::int64_t exclusive) {
        while (written < exclusive) {
            if (written % config.fps == 0) checkSpace(config);
            encoder.write(held);
            ++written;
        }
    };

    for (;;) {
        bool takeVideo = false;
        bool takeAudio = false;
        {
            std::unique_lock lock(mutex);
            ready.wait_for(lock, 100ms, [&] { return video.count || audio.count || state == State::finalizing; });
            takeVideo = video.count != 0;
            takeAudio = audio.count != 0;
            if (takeVideo) video.pop(videoInput);
            if (takeAudio) audio.pop(audioInput);
            if (!takeVideo && !takeAudio && state == State::finalizing) break;
        }
        encoder.checkRunning();

        if (takeVideo) {
            // Quantize to the nearest microsecond-resolved slot boundary. This
            // keeps a frame at round(1s / fps) in slot one even if rounded down.
            const auto index = ((videoInput.time - epoch).count() * config.fps + config.fps / 2)
                / ticksPerSecond;
            if (haveVideo) emitUntil(index);
            held.swap(videoInput.data);
            heldIndex = index;
            haveVideo = true;
        }
        if (takeAudio) {
            const auto index = ((audioInput.time - epoch).count() * config.sampleRate + ticksPerSecond / 2)
                / ticksPerSecond;
            pcm.append(index, std::span(audioInput.data).first(audioInput.used));
        }
    }

    if (!haveVideo) throw std::runtime_error("Recording stopped before receiving a video frame");
    const auto endIndex = ((end - epoch).count() * config.fps + ticksPerSecond - 1) / ticksPerSecond;
    emitUntil(std::max(endIndex, heldIndex + 1));
    encoder.finish();

    auto result = intermediate;
    const auto sampleFrames = (written * config.sampleRate + config.fps / 2) / config.fps;
    if (pcm.finish(sampleFrames)) {
        checkSpace(config, std::filesystem::file_size(intermediate) + sampleFrames * 2);
        result = staging.directory / L"muxed.mp4";
        Process mux;
        mux.launch(config.ffmpeg,
            {L"-hide_banner", L"-loglevel", L"error", L"-nostdin", L"-n", L"-i", intermediate.native(),
             L"-f", L"s16le", L"-ar", std::to_wstring(config.sampleRate), L"-ac",
             std::to_wstring(config.channels), L"-i", pcmPath.native(), L"-map", L"0:v:0", L"-map",
             L"1:a:0", L"-c:v", L"copy", L"-c:a", L"aac", L"-b:a", L"128k", L"-movflags",
             L"+faststart", result.native()}, log, false);
        mux.finish();
    }

    if (!MoveFileExW(result.c_str(), staging.destination.c_str(), 0))
        throw std::runtime_error("Cannot publish recording (Windows error " + std::to_string(GetLastError()) + ")");
    std::lock_guard lock(mutex);
    file = std::move(staging.destination);
}

} // namespace darkcraft::recording
