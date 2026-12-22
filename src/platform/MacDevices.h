#pragma once
#include "Player.h"

namespace sq {
// The host supplies its own shutdown flag.
struct MacDevices : Devices {
    double timeMs() override { return nowMs(); }
    std::vector<Endpoint> scan() override { return endpoints(); }
    std::unique_ptr<ControllerPort> open(const Pair& pair) override {
        return std::make_unique<CoreMidi>(pair, true, SendPath::eventList);
    }
};
}
