# How Chords works

[Play on macOS](testing.md#play-on-macos) · [MIDI map](midi-protocol.md) · [Hardware checks](testing.md#hardware-verification)

## From pad to DAW

1. [CoreMidi](../src/platform/CoreMidi.cpp) queues timestamped input. Logging, allocation, rendering and MIDI sends stay off the callback thread so they can't hold up incoming MIDI.
2. [SongSession](../src/hardware/SongSession.cpp) maps the physical controls to zero-based [events](../src/instrument/Instrument.h). Only generated performance messages reach the DAW. Labels and lights go back to the SQ.
3. [Chords](../src/instrument/Chords.cpp) handles presets, learned intervals, Hold and roll order. [ChordEngine](../src/instrument/ChordEngine.cpp) schedules notes and divides the strip into one zone per chord tone. Both run without CoreMIDI or a physical controller.

## Timing and cleanup

Use monotonic microseconds since entry. Process simultaneous controls together, but keep repeated presses and releases in order. Tick the instrument even when idle so rolls keep playing. If a release and an overdue roll arrive in the same poll, cancel the released pad's pending notes first.

Send notes in order with the current host time. They're already due, and `MIDIReceivedEventList` doesn't interpret timestamp zero as “now”. If two pads share a pitch, only the last release sends its note-off.

Notes take priority over panel updates. A fresh [Panel](../src/hardware/Panel.cpp) combines pending changes for each session. Wait 100 ms for native mode to settle, then send at most one panel message every 10 ms.

Panic and shutdown both stop the roll without advancing it. Send sustain-off, outstanding note-offs and all-notes-off before closing the output. Panic clears Hold and strip contact but keeps the learned chord. Ending the session also discards the instrument and releases the panel if the player took control.

## Activation and reconnects

The [app](../app/Engine.mm) and [CLI](../tools/play.cpp) reserve the same local control port before creating **ATOM SQ Middleware**. Only one player can run per login session. [Player](../src/platform/Player.cpp) checks the USB pair periodically, on route changes and before activation. After device loss or overflow it opens a fresh input port so old callbacks can't replay notes. The DAW input stays available across sessions.

- **App:** A dedicated thread runs MIDI and USB checks. SwiftUI sends requests and receives snapshots of the display and root lights. The app declines remote commands. After validation, an **Enable Chords** click must be less than a second old and refer to the same connection. Ignore input captured before the panel takeover completes.
- **Persistent CLI:** Ignore input from before `--arm`. The [Song gesture](midi-protocol.md#local-input-and-activation) must complete within 30 seconds. There's no timeout once playing. Timed sessions instead arm at launch and stop at exit, disconnect or the deadline.

Neither persistent player activates on reconnect. [Extended playback and physical USB checks](testing.md#usb-reconnect) are still open.

## Strip contact

In native mode, CC64 marks contact and lift. A stationary finger may send nothing, so don't time out a touch. Ignore bends outside contact. Changing root or switching between Chord and Sweep ends the gesture. Local Pitch mode behaves differently: the position can glide back to center after lift.

[Session tests](../tests/session.cpp) replay examples that explain three decisions in the [strip adapter](../src/hardware/SongSession.cpp):

- **End taps.** The SQ can report alternating taps as one contact. Recorded jumps between ends were at least 15,232 units, while the largest step in a fast one-finger swipe was 2,368. A step over 12,288 starts a new pluck without playing the notes in between.
- **False midpoint.** One pair of taps produced `64 → 7808 → 16383` in 21 ms. Playing the middle sample would add E between C and G. Ignore a step over 6,144 into the center band (8192 ± 1024) if the samples have distinct timestamps at most 15 ms apart.
- **Interrupted swipe.** A fast swipe across C–E–G–B played C and E, reported a lift near the center and resumed at the far edge 73 ms later. Every lift silences notes immediately. If it occurs in the center band within 200 ms of an outer eighth and 40 ms of the last sample, a first position at the opposite outer eighth within 90 ms of lift resumes the swipe. Play G and B at that point, without repeating E.

These thresholds can't distinguish a dropout from a deliberate lift with the same timing. A fast swipe can still sound uneven, and a quick re-touch may play intermediate notes. [Compare recorded MIDI with the sound in Live 12](testing.md#sweep-checks) before changing the thresholds.
