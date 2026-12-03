#pragma once

#include <windows.h>
#include <xaudio2.h>

#include <array>
#include <filesystem>
#include <vector>

namespace darkcraft {
enum class Sound { dirt, gravel, stone, wood, pickup, playerHurt, mobHurt, swing, toolBreak,
                   footstep, mob, chestOpen, chestClose, furnace, drone, sheep, growl, dirtStep, grassStep, gravelStep, stoneStep, woodStep, waterStep, poof, hiss, boom, glitchStatic, count };

class GameAudio {
public:
    explicit GameAudio(const std::filesystem::path& assets);
    ~GameAudio();
    GameAudio(const GameAudio&) = delete;
    GameAudio& operator=(const GameAudio&) = delete;
    void play(Sound sound);
    void furnace(bool active);
    void hiss(bool active);
    void nightDrone(bool active);
    void glitchStatic(bool active);
    void pause(bool paused);

private:
    struct Sample {
        WAVEFORMATEX format{};
        std::vector<BYTE> pcm;
    };
    struct Voice {
        IXAudio2SourceVoice* source = nullptr;
        bool loop = false;
        Sound sound = Sound::count;
    };
    IXAudio2* engine_ = nullptr;
    IXAudio2MasteringVoice* master_ = nullptr;
    std::array<Sample, unsigned(Sound::count)> samples_;
    std::array<Voice, 14> voices_{};
    bool furnaceActive_ = false, hissActive_=false, droneActive_=false, glitchActive_=false;
    bool paused_ = false, releaseCom_=false;
    static Sample load(const std::filesystem::path& path);
    void start(Sound sound, bool loop);
    void reap();
};
}
