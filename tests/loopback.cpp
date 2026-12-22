// Manual macOS integration check. Never open an existing MIDI endpoint.
// Compare the bytes delivered to a MIDI 1.0 receiver independently of Decoder.
#include "LcdReference.h"
#include "platform/CoreMidi.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <mach/mach_time.h>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
struct Client {
    MIDIClientRef ref{};
    ~Client() { if (ref) MIDIClientDispose(ref); }
};
void check(OSStatus s) {
    if (s) throw std::runtime_error("CoreMIDI status " + std::to_string(s));
}

struct Capture {
    std::array<Byte, 128> data{};
    std::atomic<size_t> count{0};
    MIDITimeStamp start = 0;
    std::atomic<bool> validTimes{true};
    void receive(const MIDIPacketList* list) {
        auto p = &list->packet[0];
        auto n = count.load();
        for (UInt32 i = 0; i < list->numPackets; ++i, p = MIDIPacketNext(p)) {
            if (start && (p->timeStamp < start || p->timeStamp > mach_absolute_time())) validTimes = false;
            for (UInt16 j = 0; j < p->length && n < data.size(); ++j)
                data[n++] = p->data[j];
        }
        count.store(n);
    }
    bool matches(const char* name, const sq::Message& expected) const {
        auto deadline = CFAbsoluteTimeGetCurrent() + 1;
        while (count < expected.size() && CFAbsoluteTimeGetCurrent() < deadline)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
        auto size = count.load();
        std::printf("%s: %zu/%zu bytes\n", name, size, expected.size());
        for (size_t i = 0; i < size; ++i) std::printf("%02X ", data[i]);
        std::puts("");
        return size == expected.size() && std::equal(expected.begin(), expected.end(), data.begin());
    }
};
}

int main() try {
    Client client;
    check(MIDIClientCreate(CFSTR("SQ loopback"), nullptr, nullptr, &client.ref));
    auto capture = std::make_shared<Capture>();
    MIDIEndpointRef dest{};
    // Deliberately request a legacy byte stream to test UMP-to-MIDI 1 conversion.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    check(MIDIDestinationCreateWithBlock(client.ref, CFSTR("SQ private test"), &dest,
        ^(const MIDIPacketList* list, void*) { capture->receive(list); }));
#pragma clang diagnostic pop
    check(MIDIObjectSetIntegerProperty(dest, kMIDIPropertyPrivate, 1));
    MIDIPortRef port{};
    check(MIDIOutputPortCreate(client.ref, CFSTR("SQ test sender"), &port));

    sq::Message expected;
    auto send = [&](sq::SendPath path, const sq::Message& m) {
        expected.insert(expected.end(), m.begin(), m.end());
        check(sq::sendMessage(port, dest, path, m));
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, false);
    };
    for (auto path : {sq::SendPath::eventList, sq::SendPath::packetList}) {
        for (auto& m : lcdReference) send(path, m);
    }
    // Keep the other private UMP conversion checks off the diagnostic byte path.
    for (auto& m : std::vector<sq::Message>{sq::identityRequest, {0x91,36,127}, {0x92,36,0},
                                           {0x93,36,0}, {0x90,36,127}, {0xf8}})
        send(sq::SendPath::eventList, m);
    if (!capture->matches("Private MIDI 1 receiver", expected)) return 1;

    sq::PerformanceSource source(sq::PerformanceSource::privateTest);
    auto notes = std::make_shared<Capture>();
    notes->start = mach_absolute_time();
    MIDIPortRef input{};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    check(MIDIInputPortCreateWithBlock(client.ref, CFSTR("SQ test listener"), &input,
        ^(const MIDIPacketList* list, void*) { notes->receive(list); }));
#pragma clang diagnostic pop
    check(MIDIPortConnectSource(input, source.endpoint(), nullptr));
    source.send({0x90,60,90});
    source.send({0x80,60,0});
    source.send({0xb0,123,0});
    const sq::Message performance{0x90,60,90,0x80,60,0,0xb0,123,0};
    if (!notes->matches("Private performance source", performance)) return 1;
    if (!notes->validTimes) throw std::runtime_error("Performance timestamps outside host-time window");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
