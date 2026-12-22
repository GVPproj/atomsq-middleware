#pragma once
#include "hardware/MidiTransport.h"
#include <CoreMIDI/CoreMIDI.h>
#include <optional>

namespace sq {
// MIDI 1.0 Universal MIDI Packets. SysEx7 omits the F0/F7 delimiters.
void encode(MIDIEventList* list, const Message& bytes);
// MIDI 1.0 byte stream, including SysEx delimiters.
void encode(MIDIPacketList* list, const Message& bytes);

enum class SendPath { eventList, packetList };
OSStatus sendMessage(MIDIPortRef port, MIDIEndpointRef dest, SendPath path, const Message& bytes);

struct Event {
    double ms; // CoreMIDI host timestamp in milliseconds
    Message bytes;
};
class Decoder {
public:
    std::optional<Event> accept(double time, UInt32 a, UInt32 b = 0);
private:
    Message sysex;
    double sysexTime = 0;
};
}
