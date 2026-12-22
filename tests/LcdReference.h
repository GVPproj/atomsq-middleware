#pragma once
#include "hardware/MidiTransport.h"

// Main-pair MIDI bytes from the Linux capture in docs/midi-protocol.md.
inline const std::vector<sq::Message> lcdReference{
    {0x8f,0,0x7f},
    {0xf0,0,1,6,0x22,0x12,6,0,0x60,0x50,0,'S','Q',' ','C','H','O','R','D','S',0xf7},
    {0x8f,0,0}
};
