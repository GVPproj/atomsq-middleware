# ATOM SQ Middleware

Middleware that adds new modes and features to the Presonus Atom SQ controller.  No custom firmware required!  Still just a proof of concept, but if you have ideas for features let me know :)

<img src="docs/menu-preview.png" width="680" alt="ATOM SQ Middleware before and after enabling Chords, with simulated pad and chord data">

## Getting started

Requires macOS 13 or later.

1. Connect your ATOM SQ via USB in MIDI mode.
2. Open **ATOM SQ Middleware**.
3. Enable **ATOM SQ Middleware** as your DAW MIDI input.
4. Click **Enable Chords** in the menu bar.
5. Play the bottom row of pads.

Click **Panic** to silence all notes or **Disable Chords** to return to normal operation.

## Documentation

- [Setup and troubleshooting](docs/testing.md)
- [Building from source](docs/build.md)
- [Command-line player](docs/cli.md)
- [Instrument design](docs/instrument-design.md)
- [MIDI protocol](docs/midi-protocol.md)

[MIT License](LICENSE)
