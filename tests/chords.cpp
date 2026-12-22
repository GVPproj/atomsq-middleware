#include "instrument/ChordEngine.h"
#include <chrono>
#include <stdexcept>
#include <vector>

using namespace sq;
using namespace std::chrono_literals;
using enum NoteEvent::Type;

namespace {
struct Output : NoteSink {
    std::vector<NoteEvent> events;
    void emit(NoteEvent event) noexcept override { events.push_back(event); }

    void expect(std::vector<NoteEvent> expected) {
        if (events != expected) throw std::runtime_error("Unexpected chord output");
        events.clear();
    }
};

void blockChord() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 92);
    out.expect({{0ms,on,60,92}, {0ms,on,64,92}, {0ms,on,67,92}});
    song.advanceTo(50ms);
    song.release(0);
    out.expect({{50ms,off,60}, {50ms,off,64}, {50ms,off,67}});
}

void minorSeventhSharesMajorTriad() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 90);
    song.press(9, {57, Quality::minor, Seventh::flat}, 80);
    song.release(0);
    out.expect({{0ms,on,60,90}, {0ms,on,64,90}, {0ms,on,67,90}, {0ms,on,57,80}});
    song.release(9);
    song.release(9);
    out.expect({{0ms,off,57}, {0ms,off,60}, {0ms,off,64}, {0ms,off,67}});
}

void replacementKeepsCommonTones() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 90);
    song.advanceTo(1ms);
    song.press(0, {60, Quality::minor, Seventh::major}, 70);
    out.expect({{0ms,on,60,90}, {0ms,on,64,90}, {0ms,on,67,90},
                {1ms,on,63,70}, {1ms,on,71,70}, {1ms,off,64}});
    song.release(0);
    out.expect({{1ms,off,60}, {1ms,off,63}, {1ms,off,67}, {1ms,off,71}});
}

void interleavedRollsCancelOnRelease() {
    Output out;
    ChordEngine song(out);
    song.advanceTo(10ms);
    song.press(7, {67}, 96, 10ms);
    song.press(0, {60}, 82, 14ms);
    song.advanceTo(19ms);
    out.expect({{10ms,on,67,96}, {10ms,on,60,82}});
    song.advanceTo(30ms);
    out.expect({{20ms,on,71,96}, {24ms,on,64,82}, {30ms,on,74,96}});
    song.release(0);
    song.advanceTo(100ms);
    song.release(7);
    out.expect({{30ms,off,60}, {30ms,off,64},
                {100ms,off,67}, {100ms,off,71}, {100ms,off,74}});
}

void sweepCrossesEveryStringInBothDirections() {
    Output out;
    ChordEngine song(out);
    song.select(0, {60, Quality::major, Seventh::flat}, 84);
    out.expect({});
    song.touchDown(0);
    song.advanceTo(80ms);
    song.move(1);
    out.expect({{0ms,on,60,84}, {21ms,on,64,84}, {41ms,on,67,84}, {61ms,on,70,84}});
    song.advanceTo(160ms);
    song.move(0);
    out.expect({{101ms,off,67}, {101ms,on,67,84}, {121ms,off,64}, {121ms,on,64,84},
                {141ms,off,60}, {141ms,on,60,84}});
    song.release(0);
    song.move(1);
    out.expect({{160ms,off,60}, {160ms,off,64}, {160ms,off,67}, {160ms,off,70}});
}

void liftEndsContactButKeepsSelection() {
    Output out;
    ChordEngine song(out);
    song.select(0, {60}, 64);
    song.touchDown(0.32);
    song.move(0.34);
    song.move(0.33);
    song.lift();
    song.move(0.5);
    song.touchDown(1);
    song.lift();
    out.expect({{0ms,on,60,64}, {0ms,off,60}, {0ms,on,67,64}, {0ms,off,67}});
}

