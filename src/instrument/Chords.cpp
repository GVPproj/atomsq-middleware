#include "Chords.h"
#include <algorithm>
#include <string>

namespace sq::instrument {
static constexpr std::string_view patterns[] = {"Up", "Down", "Up/Down", "Random"};

Chords::Chords(Output& output) : out(output), engine(output) {
    out.text(0, "CHORD");
    out.text(1, "SWEEP");
    out.text(2, "HOLD");
    out.text(3, "CHORD");
    out.text(4, "Block");
    out.text(5, "Off");
    showVoicing();
    out.text(9, patterns[0]);
    out.text(11, "LEARN");
    out.text(12, "PATTERN");
    out.text(13, "CLEAR");
}

void Chords::showVoicing() {
    auto& shape = capture ? capture : learned;
    if (shape) {
        out.text(6, capture ? "Learning" : "Custom");
        out.text(8, std::to_string(shape->count) + "/" + std::to_string(Chord::capacity));
    } else {
        out.text(6, quality == Quality::major ? "Major" : "Minor");
        out.text(8, "");
    }
    out.text(7, "");
}

void Chords::showChord(const Chord& chord) {
    static constexpr const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    std::string title = names[chord.root % 12];
    if (learned) title += " Custom";
    else if (quality == Quality::minor) title += "m";
    out.text(6, title);
    std::string tones;
    for (int i = 0; i < chord.count; ++i) {
        if (i) tones += ' ';
        tones += names[(chord.root + chord.intervals[i]) % 12];
    }
    out.text(7, tones);
    if (!learned) out.text(8, "");
}

void Chords::setLight(int pad, bool on) {
    if (active[pad] == on) return;
    active[pad] = on;
    out.padLight(pad, on);
}

void Chords::clearLights() {
    for (int i = 0; i < roots; ++i) setLight(i, false);
}

void Chords::stop() {
    // Don't advance a stale clock and play queued attacks during cleanup.
    engine.panic();
    clearLights();
    capture.reset();
    hold = false;
    out.text(5, "Off");
    showVoicing();
}

void Chords::handle(SongTime now, std::span<const Event> scan) {
    // Cancel every released root before a late tick can sound any of them.
    // A mode change also ends the previous gesture, at this scan's time.
    auto strike = [](Event e) { return e.kind == Event::padDown && e.value >= 1 && e.value <= 127; };
    std::array<bool, roots> up{};
    std::array<bool, 6> down{};
    bool learnUp = false;
    int lastRoot = -1;
    for (auto e : scan) {
        if (e.kind == Event::padUp && e.index < roots) up[e.index] = true;
        if (e.kind == Event::buttonDown && e.index < down.size()) down[e.index] = true;
        if (e.kind == Event::buttonUp && e.index == learnButton) learnUp = true;
        if (strike(e) && e.index < roots) lastRoot = e.index;
    }
    bool modeChange = down[sweepButton] != down[chordButton] && sweep != down[sweepButton];
    bool nextHold = hold != down[holdButton];
    bool cancel = down[clearButton] || modeChange || down[learnButton]
               || (hold && !nextHold) || (nextHold && lastRoot >= 0);
    std::array<int, roots> released;
    int count = 0;
    for (int i = 0; i < roots; ++i) {
        if (active[i] && (cancel || (!nextHold && up[i]))) released[count++] = i;
    }
    engine.advanceTo(now, std::span(released).first(count));
    for (int i = 0; i < count; ++i) setLight(released[i], false);
    if (down[learnButton] || (down[clearButton] && capture)) capture.emplace();
    if (learnUp && capture) {
        if (capture->count) learned = capture;
        capture.reset();
    }
    if (down[clearButton]) {
        learned.reset();
        showVoicing();
        return;
    }
    if (down[learnButton] || learnUp) showVoicing();
    if (down[holdButton]) {
        hold = nextHold;
        out.text(5, hold ? "On" : "Off");
        if (!hold) showVoicing();
    }
    if (modeChange) {
        sweep = !sweep;
        out.text(3, sweep ? "SWEEP" : "CHORD");
        showVoicing();
    }

    if (down[patternButton]) {
        pattern = Pattern((int(pattern) + 1) % std::size(patterns));
        nextDown = false;
        out.text(9, patterns[int(pattern)]);
    }

    for (auto e : scan) {
        switch (e.kind) {
        case Event::padUp:
        case Event::buttonUp:
        case Event::buttonDown:
            break;
        case Event::turn:
            if (e.index == 4) {
                gapMs = std::clamp(gapMs + e.value, 0, 250);
                out.text(4, gapMs ? std::to_string(gapMs) + "ms" : "Block");
            }
            break;
        case Event::padDown:
            if (!strike(e)) break;
            if (capture) {
                if (e.index < 32 && capture->addNote(e.index)) showVoicing();
            } else if (!hold || e.index >= roots || e.index == lastRoot) press(e.index, e.value);
            break;
        case Event::touch:
        case Event::resume:
            engine.touchDown(e.value / 16383.0, e.kind == Event::resume);
            break;
        case Event::move:
            engine.move(e.value / 16383.0);
            break;
        case Event::lift:
            engine.lift();
            break;
        }
    }
}

void Chords::orderRoll(Chord& chord) {
    auto first = chord.intervals.begin();
    auto end = first + chord.count;
    if (pattern == Pattern::random) std::shuffle(first, end, random);
    if (pattern == Pattern::down || (pattern == Pattern::alternate && nextDown))
        std::reverse(first, end);
    if (pattern == Pattern::alternate) nextDown = !nextDown;
}

void Chords::press(int pad, int velocity) {
    if (pad == 16 || pad == 17) {
        quality = pad == 16 ? Quality::major : Quality::minor;
        learned.reset();
        if (hold && std::ranges::find(active, true) != active.end())
            out.text(8, quality == Quality::major ? "Major" : "Minor");
        else showVoicing();
        return;
    }
    if (pad >= roots || active[pad]) return;
    auto chord = learned.value_or(Chord{60 + pad, quality});
    chord.root = 60 + pad;
    if (sweep) {
        engine.select(pad, chord, velocity);
        clearLights(); // only the latest selection owns the strip
    } else {
        auto roll = chord;
        if (gapMs) orderRoll(roll);
        engine.press(pad, roll, velocity, std::chrono::milliseconds(gapMs));
    }
    showChord(chord);
    setLight(pad, true);
}
}
