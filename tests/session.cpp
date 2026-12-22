#include "hardware/SongSession.h"
#include <stdexcept>

using namespace sq;
using namespace std::chrono_literals;

namespace {
void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Capture : MidiTransport {
    std::vector<Message> messages;
    bool failNext = false;
    void send(const Message& m) override {
        messages.push_back(m);
        if (failNext) {
            failNext = false;
            throw std::runtime_error("simulated output loss");
        }
    }
};

const Message one{0xb2,0x18,127}, six{0xb2,0x1d,127};
const Message oneUp{0xb2,0x18,0}, sixUp{0xb2,0x1d,0};

struct Rig {
    Capture panel, daw;
    SongSession session;
    explicit Rig(bool preview = false) : session(panel, daw, preview) {}
    void send(SongTime now, std::initializer_list<Message> input) {
        std::vector<ControllerInput> batch;
        for (auto& m : input) batch.push_back({now, m});
        session.update(now, batch);
    }
    void flushPanel(SongTime start, int ticks) {
        for (int i = 1; i <= ticks; ++i) send(start + i * 10ms, {});
    }
    std::string label(int field) const {
        for (auto it = panel.messages.rbegin(); it != panel.messages.rend(); ++it) {
            if (it->front() == 0xf0 && (*it)[6] == field)
                return std::string(it->begin() + 11, it->end() - 1);
        }
        return {};
    }
    void startSweep() {
        enter();
        send(2s, {{0xb0,37,127},{0x90,36,85}});
    }
    void startLearnedSweep() {
        enter();
        // Learn C–E–G–B, then select C silently.
        send(2s, {{0xb0,39,127},{0x90,36,80},{0x90,40,80},{0x90,43,80},{0x90,47,80},{0xb0,39,0}});
        send(2100ms, {{0xb0,37,127},{0x90,36,85}});
    }
    void enter() {
        send(0ms, {one});
        send(20ms, {six});
        send(1900ms, {sixUp});
        expect(panel.messages.empty(), "wait until both keys are up");
        send(1920ms, {oneUp});
        expect(panel.messages == std::vector<Message>{nativeOn}, "verified overlap enters once");
    }
};

void explicitEntryOnly() {
    Rig r;
    r.send(0ms, {one, {0x99,43,70}});
    r.send(1s, {six}); // stale first key
    r.send(2s, {sixUp, oneUp});
    r.send(3s, {one, six});
    r.send(3050ms, {oneUp, sixUp}); // accidental tap
    r.send(4s, {one, six});
    r.send(5s, {oneUp});
    r.send(15s, {sixUp}); // stale release
    expect(r.panel.messages.empty() && r.daw.messages.empty(), "no claim or raw passthrough");
    r.send(16s, {six, one});
    r.send(17s, {oneUp, sixUp});
    expect(r.panel.messages == std::vector<Message>{nativeOn}, "either key can lead");
    r.session.stop();
    expect(r.panel.messages == std::vector<Message>{nativeOn,nativeOff}, "restore local control");
}

void onlyGeneratedNotes() {
    Rig r;
    r.enter();
    r.send(2100ms, {{0xd0,70}, {0x99,43,60}, {0x90,35,90}, {0x90,68,90}, {0xf8}});
    r.send(2101ms, {{0x90,36,90}}); // first bottom pad: C
    r.send(2102ms, {{0x90,53,80}}); // second top pad: minor
    r.send(2103ms, {{0x90,40,70}}); // E minor shares two tones
    r.send(2104ms, {{0x80,36,0}});
    r.send(2105ms, {{0x90,40,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,90},{0x90,64,90},{0x90,67,90},
        {0x90,71,70},{0x80,60,0},{0x80,64,0},{0x80,67,0},{0x80,71,0}}, "generated notes only");
}

void nativeStripContact() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,37,127},{0xb0,37,0},{0x90,36,90}});
    expect(r.daw.messages.empty(), "Sweep root selection is silent");

    // Native right-edge capture, relative to first contact. No intervening bends.
    r.send(3s, {{0xb0,64,127},{0xe0,127,127}});
    r.send(4s, {});
    expect(r.daw.messages == std::vector<Message>{{0x90,67,90}}, "silence is not lift");
    r.send(3s + 1047954us, {{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,67,90},{0x80,67,0}},
           "contact release stops G without forwarding CC64 or bend");
}

