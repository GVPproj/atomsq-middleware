# Command-line player

Use `sq-play` instead of the menu bar app if you want to start Chords from the SQ's Song page. Both publish **ATOM SQ Middleware**. Quit one before starting the other.

## Build and test

The player needs macOS, Apple Command Line Tools and CMake 3.20 or newer. On Linux the same commands build the portable libraries and tests with a C++20 compiler. Run from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

The [app build](build.md) also builds the CLI tools. If you used that build, substitute `build-release/` for `build/` throughout this guide.

## Play on macOS

1. Connect one idle SQ in MIDI mode. Start the player from the repository root and leave the terminal open:

   ```sh
   build/sq-play --device 'ATM SQ' --persistent &
   ```

2. [Set up your DAW](testing.md#play-on-macos) to monitor **ATOM SQ Middleware** only. The helper won't take over the SQ until you arm it and use the screen keys.
3. Open **Song** on the SQ. Run:

   ```sh
   build/sq-play --arm
   ```

4. Within 30 seconds, press screen keys **1 + 6** together, hold for a second, then release both. Give the labels and lights two seconds to appear. Hold the leftmost bottom pad for C major. See [Controls](../README.md#controls).

There's no playing time limit. Press **Song**, **Inst**, **Editor** or **User** to silence the notes and leave Chords. Press the page button again if needed. After an exit or USB reconnect, repeat steps 3 and 4. Hold and learned chords reset, but you can keep the same MIDI input selected.

To remove the MIDI input, run `build/sq-play --quit` or press Ctrl-C if the player is in the foreground.

## Timed session

With no app or helper running, use this command for a single session:

```sh
build/sq-play --device 'ATM SQ' --seconds 180 --panel-preview
```

The timer (1–300 seconds) includes setup. The player arms immediately. Use the same Song gesture without running `--arm`. Omit `--panel-preview` for a single display field without pad lights. Exit, timeout or disconnect stops the process.

## Optional start at login

Use either the app's **Launch at login** setting or this CLI setup, never both. Quit the helper, then run these commands once from the repository root. The LaunchAgent starts the helper without arming it. Keep the executable at this path.

```sh
agent="$HOME/Library/LaunchAgents/org.gvpproj.sq-chords.plist"
mkdir -p "$HOME/Library/LaunchAgents"
test ! -e "$agent" && test -x "$PWD/build/sq-play" &&
  plutil -create xml1 "$agent" &&
  plutil -insert Label -string org.gvpproj.sq-chords "$agent" &&
  plutil -insert ProgramArguments -json '["--device","ATM SQ","--persistent"]' "$agent" &&
  plutil -insert ProgramArguments.0 -string "$PWD/build/sq-play" "$agent" &&
  plutil -insert RunAtLoad -bool true "$agent" &&
  launchctl bootstrap "gui/$(id -u)" "$agent"
```

Use `build/sq-play --arm` as usual. After `--quit`, start it again with `launchctl kickstart "gui/$(id -u)/org.gvpproj.sq-chords"` or wait for the next login.

### Remove the CLI login agent

Quit the CLI and remove only the agent you created using the instructions above:

```sh
agent="$HOME/Library/LaunchAgents/org.gvpproj.sq-chords.plist"
launchctl bootout "gui/$(id -u)" "$agent"
rm "$agent"
```
