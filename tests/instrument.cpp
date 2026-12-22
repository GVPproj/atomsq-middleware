#include "instrument/Chords.h"
#include <stdexcept>
#include <string>
#include <vector>

using namespace sq;
using namespace sq::instrument;
using namespace std::chrono_literals;
using enum NoteEvent::Type;

namespace {
void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Simulation : Output {
    std::vector<NoteEvent> notes;
    std::array<bool, 32> lights{};
    std::array<std::string, 14> fields;
    void emit(NoteEvent e) noexcept override { notes.push_back(e); }
    void text(int field, std::string_view label) override { fields.at(field) = label; }
    void padLight(int index, bool on) override { lights.at(index) = on; }
    void check(std::vector<NoteEvent> expected) {
        expect(notes == expected, "unexpected note, timing or order");
        notes.clear();
    }
};

void blockAndRoll() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::padDown, 0, 90});
    page.handle(1ms, {Event::padDown, 0, 50});
    page.handle(2ms, {Event::padDown, 17, 80});
    expect(s.fields[6] == "Minor" && s.lights[0], "quality and root feedback");
    page.handle(3ms, {Event::padDown, 4, 70}); // Em shares E and G with C
    page.handle(4ms, {Event::padUp, 0});
    expect(!s.lights[0] && s.lights[4], "shared pitches don't imply shared lights");
    page.handle(5ms, {Event::padUp, 4});
    s.check({{0ms,on,60,90},{0ms,on,64,90},{0ms,on,67,90},{3ms,on,71,70},
             {4ms,off,60},{5ms,off,64},{5ms,off,67},{5ms,off,71}});

    page.handle(10ms, {Event::turn, 4, 10});
    page.handle(10ms, {Event::padDown, 0, 100});
    page.handle(11ms, {Event::turn, 4, -20}); // held root keeps original gap
    page.handle(19ms);
    s.check({{10ms,on,60,100}});
    page.handle(20ms);
    page.handle(35ms, {Event::padUp, 0}); // even an overdue attack is cancelled
    page.handle(50ms);
    s.check({{20ms,on,63,100},{35ms,off,60},{35ms,off,63}});
}

void holdReplacesEvenAnOverdueRoll() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, holdButton});
    page.handle(0ms, {Event::turn, 4, 10});
    page.handle(0ms, {Event::padDown, 0, 90});
    page.handle(2ms, {Event::padUp, 0});
    page.handle(10ms);
    expect(s.lights[0], "held root stays lit");
    page.handle(25ms, {Event::padDown, 2, 80});
    page.handle(26ms, {Event::padUp, 2});
    page.handle(35ms);
    expect(!s.lights[0] && s.lights[2], "new root replaces the latch");
    page.handle(50ms, {Event::buttonDown, holdButton});
    page.handle(1s);
    s.check({{0ms,on,60,90},{10ms,on,64,90},{25ms,off,60},{25ms,off,64},
             {25ms,on,62,80},{35ms,on,66,80},{50ms,off,62},{50ms,off,66}});
}

void learnAndTranspose() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, learnButton});
    // C in first inversion, anchored on the first pad, with an octave spread.
    for (std::uint8_t pad : {12, 4, 7, 4, 24}) {
        page.handle(1ms, {Event::padDown, pad, 80});
        page.handle(1ms, {Event::padUp, pad});
    }
    page.handle(3ms, {Event::buttonUp, learnButton});
    s.check({});
    page.handle(5ms, {Event::padDown, 2, 70});
    page.handle(6ms, {Event::padUp, 2});
    s.check({{5ms,on,54,70},{5ms,on,57,70},{5ms,on,62,70},{5ms,on,74,70},
             {6ms,off,54},{6ms,off,57},{6ms,off,62},{6ms,off,74}});
}

