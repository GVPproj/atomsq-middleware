#pragma once
#include "ChordEngine.h"
#include <cstdint>
#include <string_view>

namespace sq::instrument {
// The adapter maps physical controls to zero-based indices, not MIDI numbers.
// Call handle(time, scan) serially with monotonic microseconds since entry.
// One scan = simultaneous controls (one edge per control); release and mode
// changes precede new presses. Tick with handle(time) even when idle.
// stop() silences the instrument but keeps its learned voicing for this session.
struct Event {
    enum Kind : std::uint8_t { padDown, padUp, buttonDown, buttonUp, turn, touch, move, lift, resume } kind;
    std::uint8_t index = 0;
    std::int16_t value = 0; // strike 1..127, signed turn delta, or position 0..16383
};

// The adapter must outlive the instrument. Queue NoteSink::emit in order;
// text/LED changes may be coalesced. No blocking I/O or re-entry here.
struct Output : NoteSink {
    virtual void text(int field, std::string_view label) = 0;
    virtual void padLight(int index, bool on) = 0;
};
}
