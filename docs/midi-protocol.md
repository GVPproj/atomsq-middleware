# ATOM SQ MIDI reference

Based on a stock ATOM SQ running firmware 1.17 in MIDI mode. MIDI bytes and field IDs are hexadecimal. Note and CC numbers are decimal. [Hardware precautions](testing.md#hardware-verification)

Use the single online PreSonus `ATM SQ` main pair (USB `194f:020a`), not `ATM SQ Control`. **ATOM SQ Middleware** is the separate input your DAW listens to.

The Linux USB reference used cable 0, bulk OUT `02` and IN `81`. Pass MIDI bytes to CoreMIDI without USB framing.

## Known-good LCD transaction

| Action | MIDI bytes |
| --- | --- |
| Enter native mode | `8F 00 7F` |
| After 100 ms, write SQ CHORDS to field 06 | `F0 00 01 06 22 12 06 00 60 50 00 53 51 20 43 48 4F 52 44 53 F7` |
| Release to local control | `8F 00 00` |

The table matches the [captured test fixture](../tests/LcdReference.h). The [LCD check](testing.md#controller-diagnostics) now writes `ATOM SQ MIDDLEWARE` to field 06. Check the longer label on hardware.

The Note Off velocity distinguishes entry from release. Neither requires a reply. Use `MIDISendEventList` by default. `MIDISend` is an explicit diagnostic option, never an automatic retry.

## Local input and activation

- In local mode the page buttons sent no detectable MIDI. Song screen keys 1–6 sent channel 3 CC24–29, value 127 down and 0 up.
- The menu bar app enters native mode directly on **Enable Chords**. It does not infer the stock page or listen for an activation gesture.
- In the CLI, [SongSession](../src/hardware/SongSession.cpp) waits for keys 1 + 6 (`B2 18`, `B2 1D`) within 150 ms, at least 400 ms of overlap and both releases within four seconds. Whether other stock pages share this gesture still needs testing.
- Local pad pitch depends on configuration. Do not infer a pad index from it.
- With Touch set to Pitch, channel 1 bend `E0 lo hi` gave position `lo + 128 × hi`. No separate contact signal was observed. [Native strip behavior](instrument-design.md#strip-contact)

## Native performance input on macOS

All verified on channel 1. CC buttons send 127 down, 0 up.

| Physical control | MIDI | Player interpretation |
| --- | --- | --- |
| Song / Inst / Editor / User | CC32 / 33 / 34 / 35 | Down silences notes and ends the session. Menu **Panic** keeps the session active. |
| Screen keys 1–6 | CC36–41 | [Page controls](../README.md#controls); key 2 selects Sweep |
| Strip contact | CC64 | `B0 40 7F` starts contact; `B0 40 00` ends it. Not DAW sustain. |
| Strip position | `E0 lo hi` | `lo + 128 × hi`; ignore outside contact. Use [tap and swipe evidence](instrument-design.md#strip-contact) to distinguish jumps, movement and brief dropouts. |
| Bottom / top row, left to right | Notes 36–51 / 52–67 | Strike velocity on `90`; `80` or zero-velocity `90` releases |
| Channel pressure | `D0` | Ignore; not a strike |
| Knob 5 | CC18 | Relative steps: bit 6 means negative, low six bits give magnitude. Observed `01`, `06` clockwise and `41`, `46`, `50` counterclockwise |

## Panel output

[Panel](../src/hardware/Panel.cpp) writes `F0 00 01 06 22 12 id R G B align text… F7`. RGB components are 0–127; alignment is center/left/right (`00`/`01`/`02`). Use printable ASCII without a terminator, up to 25 characters for fields 06 and 07, seven elsewhere.

```text
00  01  02    top titles
03  04  05    top values
    06        chord
    07        tones
08  09  0A    bottom values
0B  0C  0D    bottom titles
```

For pad index `i` (0–31), send note `36 + i` with statuses `91`, `92`, `93` for red, green and blue, then `90` for state (`7F` steady, `00` off). Both rows, active highlights and screen key titles have been seen on hardware. Blink, pulse and strip/button LEDs still need verification. Never echo sustain CC64 to the panel: it addresses a strip LED.

## Protocol credits

- [PreSonus ATOM SQ Owner's Manual, section 2](https://pae-web.presonusmusic.com/downloads/products/pdf/ATOM_SQ_Owners_Manual_V4_EN.pdf): MIDI ports, local pages and Touch assignments.
- [producer456hub/atomsq](https://github.com/producer456hub/atomsq/tree/11552886ef1fa1a752aad2753c9da0d3631d9aa2) and [Hamlen's Cantabile notes](https://community.cantabilesoftware.com/t/presonus-atom-sq-review-midi-info/10225): native entry and release messages.
- [JamesB-VS/AtomSQ_Bitwig](https://github.com/JamesB-VS/AtomSQ_Bitwig/tree/850ce138276d5192c8bcaed0a9b4c2424310eb0f): display fields and SysEx layout.
- [forgery810/fl-studio-presonus-atom-sq](https://github.com/forgery810/fl-studio-presonus-atom-sq/tree/5c35e28369166d93e39227b540e5892b617d1c43): controller mappings and lights.