void heldSweepAndClear() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, learnButton});
    for (std::uint8_t pad : {0, 5, 12}) page.handle(0ms, {Event::padDown, pad, 50});
    page.handle(0ms, {Event::buttonUp, learnButton});
    page.handle(1ms, {Event::buttonDown, sweepButton});
    page.handle(2ms, {Event::buttonDown, holdButton});
    page.handle(3ms, {Event::padDown, 2, 75});
    page.handle(4ms, {Event::padUp, 2});
    s.check({});
    page.handle(10ms, {Event::touch, 0, 0});
    page.handle(70ms, {Event::move, 0, 16383});
    page.handle(71ms, {Event::lift});
    page.handle(80ms, {Event::touch, 0, 16383});
    page.handle(140ms, {Event::move, 0, 0});
    page.handle(141ms, {Event::buttonDown, clearButton});
    page.handle(142ms, {Event::touch, 0, 0});
    s.check({{10ms,on,62,75},{31ms,on,67,75},{51ms,on,74,75},
             {71ms,off,62},{71ms,off,67},{71ms,off,74},
             {80ms,on,74,75},{101ms,on,67,75},{121ms,on,62,75},
             {141ms,off,62},{141ms,off,67},{141ms,off,74}});
    expect(!s.lights[2], "Clear forgets the selected pad");
    page.handle(150ms, {Event::buttonDown, chordButton});
    page.handle(151ms, {Event::padDown, 0, 70});
    s.check({{151ms,on,60,70},{151ms,on,64,70},{151ms,on,67,70}});
}

void resumeWithinSameZone() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, learnButton});
    page.handle(0ms, {Event::padDown, 0, 80});
    page.handle(0ms, {Event::padDown, 7, 80});
    page.handle(0ms, {Event::buttonUp, learnButton});
    page.handle(1ms, {Event::buttonDown, sweepButton});
    page.handle(2ms, {Event::padDown, 0, 75});
    page.handle(3ms, {Event::touch, 0, 9000});
    page.handle(4ms, {Event::lift});
    page.handle(5ms, {Event::move, 0, 0});
    page.handle(50ms, {Event::resume, 0, 16383});
    s.check({{3ms,on,67,75},{4ms,off,67}});
    page.handle(50ms, {Event::move, 0, 0}); // reversal can still pluck C
    page.handle(51ms, {Event::lift});
    page.handle(60ms, {Event::touch, 0, 0}); // a genuine re-touch repeats C
    s.check({{50ms,on,60,75},{51ms,off,60},{60ms,on,60,75}});
}

void rollPatterns() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::turn, 4, 10});
    page.handle(0ms, {Event::buttonDown, patternButton}); // Down
    page.handle(0ms, {Event::padDown, 0, 80});
    page.handle(1ms, {Event::buttonDown, patternButton}); // Alternate on subsequent presses
    page.handle(20ms);
    s.check({{0ms,on,67,80},{10ms,on,64,80},{20ms,on,60,80}});
    page.handle(21ms, {Event::padUp, 0});
    page.handle(30ms, {Event::padDown, 0, 80});
    page.handle(50ms);
    page.handle(51ms, {Event::padUp, 0});
    page.handle(60ms, {Event::padDown, 0, 80});
    page.handle(80ms);
    s.check({{21ms,off,67},{21ms,off,64},{21ms,off,60},
             {30ms,on,60,80},{40ms,on,64,80},{50ms,on,67,80},
             {51ms,off,60},{51ms,off,64},{51ms,off,67},
             {60ms,on,67,80},{70ms,on,64,80},{80ms,on,60,80}});
    page.handle(81ms, {Event::padUp, 0});
    page.handle(82ms, {Event::buttonDown, patternButton}); // Random
    page.handle(90ms, {Event::padDown, 0, 75});
    page.handle(110ms);
    expect(s.notes.size() == 6, "random roll has three attacks");
    for (int pitch : {60, 64, 67}) {
        int count = 0;
        for (auto e : s.notes) if (e.type == on && e.pitch == pitch) ++count;
        expect(count == 1, "random roll plays every pitch once");
    }
}

void pageControls() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, sweepButton});
    page.handle(1ms, {Event::padDown, 0, 65});
    page.handle(2ms, {Event::buttonDown, sweepButton}); // already in Sweep
    page.handle(3ms, {Event::touch, 0, 0});
    page.handle(4ms, {Event::buttonDown, chordButton});
    expect(s.fields[3] == "CHORD" && s.fields[6] == "Major" && s.fields[7].empty(),
           "switching modes clears the previous sweep selection from the display");
    page.handle(5ms, {Event::padDown, 2, 75});
    page.handle(6ms, {Event::buttonDown, chordButton}); // already in Chord
    s.check({{3ms,on,60,65},{4ms,off,60},{5ms,on,62,75},{5ms,on,66,75},{5ms,on,69,75}});
}