void sweepPassAndReversal() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,37,127},{0xb0,38,127},{0x90,36,90},{0x80,36,0}});
    // Synthetic center jitter and post-lift bends: only in-contact motion plays.
    r.send(2100ms, {{0xb0,64,127},{0xe0,0,2}});
    r.send(2200ms, {{0xe0,64,63},{0xe0,0,64},{0xe0,64,64}});
    r.send(2300ms, {{0xe0,127,127},{0xb0,64,0},{0xe0,0,121},{0xe0,0,64}});
    const std::vector<Message> pass{{0x90,60,90},{0x90,64,90},{0x90,67,90},
                                    {0x80,60,0},{0x80,64,0},{0x80,67,0}};
    expect(r.daw.messages == pass, "Hold keeps selection, not notes or return movement");
    r.daw.messages.clear();
    // Cross the middle in each direction; an edge-to-edge jump is a new tap.
    r.send(2400ms, {{0xb0,64,127},{0xe0,0,2},{0xe0,0,64},{0xe0,127,127},
                    {0xe0,0,64},{0xe0,0,2},{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,90},{0x90,64,90},{0x90,67,90},
        {0x80,64,0},{0x90,64,90},{0x80,60,0},{0x90,60,90},{0x80,60,0},{0x80,64,0},{0x80,67,0}},
        "a reversal in one poll retriggers E and C, then releases all three");
}

void delayedModeSwitch() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,37,127}});
    const ControllerInput switchBack[]{{2100ms,{0x90,36,85}},{2120ms,{0xb0,36,127}}};
    r.session.update(2130ms, switchBack);
    expect(r.daw.messages.empty(), "a later CHORD press cannot turn a Sweep selection into a chord");
}

void sweepKeyCancelsOverdueRoll() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,18,10},{0x90,36,80}});
    r.send(2050ms, {{0xb0,64,127},{0xe0,0,2},{0xb0,37,127}});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,80},{0x80,60,0}},
           "strip traffic in Chord must not drain a roll before switching to Sweep");
}

void delayedRootRelease() {
    Rig r;
    r.startSweep();
    const ControllerInput pass[]{{2100ms,{0xb0,64,127}},{2100ms,{0xe0,0,2}},
        {2120ms,{0xe0,0,64}},{2140ms,{0xe0,127,127}},{2160ms,{0x80,36,0}},{2170ms,{0xe0,0,2}}};
    r.session.update(2180ms, pass);
    expect(r.daw.messages == std::vector<Message>{{0x90,60,85},{0x90,64,85},{0x90,67,85},
        {0x80,60,0},{0x80,64,0},{0x80,67,0}}, "pad release ends, not erases, a queued Sweep");
}

void alternatingTapsWithoutLift() {
    Rig r;
    r.startSweep();
    // Native alternating taps: the right-to-left jump had no CC64 up/down.
    r.send(3s, {{0xb0,64,127},{0xe0,127,127}});
    r.send(3s + 95844us, {{0xe0,0,1}});
    r.send(3s + 193759us, {{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,67,85},{0x80,67,0},{0x90,60,85},{0x80,60,0}},
           "edge taps release G before C without plucking E");
}

void alternatingTapsWithMidpoint() {
    Rig r;
    r.startSweep();
    // Tail of a tap burst, relative to the last right edge. The SQ reported
    // one midpoint sample while changing ends, not a slide through E.
    r.send(3s, {{0xb0,64,127},{0xe0,127,127}});
    r.send(3s + 74011us, {{0xe0,64,4}});
    r.send(3s + 84381us, {{0xe0,0,4}});
    r.send(3s + 136491us, {{0xe0,64,0}});
    r.send(3s + 146945us, {{0xe0,0,61}});
    r.send(3s + 157316us, {{0xe0,127,127}});
    r.send(3s + 232296us, {{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,67,85},{0x80,67,0},{0x90,60,85},
        {0x80,60,0},{0x90,67,85},{0x80,67,0}}, "a transient midpoint between taps is not E");
}

