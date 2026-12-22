# ATOM SQ Middleware

Custom middleware that adds alternative features to the Presonus Atom SQ controller.  No custom firmware required!  This app sits between your controller and your DAW and swaps in different MIDI functionality with hardware control and custom parameters visible on the controller.

<img src="docs/menu-preview.png" width="680" alt="ATOM SQ Middleware before and after enabling Chords, with simulated pad and chord data">

## Getting started

Requires macOS 13 or later.

1. Connect your ATOM SQ via USB in MIDI mode.
2. Open **ATOM SQ Middleware**.
3. Select **ATOM SQ Middleware** as your instrument track's only MIDI input.
4. Click **Enable Chords** in the menu bar.
5. Play the bottom row of pads.

Click **Panic** to silence all notes or **Disable Chords** to return to normal operation.

## Controls

| Control | Function |
| --- | --- |
| Bottom pads | Chord roots |
| First two top pads | Major / minor |
| Knob 5 | Roll speed |
| Chord | Play chords with pads |
| Sweep | Strum chords with the touch strip |
| Hold | Latch the selected chord |
| Learn | Hold and tap pads to create a custom chord |
| Pattern | Change roll direction |
| Clear | Reset to the last preset |

## Documentation

- [Setup and troubleshooting](docs/testing.md)
- [Building from source](docs/build.md)
- [Command-line player](docs/cli.md)
- [Instrument design](docs/instrument-design.md)
- [MIDI protocol](docs/midi-protocol.md)
- [Known issues](https://github.com/GVPproj/atomsq-middleware/issues)

[MIT License](LICENSE)