void voicingFeedbackAndLimit() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, holdButton});
    page.handle(0ms, {Event::turn, 4, 12});
    page.handle(0ms, {Event::buttonDown, patternButton});
    expect(s.fields[4] == "12ms" && s.fields[5] == "On" && s.fields[9] == "Down",
           "show roll, hold and pattern");
    page.handle(1ms, {Event::buttonDown, learnButton});
    for (std::uint8_t pad : {0, 4, 7, 11, 14, 17, 21, 31, 2})
        page.handle(1ms, {Event::padDown, pad, 65});
    expect(s.fields[8] == "8/8", "capture stops at eight notes");
    page.handle(2ms, {Event::buttonUp, learnButton});
    page.handle(3ms, {Event::padDown, 2, 75});
    expect(s.fields[6] == "D Custom" && s.fields[7] == "D F# A C# E G B A", "transposed voicing");
    page.handle(87ms);
    s.check({{3ms,on,93,75},{15ms,on,83,75},{27ms,on,79,75},{39ms,on,76,75},
             {51ms,on,73,75},{63ms,on,69,75},{75ms,on,66,75},{87ms,on,62,75}});
    for (int i = 0; i < 14; ++i)
        expect(s.fields[i].size() <= (i == 6 || i == 7 ? 25u : 7u), "label fits LCD");
}

void panicCancelsHoldAndLearn() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, holdButton});
    page.handle(0ms, {Event::turn, 4, 50});
    page.handle(0ms, {Event::padDown, 0, 80});
    page.handle(5ms, {Event::padUp, 0});
    page.stop();
    page.handle(1s);
    s.check({{0ms,on,60,80},{5ms,sustainOff},{5ms,off,60},{5ms,allNotesOff}});
    expect(!s.lights[0] && s.fields[5] == "Off", "panic clears Hold");
    page.handle(2s, {Event::buttonDown, learnButton});
    page.handle(2s, {Event::padDown, 7, 90});
    page.stop();
    page.handle(3s, {Event::buttonUp, learnButton});
    page.handle(3s, {Event::padDown, 2, 80});
    page.handle(3050ms);
    page.handle(3060ms, {Event::padUp, 2});
    s.check({{2s,sustainOff},{2s,allNotesOff},{3s,on,62,80},{3050ms,on,66,80},
             {3060ms,off,62},{3060ms,off,66}});
}

void simultaneousLatchAndRoot() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::turn, 4, 10});
    page.handle(0ms, {Event::padDown, 0, 90});
    const Event latch[]{{Event::padDown, 2, 80}, {Event::buttonDown, holdButton},
                        {Event::buttonDown, patternButton}, {Event::padUp, 0}};
    page.handle(25ms, latch);
    page.handle(26ms, {Event::padUp, 2});
    const Event clear[]{{Event::padDown, 3, 80}, {Event::buttonDown, clearButton}};
    page.handle(45ms, clear);
    page.handle(1s);
    s.check({{0ms,on,60,90},{25ms,off,60},{25ms,on,69,80},{45ms,off,69}});
    expect(!s.lights[0] && !s.lights[2] && !s.lights[3], "Clear wins over new attacks");
}

void singleNoteRoll() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, learnButton});
    page.handle(1ms, {Event::padDown, 4, 100});
    page.handle(2ms, {Event::buttonUp, learnButton});
    page.handle(3ms, {Event::turn, 4, 250});
    page.handle(4ms, {Event::padDown, 7, 80});
    page.handle(1s, {Event::padUp, 7});
    s.check({{4ms,on,67,80},{1s,off,67}});
}

void clearWhileLearning() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, holdButton});
    page.handle(0ms, {Event::buttonDown, learnButton});
    page.handle(1ms, {Event::padDown, 7, 85});
    page.handle(2ms, {Event::buttonDown, clearButton});
    page.handle(3ms, {Event::padDown, 0, 75});
    page.handle(4ms, {Event::padDown, 5, 75});
    page.handle(5ms, {Event::buttonUp, learnButton});
    s.check({});
    page.handle(6ms, {Event::padDown, 0, 90});
    s.check({{6ms,on,60,90},{6ms,on,65,90}});
}

