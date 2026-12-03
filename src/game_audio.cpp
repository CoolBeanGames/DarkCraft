#include "game_audio.hpp"
#include <objbase.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace darkcraft {
GameAudio::Sample GameAudio::load(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    std::vector<BYTE> bytes((std::istreambuf_iterator<char>(input)), {});
    Sample sample;
    if (bytes.size()<12 || std::memcmp(bytes.data(),"RIFF",4) || std::memcmp(bytes.data()+8,"WAVE",4)) return {};
    for (std::size_t i=12;i+8<=bytes.size();) {
        DWORD n=0;
        std::memcpy(&n,bytes.data()+i+4,4);
        if (n>bytes.size()-i-8) return {};
        if (!std::memcmp(bytes.data()+i,"fmt ",4) && n>=16)
            std::memcpy(&sample.format,bytes.data()+i+8,16);
        if (!std::memcmp(bytes.data()+i,"data",4))
            sample.pcm.assign(bytes.begin()+i+8,bytes.begin()+i+8+n);
        i+=8+std::size_t(n)+(n&1);
    }
    if (sample.format.wFormatTag!=WAVE_FORMAT_PCM || !sample.format.nBlockAlign ||
        sample.pcm.size()%sample.format.nBlockAlign) return {};
    return sample;
}

GameAudio::GameAudio(const std::filesystem::path& assets) {
    constexpr const char* names[]{"dirt","gravel","stone","wood","pickup","player-hurt","mob-hurt","swing",
        "tool-break","footstep","mob","chest-open","chest-close","furnace","drone","sheep","monster-growl","step-dirt","step-grass","step-gravel","step-stone","step-wood","step-water","monster-poof","griefer-hiss","blast","glitch-static"};
    static_assert(std::size(names)==unsigned(Sound::count));
    for (unsigned i=0;i<samples_.size();++i) samples_[i]=load(assets/(std::string(names[i])+".wav"));
    const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(com) && com!=RPC_E_CHANGED_MODE) return;
    releaseCom_=SUCCEEDED(com);
    if (FAILED(XAudio2Create(&engine_))) return;
    if (FAILED(engine_->CreateMasteringVoice(&master_))) return;
    master_->SetVolume(.72f);
}
GameAudio::~GameAudio() {
    for (auto& voice : voices_) if (voice.source) voice.source->DestroyVoice();
    if (master_) master_->DestroyVoice();
    if (engine_) engine_->Release();
    if (releaseCom_) CoUninitialize();
}
void GameAudio::reap() {
    for (auto& voice : voices_) {
        if (!voice.source || voice.loop) continue;
        XAUDIO2_VOICE_STATE state{};
        voice.source->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (!state.BuffersQueued) { voice.source->DestroyVoice(); voice={}; }
    }
}
void GameAudio::start(Sound sound, bool loop) {
    if (!master_) return;
    const auto& sample=samples_[unsigned(sound)];
    if (sample.pcm.empty()) return;
    reap();
    const auto free=std::find_if(voices_.begin(),voices_.end(),[](Voice v){return !v.source;});
    if (free==voices_.end()) return;
    if (FAILED(engine_->CreateSourceVoice(&free->source,&sample.format))) return;
    free->loop=loop;
    free->sound=sound;
    XAUDIO2_BUFFER buffer{};
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes=UINT32(sample.pcm.size());
    buffer.pAudioData=sample.pcm.data();
    buffer.LoopCount=loop ? XAUDIO2_LOOP_INFINITE : 0;
    free->source->SetVolume(sound==Sound::drone ? .64f : sound==Sound::glitchStatic ? .48f : sound==Sound::furnace ? .36f : .8f);
    if (FAILED(free->source->SubmitSourceBuffer(&buffer)) || FAILED(free->source->Start())) { free->source->DestroyVoice(); *free={}; return; }
}
void GameAudio::play(Sound sound) { if (!paused_) start(sound,false); }
void GameAudio::hiss(bool active) {
    if(hissActive_==active) return;
    hissActive_=active;
    if(active) start(Sound::hiss,true);
    else for(auto& voice:voices_) if(voice.source && voice.sound==Sound::hiss) {
        voice.source->DestroyVoice();voice={};
    }
}
void GameAudio::furnace(bool active) {
    if (furnaceActive_==active) return;
    furnaceActive_=active;
    if (active) start(Sound::furnace,true);
    else {
        for (auto& voice : voices_) if (voice.source && voice.sound==Sound::furnace) {
            voice.source->DestroyVoice(); voice={};
        }
    }
}
void GameAudio::nightDrone(bool active) {
    if(droneActive_==active) return;
    droneActive_=active;
    if(active) start(Sound::drone,true);
    else for(auto& voice:voices_) if(voice.source && voice.sound==Sound::drone) {
        voice.source->DestroyVoice();
        voice={};
    }
}
void GameAudio::glitchStatic(bool active) {
    if(glitchActive_==active) return;
    glitchActive_=active;
    if(active) start(Sound::glitchStatic,true);
    else for(auto& voice:voices_) if(voice.source && voice.sound==Sound::glitchStatic) {
        voice.source->DestroyVoice();
        voice={};
    }
}
void GameAudio::pause(bool paused) {
    if (!master_ || paused_==paused) return;
    paused_=paused;
    if (paused) engine_->StopEngine(); else engine_->StartEngine();
}
}