void firstTapTransitionWithMidpoint() {
    Rig r;
    r.startSweep();
    // The same 21 ms transition can be the first one in a contact.
    r.send(3s, {{0xb0,64,127},{0xe0,64,0}});
    r.send(3s + 10454us, {{0xe0,0,61}});
    r.send(3s + 20825us, {{0xe0,127,127}});
    r.send(3100ms, {{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,85},{0x80,60,0},{0x90,67,85},{0x80,67,0}},
           "the first end switch of a burst also rejects an isolated midpoint");
}

void moveToCenterAfterTaps() {
    Rig r;
    r.startSweep();
    // A coalesced move to center after a second tap is not a transient.
    const ControllerInput gestures[]{{3s,{0xb0,64,127}},{3s,{0xe0,127,127}},
        {3070ms,{0xe0,0,2}},{3170ms,{0xe0,0,64}}};
    r.session.update(3200ms, gestures);
    expect(r.daw.messages == std::vector<Message>{{0x90,67,85},{0x80,67,0},{0x90,60,85},{0x90,64,85}},
           "real movement after alternating taps can still reach E");
}

void fastSweepAcrossContactGap() {
    Rig r;
    r.startLearnedSweep();
    // Fast continuous swipe, selected native samples: CC64 goes up near
    // center and comes back at the opposite edge 72.874 ms later.
    r.send(3s + 107612us, {{0xb0,64,127},{0xe0,64,1}});
    r.send(3s + 181565us, {{0xe0,64,12}});
    r.send(3s + 212782us, {{0xe0,0,27}});
    r.send(3s + 244008us, {{0xe0,64,44}});
    r.send(3s + 264857us, {{0xe0,0,55}});
    r.send(3s + 286763us, {{0xe0,0,57}});
    r.send(3s + 308658us, {{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,85},{0x90,64,85},{0x80,60,0},{0x80,64,0}},
           "even a possible dropout releases immediately");
    r.daw.messages.clear();
    r.send(3s + 381532us, {{0xb0,64,127},{0xe0,0,116}});
    expect(r.daw.messages == std::vector<Message>{{0x90,67,85},{0x90,71,85}},
           "resume at the next string, not just the last one");
}

void descendingSweepAcrossContactGap() {
    Rig r;
    r.startLearnedSweep();
    // Captured reverse pass. Delayed polls must use the capture times.
    const ControllerInput pass[]{{2168003us,{0xb0,64,127}},{2168003us,{0xe0,127,127}},
        {2210726us,{0xe0,0,112}},{2231557us,{0xe0,64,87}},{2263818us,{0xe0,0,70}},
        {2284692us,{0xb0,64,0}}};
    r.session.update(2300ms, pass);
    expect(r.daw.messages == std::vector<Message>{{0x90,71,85},{0x90,67,85},{0x80,67,0},{0x80,71,0}},
           "descending swipe releases B and G immediately");
    r.daw.messages.clear();
    const ControllerInput resume[]{{2339949us,{0xb0,64,127}},{2339949us,{0xe0,64,1}}};
    r.session.update(2500ms, resume);
    expect(r.daw.messages == std::vector<Message>{{0x90,64,85},{0x90,60,85}},
           "descending swipe resumes with E then C, without a second G");
}

void pauseAtCenterEndsSwipe() {
    Rig r;
    r.startLearnedSweep();
    r.send(3s, {{0xb0,64,127},{0xe0,0,1}});
    r.send(3030ms, {{0xe0,0,32}});
    r.send(3060ms, {{0xe0,0,57}});
    r.send(3160ms, {{0xb0,64,0}});
    r.daw.messages.clear();
    r.send(3200ms, {{0xb0,64,127},{0xe0,127,127}});
    expect(r.daw.messages == std::vector<Message>{{0x90,71,85}},
           "after a stationary lift, an opposite-edge re-touch plays only B");
}

void rapidRetouchDuringReturn() {
    Rig r;
    r.startSweep();
    // Stress case: delayed poll contains two taps and a stray return step between them.
    const ControllerInput taps[]{{2100ms,{0xb0,64,127}},{2100ms,{0xe0,127,127}},
        {2120ms,{0xb0,64,0}},{2130ms,{0xe0,0,121}},
        {2140ms,{0xb0,64,127}},{2140ms,{0xe0,0,2}},{2160ms,{0xb0,64,0}}};
    r.session.update(2170ms, taps);
    expect(r.daw.messages == std::vector<Message>{{0x90,67,85},{0x80,67,0},{0x90,60,85},{0x80,60,0}},
           "new touch starts at its own position without strumming across the gap");
}