void presetDoesNotRelabelHeldChord() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, holdButton});
    page.handle(0ms, {Event::padDown, 0, 75});
    page.handle(1ms, {Event::padUp, 0});
    page.handle(2ms, {Event::padDown, 17, 60});
    expect(s.fields[6] == "C" && s.fields[7] == "C E G", "preset change leaves held title intact");
    page.handle(3ms, {Event::padDown, 2, 80});
    expect(s.fields[6] == "Dm" && s.fields[7] == "D F A", "next root uses new preset");
    s.check({{0ms,on,60,75},{0ms,on,64,75},{0ms,on,67,75},
             {3ms,off,60},{3ms,off,64},{3ms,off,67},{3ms,on,62,80},{3ms,on,65,80},{3ms,on,69,80}});
}

void sweepReleasesBeforeFeedback() {
    struct Timeline : Simulation {
        size_t notesAtTitle = 0;
        void text(int field, std::string_view label) override {
            if (field == 6) notesAtTitle = notes.size();
            Simulation::text(field, label);
        }
    } s;
    Chords page(s);
    page.handle(0ms, {Event::buttonDown, sweepButton});
    page.handle(0ms, {Event::padDown, 0, 80});
    page.handle(1ms, {Event::touch, 0, 0});
    page.handle(2ms, {Event::padDown, 4, 75});
    expect(s.notesAtTitle == 2, "release the sounding sweep before the new title");
    s.check({{1ms,on,60,80},{2ms,off,60}});
}

void simultaneousReleases() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::turn, 4, 10});
    const Event down[]{{Event::padDown, 0, 90}, {Event::padDown, 2, 70}};
    const Event up[]{{Event::padUp, 2}, {Event::padUp, 0}};
    page.handle(0ms, down);
    page.handle(25ms, up);
    page.handle(100ms);
    s.check({{0ms,on,60,90},{0ms,on,62,70},{25ms,off,60},{25ms,off,62}});
}

void sweepAndExit() {
    Simulation s;
    Chords page(s);
    page.handle(0ms, {Event::turn, 4, 10});
    page.handle(0ms, {Event::padDown, 4, 40});
    page.handle(15ms, {Event::buttonDown, sweepButton}); // Cancel overdue roll notes on entry to Sweep.
    expect(s.fields[3] == "SWEEP" && !s.lights[4], "mode change clears roll");
    page.handle(16ms, {Event::padDown, 0, 80});
    page.handle(20ms, {Event::move, 0, 4000});
    s.check({{0ms,on,64,40},{15ms,off,64}});
    page.handle(21ms, {Event::touch, 0, 0});
    page.handle(81ms, {Event::move, 0, 16383});
    page.handle(141ms, {Event::move, 0, 0});
    page.handle(142ms, {Event::lift});
    s.check({{21ms,on,60,80},{42ms,on,64,80},{62ms,on,67,80},
             {102ms,off,64},{102ms,on,64,80},{122ms,off,60},{122ms,on,60,80},
             {142ms,off,60},{142ms,off,64},{142ms,off,67}});
    page.handle(143ms, {Event::touch, 0, 16383});
    page.handle(144ms, {Event::padDown, 2, 70});
    expect(!s.lights[0] && s.lights[2], "new selection replaces previous root");
    page.handle(145ms, {Event::move, 0, 0}); // selection broke contact
    page.handle(146ms, {Event::touch, 0, 8192});
    page.stop();
    page.handle(200ms, {Event::move, 0, 0});
    expect(!s.lights[2], "stale light on exit");
    s.check({{143ms,on,67,80},{144ms,off,67},{146ms,on,66,70},
             {146ms,sustainOff},{146ms,off,66},{146ms,allNotesOff}});
}
}

int main() {
    blockAndRoll();
    holdReplacesEvenAnOverdueRoll();
    learnAndTranspose();
    heldSweepAndClear();
    resumeWithinSameZone();
    rollPatterns();
    pageControls();
    voicingFeedbackAndLimit();
    panicCancelsHoldAndLearn();
    simultaneousLatchAndRoot();
    singleNoteRoll();
    clearWhileLearning();
    presetDoesNotRelabelHeldChord();
    sweepReleasesBeforeFeedback();
    simultaneousReleases();
    sweepAndExit();
}
