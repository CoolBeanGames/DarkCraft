#include "recording/recorder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using namespace darkcraft::recording;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void awaitRecording(Recorder& recorder) {
    const auto deadline = now() + 5s;
    while (now() < deadline) {
        const auto status = recorder.status();
        if (status.state == State::recording) return;
        require(status.state == State::starting, status.error);
        std::this_thread::sleep_for(1ms);
    }
    throw std::runtime_error("Recorder did not start");
}

void expectFailure(Recorder& recorder, const Config& config, std::string substring, bool stop) {
    require(recorder.start(config, now()), "Could not dispatch failure test");
    if (stop) recorder.stop(now());
    recorder.wait();
    const auto status = recorder.status();
    require(status.state == State::failed && status.file.empty() &&
            status.error.find(substring) != std::string::npos, "Unexpected failure: " + status.error);
}

void manifest(const Config& config, const char* name, const Status& status) {
    require(status.state == State::saved && fs::is_regular_file(status.file), status.error);
    std::ofstream result(config.directory / name, std::ios::binary);
    const auto path = status.file.u8string();
    result.write(reinterpret_cast<const char*>(path.data()), path.size());
    require(static_cast<bool>(result), "Could not write clip manifest");
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc > 1 && std::wstring_view(argv[1]) == L"-hide_banner") {
        std::cerr << "synthetic encoder failure\n";
        return 23;
    }

    try {
        require(argc == 3, "Expected output and FFmpeg paths");
        Config config;
        config.directory = fs::absolute(argv[1]);
        config.ffmpeg = fs::absolute(argv[2]);
        config.videoSlots = 8;
        config.audioSlots = 16;
        config.maxAudioFrames = 1600;
        const auto stride = std::size_t{config.inputWidth} * 4 + 32;
        std::vector<std::byte> pixels(stride * config.inputHeight, std::byte{255});
        for (unsigned y = 0; y < config.inputHeight; ++y) {
            for (unsigned x = 0; x < config.inputWidth; ++x) {
                auto* pixel = pixels.data() + y * stride + x * 4;
                pixel[0] = y < config.inputHeight / 2 ? std::byte{0} : std::byte{255};
                pixel[1] = std::byte{0};
                pixel[2] = y < config.inputHeight / 2 ? std::byte{255} : std::byte{0};
            }
        }

        Recorder recorder;
        const auto epoch = now();
        require(recorder.start(config, epoch), "Could not start A/V recording");
        awaitRecording(recorder);
        require(recorder.submitVideo({pixels, config.inputWidth, config.inputHeight, 1, epoch})
                == Submit::invalid, "Invalid stride accepted");
        std::vector<std::int16_t> samples(3200);
        std::vector<double> submitTimes;
        for (int frame = 0; frame < 60; ++frame) {
            const auto offset = Timestamp{(frame * 1000000ll + 15) / 30};
            const auto target = std::chrono::steady_clock::now() + (frame == 0 ? 0ms : 33ms);
            std::this_thread::sleep_until(target);
            const auto before = std::chrono::steady_clock::now();
            auto submitted = recorder.submitVideo({pixels, config.inputWidth, config.inputHeight,
                                                     stride, epoch + offset});
            const auto elapsed = std::chrono::steady_clock::now() - before;
            submitTimes.push_back(std::chrono::duration<double, std::milli>(elapsed).count());
            while (submitted == Submit::dropped && now() - epoch < 10s) {
                std::this_thread::sleep_for(1ms);
                submitted = recorder.submitVideo({pixels, config.inputWidth, config.inputHeight,
                                                   stride, epoch + offset});
            }
            require(submitted == Submit::accepted, "Could not submit benchmark frame");

            // Initial silence and a deliberately missing audio block exercise timestamp placement.
            if (frame < 6 || frame == 30) continue;
            for (int n = 0; n < 1600; ++n) {
                const auto value = static_cast<std::int16_t>(10000 * std::sin((frame * 1600 + n) *
                                                                           440.0 * 6.2831853 / 48000));
                samples[n * 2] = samples[n * 2 + 1] = value;
            }
            do {
                submitted = recorder.submitAudio({samples, epoch + offset});
                if (submitted == Submit::dropped) std::this_thread::sleep_for(1ms);
            } while (submitted == Submit::dropped && now() - epoch < 10s);
            require(submitted == Submit::accepted, "Could not submit benchmark PCM");
        }
        require(!recorder.start(config, now()), "Recorder started while otherwise active");
        const auto finalize = now();
        recorder.stop(epoch + 2s);
        recorder.wait();
        const auto av = recorder.status();
        manifest(config, "av.txt", av);
        std::sort(submitTimes.begin(), submitTimes.end());
        std::cout << "720p30: submit p50 " << submitTimes[29] << " ms, p95 " << submitTimes[56]
                  << " ms, max " << submitTimes.back() << " ms; finalize "
                  << (now() - finalize).count() / 1000.0 << " ms; video drops " << av.droppedFrames
                  << ", audio drops " << av.droppedAudioBlocks << '\n';

        config.videoSlots = 1;
        config.width = 320;
        config.height = 180;
        config.bitrateKbps = 500;
        const auto second = now();
        require(recorder.start(config, second), "Could not restart recorder");
        awaitRecording(recorder);
        unsigned accepted = 0;
        unsigned dropped = 0;
        for (int n = 0; n < 400; ++n) {
            const auto result = recorder.submitVideo({pixels, config.inputWidth, config.inputHeight,
                                                        stride, second + Timestamp{n * 1000ll}});
            if (result == Submit::accepted) ++accepted;
            else if (result == Submit::dropped) ++dropped;
            else throw std::runtime_error("Unexpected saturation submission result");
        }
        recorder.stop(second + 500ms);
        recorder.wait();
        const auto video = recorder.status();
        manifest(config, "video.txt", video);
        require(video.file != av.file && accepted && dropped && video.droppedFrames == dropped,
                "Queue saturation or unique file tracking failed");
        std::cout << "Saturation: " << accepted << " accepted, " << dropped << " dropped\n";

        auto faulty = config;
        faulty.ffmpeg = config.directory / L"missing-ffmpeg.exe";
        expectFailure(recorder, faulty, "Cannot launch FFmpeg", false);

        faulty.ffmpeg = fs::absolute(argv[0]);
        expectFailure(recorder, faulty, "synthetic encoder failure", false);

        faulty = config;
        faulty.minimumFreeBytes = UINT64_MAX;
        expectFailure(recorder, faulty, "Insufficient free disk space", false);
        expectFailure(recorder, config, "before receiving a video frame", true);
        for (const auto& entry : fs::directory_iterator(config.directory))
            require(entry.path().extension() != L".partial", "Staging directory leaked");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