void selectionCancelsStripContact() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,37,127},{0x90,36,90}});
    r.send(2100ms, {{0xb0,64,127}}); // Change roots before the first strip position arrives.
    r.send(2101ms, {{0x90,38,85},{0xe0,127,127},{0xb0,64,0}});
    expect(r.daw.messages.empty(), "a pending touch cannot start on a different root");
    r.send(2200ms, {{0xb0,64,127},{0xb0,37,127},{0xe0,0,2}});
    expect(r.daw.messages == std::vector<Message>{{0x90,62,85}},
           "pressing Sweep again does not cancel a pending contact");
    r.send(2300ms, {{0x90,36,90},{0xe0,127,127},{0xb0,64,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,62,85},{0x80,62,0}},
           "changing the root ends the sweep until a new touch");
}

void sweepCleanupWithoutLift() {
    enum class Exit { panic, pageChange, inputLoss };
    for (auto reason : {Exit::panic, Exit::pageChange, Exit::inputLoss}) {
        Capture panel, daw;
        {
            SongSession session(panel, daw);
            const ControllerInput entry[]{{0ms,one},{20ms,six},{1s,sixUp},{1010ms,oneUp}};
            session.update(1020ms, entry);
            const ControllerInput start[]{{2s,{0xb0,37,127}},{2s,{0x90,36,85}},
                                          {2s,{0xb0,64,127}},{2s,{0xe0,127,127}}};
            session.update(2s, start);
            session.update(1min);
            expect(daw.messages == std::vector<Message>{{0x90,67,85}}, "no timeout during a long hold");
            if (reason != Exit::inputLoss) {
                Byte key = reason == Exit::panic ? 32 : 33;
                const ControllerInput exit[]{{61s,{0xe0,0,2}},{61s,{0xb0,key,127}}};
                session.update(61s, exit);
                expect(session.finished(), "exit wins over queued movement");
            }
        }
        expect(daw.messages == std::vector<Message>{{0x90,67,85},{0xb0,64,0},{0x80,67,0},{0xb0,123,0}},
               "panic and teardown release the strip without waiting for CC64");
        expect(panel.messages.back() == nativeOff, "give back the panel after sweep cleanup");
    }
}

void pageExitDuringRoll() {
    for (Byte cc : {33,34,35}) {
        Rig r;
        r.enter();
        r.send(2100ms, {{0xb0,18,6},{0xb0,18,0x41},{0xb0,40,127}}); // +6 -1 ms, Down
        r.send(2101ms, {{0x90,51,110}}); // Roll on the highest root.
        r.send(2106ms, {});
        r.send(2130ms, {{0x90,36,90},{0xb0,cc,127}}); // exit beats overdue notes
        r.send(3s, {{0x90,36,90}});
        expect(r.session.finished() && r.panel.messages.back() == nativeOff, "page button exits");
        expect(r.daw.messages == std::vector<Message>{{0x90,82,110},{0x90,79,110},{0xb0,64,0},
            {0x80,79,0},{0x80,82,0},{0xb0,123,0}}, "release without stale attacks");
    }
}

void fastTapAndLearn() {
    Rig r;
    r.enter();
    r.send(2100ms, {{0x90,36,80},{0x80,36,0}}); // Both edges arrive in one poll.
    expect(r.daw.messages.size() == 6, "fast tap released");
    r.daw.messages.clear();
    r.send(2200ms, {{0xb0,39,127},{0x90,36,80},{0x90,67,80},{0xb0,39,0}});
    r.send(2250ms, {{0xb0,38,127},{0x90,38,100}});
    r.send(2270ms, {{0x80,38,0}});
    expect(r.daw.messages == std::vector<Message>{{0x90,62,100},{0x90,93,100}}, "learn and latch");
    r.session.stop();
    r.session.stop();
    expect(r.daw.messages == std::vector<Message>{{0x90,62,100},{0x90,93,100},{0xb0,64,0},
        {0x80,62,0},{0x80,93,0},{0xb0,123,0}}, "shutdown drains once");
}

