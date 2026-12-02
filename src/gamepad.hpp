#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace darkcraft {
enum PadButton : std::uint16_t {
    padUp=0x0001, padDown=0x0002, padLeft=0x0004, padRight=0x0008,
    padStart=0x0010, padBack=0x0020, padLeftStick=0x0040, padRightStick=0x0080,
    padLB=0x0100, padRB=0x0200, padA=0x1000, padB=0x2000, padX=0x4000, padY=0x8000
};
struct PadStick { float x=0,y=0; };
inline PadStick padStick(int x,int y,int deadzone) {
    const float strength=std::hypot(float(x),float(y));
    if(strength<=deadzone) return {};
    const float scaled=std::min(1.f,(strength-deadzone)/(32767.f-deadzone))/strength;
    return {x*scaled,y*scaled};
}
struct PadState {
    PadStick move, look;
    std::uint16_t buttons=0, prior=0;
    bool mine=false,use=false,priorMine=false,priorUse=false,connected=false;
    bool held(PadButton key) const { return (buttons & key)!=0; }
    bool pressed(PadButton key) const { return (buttons & key)!=0 && (prior & key)==0; }
    bool released(PadButton key) const { return (buttons & key)==0 && (prior & key)!=0; }
};
class Gamepad {
public:
    PadState poll(bool focused);
    static bool trigger(unsigned value,bool wasDown) { return value >= (wasDown ? 24u : 36u); }
private:
    unsigned slot_=4;
    std::uint64_t nextScan_=0;
    std::uint16_t blockedButtons_=0;
    bool blockedMine_=false,blockedUse_=false,ready_=false;
    PadState previous_{};
};
}
