#pragma once
#include "Instrument.h"
#include <array>
#include <optional>
#include <random>
#include <span>

namespace sq::instrument {
// Semantic soft keys, not physical MIDI addresses.
enum SongButton : std::uint8_t { chordButton, sweepButton, holdButton, learnButton,
                                 patternButton, clearButton };

// Pads 0..15 = roots, 16/17 = major/minor. Encoder 4 sets the roll gap in ms.
class Chords {
public:
    explicit Chords(Output& output);
    void handle(SongTime now, std::span<const Event> scan = {});
    void handle(SongTime now, Event event) { handle(now, std::span(&event, 1)); }
    void stop();
    bool sweeping() const { return sweep; }

private:
    Output& out;
    ChordEngine engine;
    static constexpr int roots = 16;
    std::array<bool, roots> active{};
    Quality quality = Quality::major;
    std::optional<Chord> learned, capture;
    enum class Pattern { up, down, alternate, random };
    Pattern pattern = Pattern::up;
    bool nextDown = false;
    std::minstd_rand random;
    int gapMs = 0;
    bool sweep = false, hold = false;
    void showVoicing();
    void showChord(const Chord& chord);
    void orderRoll(Chord& chord);
    void press(int pad, int velocity);
    void setLight(int pad, bool on);
    void clearLights();
};
}