void sweepModeFeedback() {
    for (bool preview : {false, true}) {
        Rig r(preview);
        r.enter();
        r.send(2100ms, {{0xb0,37,127}});
        r.flushPanel(2100ms, 160);
        expect(preview ? r.label(4) == "On" : r.label(6).find("SWEEP") != std::string::npos,
               "show active Sweep in preview and summary");
        r.send(4s, {{0xb0,18,12},{0xb0,36,127}});
        r.flushPanel(4s, 10);
        expect(preview ? r.label(4) == "Off" : r.label(6).find("CHORD") != std::string::npos,
               "show return to Chord even with roll spacing");
        expect(preview ? r.label(3) == "12ms" : r.label(6).find("12ms") != std::string::npos,
               "keep roll feedback alongside mode");
    }
}

void longestRollSummary() {
    Rig r;
    r.enter();
    r.send(2s, {{0xb0,39,127},{0x90,36,80},{0x90,40,80},{0xb0,39,0}});
    r.send(2100ms, {{0xb0,18,63},{0xb0,18,63},{0xb0,18,63},{0xb0,18,63},
                    {0xb0,40,127},{0xb0,40,127},{0xb0,38,127},{0x90,37,90}});
    auto label = r.label(6);
    expect(label.starts_with("CHORD C# Custom 250ms") && label.ends_with(" H") && label.size() <= 25,
           "mode, learned chord, longest roll and Hold fit the summary");
}

void feedbackIsPacedAndSeparate() {
    Rig r;
    r.enter();
    r.send(2019ms, {});
    expect(r.panel.messages.size() == 1, "let the panel settle");
    r.send(2020ms, {});
    r.send(2021ms, {{0xb0,38,127},{0x90,36,80}});
    expect(r.panel.messages.size() == 2, "defer fast updates");
    r.send(2030ms, {});
    expect(r.panel.messages.size() == 3, "flush the new chord");
    auto& field = r.panel.messages.back();
    expect(field[0] == 0xf0 && field[6] == 6 && field.back() == 0xf7, "only verified field 06");
    expect(r.daw.messages.size() == 3 && r.daw.messages[0][0] == 0x90, "no panel traffic in DAW");
}

void latePadReleaseWinsOverFastTap() {
    Rig r;
    r.enter();
    r.send(2100ms, {{0xb0,18,6}, {0x90,36,90}});
    r.send(2150ms, {{0x90,38,75}, {0x80,38,0}, {0x80,36,0}});
    r.send(1min, {});
    expect(r.daw.messages == std::vector<Message>{{0x90,60,90},{0x80,60,0},{0x90,62,75},{0x80,62,0}},
           "all queued releases beat overdue rolls");
}

void panelPreview() {
    Rig r(true);
    r.enter();
    r.send(2020ms, {});
    r.send(2029ms, {});
    expect(r.panel.messages.size() == 2, "preview waits 10 ms between panel messages");
    r.flushPanel(2020ms, 179);
    std::array<bool, 32> lit{};
    for (auto& m : r.panel.messages) {
        if (m.front() == 0x90 && m[2] == 127) lit.at(m[1] - 36) = true;
    }
    expect(r.label(0) == "CHORD" && r.label(1) == "SWEEP" && r.label(2) == "HOLD"
        && r.label(11) == "LEARN" && r.label(12) == "PATTERN" && r.label(13) == "CLEAR",
        "preview shows both rows of button titles");
    for (bool on : lit) expect(on, "both pad rows lit");
    expect(r.daw.messages.empty(), "preview never routes panel messages into the DAW");
    r.panel.messages.clear();
    r.send(4s, {{0x90,36,80}});
    r.flushPanel(4s, 10);
    bool highlight = false;
    for (auto& m : r.panel.messages)
        if (m[0] == 0x91 && m[1] == 36 && m[2] == 127) highlight = true;
    expect(highlight && r.daw.messages.size() == 3, "highlight the active root and play its notes");
}

void activationUsesCaptureTime() {
    Rig r;
    const ControllerInput start[]{{0ms,one},{160ms,six}};
    const ControllerInput end[]{{800ms,oneUp},{850ms,sixUp}};
    r.session.update(180ms, start);
    r.session.update(880ms, end);
    expect(!r.session.active(), "coalesced presses are not automatically simultaneous");
    const ControllerInput down[]{{1s,one},{1010ms,six}};
    const ControllerInput up[]{{1390ms,oneUp},{1400ms,sixUp}};
    r.session.update(1010ms, down);
    r.session.update(1450ms, up);
    expect(!r.session.active(), "poll delay cannot turn a short overlap into a claim");
}

