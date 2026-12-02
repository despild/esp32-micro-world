#pragma once
#include <stdint.h>

enum class ButtonEvent { None, NextAction, NextLight };

class BootButton {
public:
    ButtonEvent update(bool down, uint32_t now) {
        if (down != rawDown) {
            rawDown = down;
            changedAt = now;
        }
        if (rawDown != held && now - changedAt >= 30) {
            held = rawDown;
            if (held) {
                pressedAt = changedAt;
                longFired = false;
            } else if (!longFired) {
                return changedAt - pressedAt >= 850 ? ButtonEvent::NextLight : ButtonEvent::NextAction;
            }
        }
        if (held && rawDown && !longFired && now - pressedAt >= 850) {
            longFired = true;
            return ButtonEvent::NextLight;
        }
        return ButtonEvent::None;
    }
private:
    bool rawDown = false, held = false, longFired = false;
    uint32_t changedAt = 0, pressedAt = 0;
};
