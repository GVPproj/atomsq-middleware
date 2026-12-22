#include "Packets.h"
#include <algorithm>
#include <stdexcept>

namespace sq {
enum class MessageKind { clock, channelVoice, sysex };

static MessageKind validate(const Message& m) {
    if (m.size() == 1 && m.front() == 0xf8) return MessageKind::clock;
    if (m.size() == 3 && m[0] >= 0x80 && m[0] < 0xf0 && m[1] < 128 && m[2] < 128)
        return MessageKind::channelVoice;
    if (m.size() >= 3 && m.size() <= 62 && m.front() == 0xf0 && m.back() == 0xf7
        && std::all_of(m.begin()+1, m.end()-1, [](Byte b){ return b < 128; }))
        return MessageKind::sysex;
    throw std::invalid_argument("Invalid or oversized outgoing MIDI");
}

void encode(MIDIEventList* list, const Message& m) {
    auto kind = validate(m);
    UInt32 words[20]{};
    int count = 0;
    if (kind == MessageKind::clock) {
        words[count++] = MIDI1UPSystemCommon(0, 0xf8, 0, 0);
    } else if (kind == MessageKind::channelVoice) {
        words[count++] = MIDI1UPChannelVoiceMessage(0, m[0] >> 4, m[0] & 15, m[1], m[2]);
    } else {
        const auto end = m.data() + m.size() - 1;
        for (auto p = m.data() + 1; p != end;) {
            auto next = p + std::min<std::ptrdiff_t>(6, end - p);
            bool first = p == m.data() + 1;
            auto status = first ? (next == end ? kMIDISysExStatusComplete : kMIDISysExStatusStart)
                                : (next == end ? kMIDISysExStatusEnd : kMIDISysExStatusContinue);
            auto chunk = MIDI1UPSysExArray(0, status, p, next);
            words[count++] = chunk.word0;
            words[count++] = chunk.word1;
            p = next;
        }
    }
    auto packet = MIDIEventListInit(list, kMIDIProtocol_1_0);
    if (!MIDIEventListAdd(list, sizeof(*list), packet, 0, count, words))
        throw std::runtime_error("MIDIEventList capacity exceeded");
}

void encode(MIDIPacketList* list, const Message& m) {
    validate(m);
    auto packet = MIDIPacketListInit(list);
    if (!MIDIPacketListAdd(list, sizeof(*list), packet, 0, m.size(), m.data()))
        throw std::runtime_error("MIDIPacketList capacity exceeded");
}

OSStatus sendMessage(MIDIPortRef port, MIDIEndpointRef dest, SendPath path, const Message& m) {
    if (path == SendPath::packetList) {
        MIDIPacketList list{};
        encode(&list, m);
        // Deliberate MIDI 1.0 comparison, never a retry after a failed send.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        return MIDISend(port, dest, &list);
#pragma clang diagnostic pop
    }
    MIDIEventList list{};
    encode(&list, m);
    return MIDISendEventList(port, dest, &list);
}

std::optional<Event> Decoder::accept(double time, UInt32 a, UInt32 b) {
    if ((a >> 28) != 3) {
        Byte status = Byte(a >> 16);
        Message m{status};
        if (status < 0xf0 || status == 0xf1 || status == 0xf2 || status == 0xf3)
            m.push_back(Byte(a >> 8));
        if (status < 0xc0 || (status >> 4) == 0xe || status == 0xf2)
            m.push_back(Byte(a));
        return Event{time, std::move(m)};
    }

    // SysEx7 can span several callbacks. Use the first fragment's time.
    auto kind = (a >> 20) & 15, count = (a >> 16) & 15;
    if (kind <= 1) {
        sysex = {0xf0};
        sysexTime = time;
    }
    if (kind > 3 || count > 6 || sysex.size() + count > 4095) sysex.clear();
    if (sysex.empty()) return {};
    Byte data[] = {Byte(a >> 8), Byte(a), Byte(b >> 24), Byte(b >> 16), Byte(b >> 8), Byte(b)};
    sysex.insert(sysex.end(), data, data + count);
    if (kind == 0 || kind == 3) {
        sysex.push_back(0xf7);
        Event event{sysexTime, {}};
        sysex.swap(event.bytes);
        return event;
    }
    return {};
}
}