void panicKeepsLearnedSweep() {
    Rig r(true);
    r.session.enter(0ms);
    r.send(1ms, {{0xb0,39,127},{0x90,36,80},{0x90,43,80},{0xb0,39,0}});
    r.send(2ms, {{0xb0,37,127},{0xb0,38,127},{0x90,51,85},{0xb0,64,127},{0xe0,0,0}});
    expect(r.session.performance().roots == 0x8000, "show last selectable root");
    r.session.panic(3ms);
    expect(r.daw.messages == std::vector<Message>{{0x90,75,85},{0xb0,64,0},{0x80,75,0},{0xb0,123,0}},
           "panic stops a latched Sweep without waiting for lift");
    auto state = r.session.performance();
    expect(state.mode == "SWEEP" && state.title == "Custom" && !state.roots && state.hold == "Off",
           "panic preserves mode and voicing but clears selected roots and Hold");
    r.send(4ms, {{0x90,36,85},{0xe0,127,127}});
    expect(r.daw.messages.size() == 4 && r.session.performance().notes == "C G",
           "the next pad still uses learned intervals and requires a new touch");
    r.session.panic(5ms);
    r.send(5ms, {{0xb0,32,127}});
    expect(r.session.finished() && r.panel.messages.back() == nativeOff,
           "panic must not discard a queued page exit");
}

void panicReportsCleanupFailure() {
    Rig r;
    r.enter();
    r.send(2100ms, {{0x90,36,80}});
    r.daw.failNext = true;
    bool failed = false;
    try { r.send(2200ms, {{0xb0,32,127}}); }
    catch (const std::runtime_error&) { failed = true; }
    expect(failed && r.session.finished(), "failed panic must not report success");
    expect(r.daw.messages.size() == 8 && r.daw.messages.back() == Message{0xb0,123,0},
           "attempt every remaining note-off");
    expect(r.panel.messages.back() == nativeOff, "release despite failed cleanup");
}

void inputLossDuringRoll() {
    Capture panel, daw;
    try {
        SongSession session(panel, daw);
        const ControllerInput gesture[]{{0ms,one},{20ms,six},{1s,sixUp},{1010ms,oneUp}};
        session.update(1020ms, gesture);
        const ControllerInput roll[]{{1200ms,{0xb0,18,16}},{1201ms,{0x90,36,90}}};
        session.update(1202ms, roll);
        throw std::runtime_error("simulated input overflow");
    } catch (const std::runtime_error&) {}
    expect(daw.messages == std::vector<Message>{{0x90,60,90},{0xb0,64,0},{0x80,60,0},{0xb0,123,0}},
           "unwinding releases the roll without ticking it");
    expect(panel.messages.back() == nativeOff, "attempt native release on input loss");
    SongSession fresh(panel, daw);
    fresh.update(1s);
    expect(!fresh.active() && daw.messages.size() == 4, "no stale notes on a new visit");
}
}

int main() {
    explicitEntryOnly();
    inputLossDuringRoll();
    panicKeepsLearnedSweep();
    panicReportsCleanupFailure();
    activationUsesCaptureTime();
    latePadReleaseWinsOverFastTap();
    feedbackIsPacedAndSeparate();
    panelPreview();
    fastTapAndLearn();
    pageExitDuringRoll();
    onlyGeneratedNotes();
    nativeStripContact();
    sweepCleanupWithoutLift();
    selectionCancelsStripContact();
    descendingSweepAcrossContactGap();
    alternatingTapsWithoutLift();
    alternatingTapsWithMidpoint();
    firstTapTransitionWithMidpoint();
    moveToCenterAfterTaps();
    fastSweepAcrossContactGap();
    pauseAtCenterEndsSwipe();
    rapidRetouchDuringReturn();
    delayedModeSwitch();
    delayedRootRelease();
    sweepKeyCancelsOverdueRoll();
    sweepPassAndReversal();
    sweepModeFeedback();
    longestRollSummary();
}
