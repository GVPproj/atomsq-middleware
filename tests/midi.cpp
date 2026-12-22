#include "LcdReference.h"
#include "hardware/Panel.h"
#include "platform/CoreMidi.h"
#include "platform/Packets.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace sq;
static void expect(bool ok) {
    if (!ok) throw std::runtime_error("MIDI check failed");
}

template<class Func>
void mustFail(Func f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected rejection");
}

struct Fake : MidiTransport {
    std::vector<Message> sent;
    bool failNext = false;
    void send(const Message& m) override {
        sent.push_back(m);
        if (failNext) {
            failNext = false;
            throw std::runtime_error("simulated transport error");
        }
    }
};

int main() {
    Fake fake;
    {
        NativeMode session(fake);
        session.exitNativeMode();
    }
    mustFail([&] { NativeMode session(fake); throw std::runtime_error("ordinary error"); });
    fake.failNext = true;
    mustFail([&] { NativeMode session(fake); });
    expect(fake.sent == std::vector<Message>{nativeOn,nativeOff,nativeOn,nativeOff,nativeOn,nativeOff});

    fake.sent.clear();
    { NativeMode session(fake, NativeEntry::live); }
    expect(fake.sent == std::vector<Message>{{0x8f,0,1},{0x8f,0,0}});

    // A failed release may still have reached the device. Don't send it twice.
    fake.sent.clear();
    mustFail([&] {
        NativeMode session(fake);
        fake.failNext = true;
        session.exitNativeMode();
    });
    expect(fake.sent == std::vector<Message>{nativeOn,nativeOff});

    fake.sent.clear();
    {
        NativeMode session(fake);
        Panel panel;
        panel.setDisplayField(6, "SQ CHORDS", {0,96,80});
        expect(panel.flushOne(fake));
    }
    expect(fake.sent == lcdReference);
    MIDIPacketList packets{};
    for (auto& m : lcdReference) {
        encode(&packets, m);
        auto& packet = packets.packet[0];
        expect(packets.numPackets == 1 && packet.timeStamp == 0 && packet.length == m.size()
               && std::equal(m.begin(), m.end(), packet.data));
    }

    Endpoint s{1, 2, 3, -100, true, false, "", "ATM SQ", "", "ATM SQ",
               "PreSonus", "ATM SQ", "com.apple.AppleMIDIUSBDriver"};
    Endpoint d = s;
    d.ref = 4;
    d.id = 200;
    d.source = false;
    expect(selectSQ({s,d}, "ATM SQ").dest.ref == 4);
    mustFail([&] { selectSQ({s,d}, "ATM"); });
    mustFail([&] { selectSQ({s,d}, "ATM SQ Control"); });
    mustFail([&] { selectSQ({s,s,d}, "ATM SQ"); });
    mustFail([&] { selectSQ({s}, "ATM SQ"); });
    for (int i = 0; i < 6; ++i) {
        auto invalid = d;
        if (i == 0) invalid.driver = "";
        if (i == 1) invalid.entity = 5;
        if (i == 2) invalid.offline = true;
        if (i == 3) invalid.manufacturer = "Other";
        if (i == 4) invalid.name = "Control";
        if (i == 5) invalid.device = 6;
        mustFail([&] { selectSQ({s,invalid}, "ATM SQ"); });
    }

    MIDIEventList list{};
    encode(&list, identityRequest);
    auto& p = list.packet[0];
    expect(list.numPackets == 1 && p.wordCount == 2 && p.words[0] == 0x30047e7f
           && p.words[1] == 0x06010000);
    encode(&list, nativeOn);
    expect(p.wordCount == 1 && p.words[0] == 0x208f007f);
    encode(&list, liveNativeOn);
    expect(p.wordCount == 1 && p.words[0] == 0x208f0001);
    encode(&list, nativeOff);
    expect(p.wordCount == 1 && p.words[0] == 0x208f0000);
    encode(&list, {0xf8});
    expect(p.wordCount == 1 && p.words[0] == 0x10f80000);
    Message oversized(63, 0);
    oversized.front() = 0xf0;
    oversized.back() = 0xf7;
    for (auto& invalid : std::vector<Message>{{}, {0xfa}, {0xfb}, {0xfc}, {0xff},
            {0x90,0x80,1}, {0xf0,0xf7,0xf7}, {0xf0,1,2}, oversized}) {
        mustFail([&] { encode(&list, invalid); });
        mustFail([&] { encode(&packets, invalid); });
    }
    Decoder decoder;
    // Longest permitted display payload: exact multiple of six data bytes.
    Message field{0xf0,0,1,6,0x22,0x12,6,127,127,127,0};
    field.insert(field.end(), 50, 'A');
    field.push_back(0xf7);
    encode(&list, field);
    expect(p.wordCount == 20 && p.words[0] == 0x30160001 && p.words[18] == 0x30364141);
    for (unsigned j = 0; j < p.wordCount; j += 2) {
        auto decoded = decoder.accept(0, p.words[j], p.words[j+1]);
        if (j == 18) expect(decoded && decoded->bytes == field);
        else expect(!decoded);
    }
    // Synthetic identity, split over three UMPs with an interleaved clock.
    expect(!decoder.accept(10, 0x30167e7f, 0x06020001));
    expect(decoder.accept(11, 0x10f80000)->bytes == Message{0xf8});
    expect(!decoder.accept(12, 0x30260622, 0x00000000));
    auto reply = decoder.accept(13, 0x30330117, 0x00000000);
    expect(reply && isSQIdentity(reply->bytes) && reply->ms == 10);
    expect(decoder.accept(15, 0x20e00040)->bytes == Message{0xe0,0,64});
    expect(decoder.accept(16, 0x20d42900)->bytes == Message{0xd4,41});
    expect(decoder.accept(17, 0x20992440)->bytes == Message{0x99,36,64});
    std::cout << "MIDI tests passed without opening any endpoints.\n";
}