void panicCancelsRollsAndForgetsTouch() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 80, 20ms);
    song.select(9, {57, Quality::minor}, 90);
    song.touchDown(0);
    song.move(0.5);
    song.advanceTo(10ms);
    song.panic();
    song.move(1);
    song.touchDown(0);
    song.advanceTo(1s);
    out.expect({{0ms,on,60,80}, {0ms,on,57,90}, {10ms,sustainOff},
                {10ms,off,57}, {10ms,off,60}, {10ms,allNotesOff}});
    song.press(0, {60}, 72, 20ms);
    out.expect({{1s,on,60,72}});
}

void pageLifetimeBoundsAllNotes() {
    Output out;
    {
        ChordEngine page(out);
        page.press(0, {60}, 90, 25ms);
        page.advanceTo(30ms);
    }
    ChordEngine nextPage(out);
    nextPage.advanceTo(1s);
    out.expect({{0ms,on,60,90}, {25ms,on,64,90}, {30ms,sustainOff},
                {30ms,off,60}, {30ms,off,64}, {30ms,allNotesOff}});
}

void crossingsNeverPredateAlreadyDeliveredNotes() {
    Output out;
    ChordEngine song(out);
    song.select(0, {60}, 70);
    song.touchDown(0);
    song.press(2, {62}, 90, 60ms);
    song.advanceTo(90ms);
    song.move(1);
    out.expect({{0ms,on,60,70}, {0ms,on,62,90}, {60ms,on,66,90},
                {60ms,on,64,70}, {61500us,on,67,70}});
}

void lateReleaseDiscardsUnplayedTones() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 88, 20ms);
    song.press(2, {62}, 90, 15ms);
    song.release(0, 40ms);
    song.advanceTo(1s);
    out.expect({{0ms,on,60,88}, {0ms,on,62,90}, {15ms,on,66,90},
                {30ms,on,69,90}, {40ms,off,60}});
}

void replacementRollKeepsCommonTonesUntilRelease() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 80);
    song.advanceTo(10ms);
    song.press(0, {60, Quality::minor}, 70, 20ms);
    song.advanceTo(60ms);
    out.expect({{0ms,on,60,80}, {0ms,on,64,80}, {0ms,on,67,80},
                {10ms,off,64}, {30ms,on,63,70}});
    song.release(0);
    out.expect({{60ms,off,60}, {60ms,off,63}, {60ms,off,67}});
}

void simultaneousReleasesWinOverOverdueAttacks() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 80, 20ms);
    song.press(2, {62}, 90, 20ms);
    const int released[] = {0, 2};
    song.advanceTo(40ms, released);
    song.advanceTo(1s);
    out.expect({{0ms,on,60,80}, {0ms,on,62,90}, {40ms,off,60}, {40ms,off,62}});
}

void sweepReversalAndLiftPreservePadOwnership() {
    Output out;
    ChordEngine song(out);
    song.press(0, {60}, 90);
    song.select(4, {64, Quality::minor}, 67);
    song.touchDown(0);
    song.move(1);
    song.move(0);
    song.lift();
    out.expect({{0ms,on,60,90}, {0ms,on,64,90}, {0ms,on,67,90},
                {0ms,on,71,67}, {0ms,off,71}});
    song.release(0);
    out.expect({{0ms,off,60}, {0ms,off,64}, {0ms,off,67}});
}
}

int main() {
    blockChord();
    minorSeventhSharesMajorTriad();
    replacementKeepsCommonTones();
    interleavedRollsCancelOnRelease();
    sweepCrossesEveryStringInBothDirections();
    liftEndsContactButKeepsSelection();
    panicCancelsRollsAndForgetsTouch();
    pageLifetimeBoundsAllNotes();
    crossingsNeverPredateAlreadyDeliveredNotes();
    lateReleaseDiscardsUnplayedTones();
    replacementRollKeepsCommonTonesUntilRelease();
    simultaneousReleasesWinOverOverdueAttacks();
    sweepReversalAndLiftPreservePadOwnership();
}
