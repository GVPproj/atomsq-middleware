#include "MidiTransport.h"
#include <cstdio>

namespace sq {
bool isSQIdentity(const Message& m) {
    return m.size() == 17 && m[0] == 0xf0 && m[1] == 0x7e && m[3] == 6 && m[4] == 2
        && m[5] == 0 && m[6] == 1 && m[7] == 6 && m[8] == 0x22 && m.back() == 0xf7;
}

NativeMode::NativeMode(MidiTransport& transport, NativeEntry entry) : out(transport) {
    try {
        out.send(entry == NativeEntry::live ? liveNativeOn : nativeOn);
    } catch (...) {
        cleanup();
        throw;
    }
}

void NativeMode::exitNativeMode() {
    if (active) {
        active = false; // Don't retry on destruction if the send throws.
        out.send(nativeOff);
    }
}

void NativeMode::cleanup() noexcept {
    try {
        exitNativeMode();
    } catch (...) {
        std::fputs("WARNING: local-mode release failed. Check connection before using release.\n", stderr);
    }
}

NativeMode::~NativeMode() {
    cleanup();
}
}
