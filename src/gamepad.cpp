#include "gamepad.hpp"
#include <windows.h>
#include <xinput.h>

namespace darkcraft {
PadState Gamepad::poll(bool focused) {
    const auto now=GetTickCount64();
    XINPUT_STATE native{};
    if(!focused) {
        const PadState state{.prior=previous_.buttons,.priorMine=previous_.mine,.priorUse=previous_.use};
        previous_={};
        ready_=false;
        return state;
    }
    if(slot_<XUSER_MAX_COUNT && XInputGetState(slot_,&native)!=ERROR_SUCCESS) {
        slot_=XUSER_MAX_COUNT;
        ready_=false;
        nextScan_=now+400;
    }
    if(slot_==XUSER_MAX_COUNT && now>=nextScan_) {
        nextScan_=now+400;
        for(unsigned slot=0;slot<XUSER_MAX_COUNT;++slot) {
            if(XInputGetState(slot,&native)!=ERROR_SUCCESS) continue;
            slot_=slot;
            break;
        }
    }
    if(slot_==XUSER_MAX_COUNT) {
        const PadState state{.prior=previous_.buttons,.priorMine=previous_.mine,.priorUse=previous_.use};
        previous_={};
        return state;
    }
    const auto& raw=native.Gamepad;
    if(!ready_) {
        // Ignore buttons already held while focus or a connection is being restored.
        blockedButtons_=raw.wButtons;
        blockedMine_=trigger(raw.bRightTrigger,false);
        blockedUse_=trigger(raw.bLeftTrigger,false);
        ready_=true;
    }
    blockedButtons_ &= raw.wButtons;
    blockedMine_ &= trigger(raw.bRightTrigger,true);
    blockedUse_ &= trigger(raw.bLeftTrigger,true);
    const PadState state{
        .move=padStick(raw.sThumbLX,raw.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE),
        .look=padStick(raw.sThumbRX,raw.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE),
        .buttons=std::uint16_t(raw.wButtons & ~blockedButtons_),.prior=previous_.buttons,
        .mine=!blockedMine_ && trigger(raw.bRightTrigger,previous_.mine),
        .use=!blockedUse_ && trigger(raw.bLeftTrigger,previous_.use),
        .priorMine=previous_.mine,.priorUse=previous_.use,.connected=true};
    previous_=state;
    return state;
}
}
