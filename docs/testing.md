# Testing and recovery

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| A note won't stop | Click **Panic**. In the CLI, press **Song** to exit. If you still hear a note, mute the track and stop the instrument in your DAW. |
| Waiting for ATOM SQ | Connect one SQ by USB in MIDI mode. Check that the main input and output are both named `ATM SQ`. A renamed, offline or duplicate port can prevent detection. Don't substitute `ATM SQ Control`. |
| Cannot register ATOM SQ Middleware | Quit the other copy of the app or [stop the CLI](#switch-from-the-cli), then click **Retry MIDI**. |
| Connected but silent | Click **Enable Chords**. Press screen key 1 to leave Sweep, then hold the leftmost bottom pad. If the menu shows a chord, check [DAW routing](#play-on-macos). If the track gets MIDI but makes no sound, check its instrument and audio output. |
| Extra notes | Monitor **ATOM SQ Middleware** on one track only. Check other armed tracks for **All Inputs** or the raw SQ. Turn off any route back to the SQ. |
| Gaps during fast sweeps | Try a slower pass. The strip can report a [brief lift](instrument-design.md#strip-contact) even when your finger stays down. |

### Switch from the CLI

Run `build/sq-play --quit` from your checkout (`build-release/sq-play --quit` for the app build), or press Ctrl-C in the foreground terminal. If you installed the [CLI login agent](cli.md#remove-the-cli-login-agent), remove it before using **Launch at login** in the app.

### Restore local control

Click **Disable Chords** or press **Song**, **Inst**, **Editor** or **User**. Quit the app or CLI normally. A crash, forced quit or disconnect can prevent the SQ from receiving the release message.

If the panel is still stuck, stop. Never send a release after passive monitoring. For a manual release, first confirm that this player took over the panel, the same verified SQ is still connected and no other client owns it. With the player's approval, run `build/sq-diag release --device 'ATM SQ'` from the [CLI build](cli.md#build-and-test). The stock panel should return.

## Play on macOS

You'll need macOS 13 or later, one ATOM SQ connected by USB in MIDI mode, and a DAW with a software instrument. [Build the app and DMG](build.md) first.

**Check MIDI mode.** Before opening your DAW, press the round **Setup** button on the SQ. Use the page arrows below the screen encoder to reach page 2. Check that **MIDI Mode** (bottom right) is selected. If you use MCU or HUI, note your setting before switching to MIDI Mode. Press **Inst** to leave Setup.

1. Open `ATOM SQ Middleware.dmg`, drag **ATOM SQ Middleware** to **Applications** and open the app. Click the six-pad icon in the menu bar. With the SQ connected, look for **ATOM SQ · Connected**.
2. Leave the SQ unassigned as a control surface. In your DAW, load a software instrument on a MIDI track and turn the volume down. Enable and monitor **ATOM SQ Middleware** only. Monitoring the raw SQ or **All Inputs** as well can double the notes. Don't route MIDI back to the SQ.
3. In **Ableton Live 12**, go to **Settings → Link, Tempo & MIDI** and turn on **Track** for the **ATOM SQ Middleware** input. Leave **Sync** and **Remote** off. On the track, set **MIDI From** to **ATOM SQ Middleware → All Channels** and **Monitor** to **In**.
4. Release all pads and click **Enable Chords**. Give the labels and lights two seconds to appear. Hold the **leftmost bottom pad**. You should hear C major (C–E–G, MIDI 60, 64 and 67). Release the pad to stop.

**If a note sticks, click Panic.** It stops the notes, cancels rolls and turns off Hold. You can keep playing with the same learned chord. [No sound or no connection?](#troubleshooting)

Closing the menu keeps Chords running. Click **Disable Chords** or press **Song**, **Inst**, **Editor** or **User** to give the panel back to the SQ. You may need to press the page button again. The MIDI input stays available until you quit the app.

### Playing tips

Count pads from the left. The six screen keys are numbered 1–3 above the display and 4–6 below it.

**Learn a chord.** Hold Learn and tap bottom pads 1, 5, 8 and 12 for C–E–G–B. Release Learn. The first pad sets the root, so playing pad 3 now gives you D–F♯–A–C♯.

**Try Sweep.** Press key 2 and hold a bottom pad. The pad selects the root silently. Slide along the strip. Each note rings as you add the next. Reverse direction to play back down. Lifting your finger stops the notes even with Hold on. Press key 1 to return to chords and rolls.

## Known limitations

- The app starts with Chords disabled, even with **Launch at login** on. After a USB reconnect, click **Enable Chords** to start a fresh session.
- Use one SQ at a time. The app and [command-line player](cli.md) share a MIDI input and can't run at the same time.
- Very fast sweeps can have audible gaps. [Extended playback, page changes and USB reconnects](#hardware-verification) still need testing in Live 12.
- The app is ad-hoc signed for local use, not Developer ID signed or notarized. macOS may block a copy downloaded from another computer.

## Offline checks

Run [CTest](build.md) without a controller. Both commands below require macOS. They use the [CLI build](cli.md#build-and-test); replace `build/` with `build-release/` for the app build.

- `build/sq-diag lcd --dry-run` should print simulated entry, a field 06 write and release.
- Optional: `build/sq-loopback` checks bytes and timestamps through private MIDI endpoints. It can't verify the USB connection or DAW routing.

## Hardware verification

These checks are opt-in. Get the player's approval for each one and **separate permission before unplugging**. Start at low volume with one idle SQ in MIDI mode. Use one player at a time. Leave the SQ unassigned as a DAW control surface. Keep stock firmware, drivers and settings. Don't send clock, identity or transport probes or try alternate ports.

For playback, use the [Live 12 routing](#play-on-macos). Record the track and compare MIDI with what you hear. Note any extra, missing or late notes. Stop if a device is missing or ambiguous, notes stick or the panel doesn't return to local control.

### Menu bar app

| Try this | Expect |
| --- | --- |
| Launch with the SQ attached, then reopen the app. | Stock controls still work. One MIDI input appears. Reopening shows the menu without interrupting playback. |
| Release the pads and click **Enable Chords**. Try each stock starting page separately. | Labels and pad lights appear without a key gesture. **Show chord in menu bar** follows the selected chord when switched on. |
| From the installed copy in Applications, opt into **Launch at login** and log in again. Turn it off after the check. | The MIDI input appears with Chords off. |

### Ableton Live 12

| Try this | Expect |
| --- | --- |
| In a fresh session, hold the leftmost bottom pad and release it. | C–E–G (60, 64, 67) once each, then silence. No raw SQ notes or feedback. |
| Turn knob 5 up and release a pad partway through a roll. | Notes stop on release. No later attacks. |
| [Learn C–E–G–B](#playing-tips), switch on Hold, play a slow roll and click **Panic** during it. Play the same pad again. | Panic stops the roll and turns off Hold. The learned chord still plays. |
| Play for more than five minutes. Test **Song**, **Inst**, **Editor** and **User** in separate sessions. Each time, turn on Hold, tap and release a pad, then press the page button while the chord rings. | No timeout. Each exit silences the chord and returns local control. Note any second press needed. Re-enable without changing Live's input. |
| Try **Disable Chords** and **Quit ATOM SQ Middleware** separately while playing. | Both stop playback and restore local control. Only Quit removes the input. |

### Sweep checks

Start with the default major chord. Press screen key 2 and hold the leftmost bottom pad. The selection should be silent.

| Try this | Expect |
| --- | --- |
| Slide left to right, then lift. Repeat and reverse without lifting. | C–E–G, silence on lift, no return notes. Reversing plays C–E–G–E–C. |
| Turn on Hold and release the pad. Rest a finger on the strip, cross the center and lift. Touch again. | A stationary touch doesn't time out. Lift stops the notes but keeps the root selected. |
| Alternate taps at the two ends. | Only C and G, no E in between. |
| Learn C–E–G–B and select C again. Compare medium and fast swipes in both directions. | All four notes in order. Record the speed and direction of any gaps, late notes or duplicates. |
| Change root mid-sweep. Switch to Chord, try a roll, then return to Sweep and exit with Song while playing. | A new root needs fresh strip contact. Switching stops the old gesture. Exit silences the notes and restores the panel. |

### Persistent helper

Quit the app and [start the CLI](cli.md#play-on-macos). Before arming, try launching a second helper. It should fail without disrupting the first. The SQ should still work locally and Live should show one input.

Arm the helper and use the Song gesture. Repeat the extended playback and page exits above, arming again each time. Run `build/sq-play --quit` during a chord. Expect silence, local control and removal of the MIDI input.

### USB reconnect

**Only with explicit permission to unplug**, test the app and persistent CLI separately.

1. Disconnect during a roll, a latched chord and a held Sweep in separate runs. Expect silence, no late attacks and no change to Live's selected input.
2. Reconnect one SQ. The app should show **Connected**, not **Enabled**. Neither an old gesture nor a fresh pad strike should generate notes yet.
3. Click **Enable Chords** or re-arm the CLI and use the Song gesture. Play without restarting Live or reselecting the input. Check the recording for duplicates.

### Controller diagnostics

Quit both players first. Run `build/sq-diag routes` to check for one online main pair on the same PreSonus device and entity with Apple's USB MIDI driver.

| Command | Procedure and expected result |
| --- | --- |
| `build/sq-diag monitor --device 'ATM SQ' --seconds 15` | Compare keys 1 + 6 on Song, Inst, Editor and User. The monitor opens no output. Look for [Song key messages](midi-protocol.md#local-input-and-activation) and record any other page that shares them. |
| `build/sq-diag native --device 'ATM SQ' --seconds 20` | Touch, hold, reverse, lift and touch again. Expect CC64 contact around pitch bends and a return to local control at timeout. |
| `build/sq-diag lcd --device 'ATM SQ' --seconds 5` | Look for `ATOM SQ MIDDLEWARE` in field 06, then the stock panel. A send log alone doesn't confirm the display changed. |
