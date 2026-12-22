#include "platform/Player.h"
#include <deque>
#include <stdexcept>

using namespace sq;

namespace {
void expect(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Capture : MidiTransport {
    std::vector<Message> sent;
    void send(const Message& m) override { sent.push_back(m); }
};

struct Rig : Devices {
    Endpoint in{1,2,3,-100,true,false,"","ATM SQ","","ATM SQ",
                "PreSonus","ATM SQ","com.apple.AppleMIDIUSBDriver"};
    Endpoint out{4,2,3,200,false,false,"","ATM SQ","","ATM SQ",
                 "PreSonus","ATM SQ","com.apple.AppleMIDIUSBDriver"};
    std::vector<Endpoint> ports{in, out};
    Capture panel, daw;
    double now = 0, scanMs = 0;
    bool failPanel = false, deferNotice = false, failRelease = false;
    bool stopOnRead = false, stopping = false;
    std::deque<Event> queue;
    struct USB : ControllerPort {
        Rig& rig;
        Pair pair;
        USB(Rig& r, Pair p) : rig(r), pair(p) {}
        bool routesChanged() override {
            return !rig.deferNotice && (!connected() || rig.ports.size() != 2);
        }
        bool connected() const override {
            return rig.ports.size() >= 2 && rig.ports[0].ref == pair.source.ref &&
                   rig.ports[1].ref == pair.dest.ref;
        }
        void send(const Message& m) override {
            if (rig.failPanel && m != nativeOff) throw std::runtime_error("panel unavailable");
            rig.panel.send(m);
            if (rig.failRelease && m == nativeOff) throw std::runtime_error("release failed");
        }
        std::optional<Event> receive() override {
            if (rig.queue.empty()) return {};
            if (rig.stopOnRead) rig.stopping = true;
            auto next = rig.queue.front();
            rig.queue.pop_front();
            return next;
        }
    };
    bool shutdownRequested() override { return stopping; }
    double timeMs() override { return now; }
    std::vector<Endpoint> scan() override { now += scanMs; return ports; }
    std::unique_ptr<ControllerPort> open(const Pair& pair) override {
        queue.clear();
        return std::make_unique<USB>(*this, pair);
    }
    Player player{*this, daw};
    void tick(double ms, std::initializer_list<Message> messages = {}) {
        now += ms;
        for (auto& m : messages) queue.push_back({now,m});
        player.poll();
    }
    void enter() {
        expect(player.arm(), "arm a fresh visit");
        gesture();
        expect(player.active(), "activated after gesture");
    }
    void gesture() {
        tick(10, {{0xb2,24,127},{0xb2,29,127}});
        tick(600, {{0xb2,24,0},{0xb2,29,0}});
    }
};

void requireVerifiedPair() {
    Rig r;
    auto control = r.in;
    control.display = "ATM SQ Control";
    for (auto ports : std::vector<std::vector<Endpoint>>{{},{control,r.out},{r.in,r.out,r.in}}) {
        r.ports = ports;
        r.tick(1000);
        expect(!r.player.arm(), "never arm a missing, control or ambiguous device");
    }
    r.ports = {r.in,r.out};
    r.tick(1000);
    expect(r.player.arm(), "find verified pair without restarting");
    r.gesture();
    r.ports.push_back(r.in);
    r.tick(1000);
    expect(r.panel.sent == std::vector<Message>{nativeOn,nativeOff},
           "ambiguity ends only the owned visit");
    expect(!r.player.arm(), "cannot rearm ambiguous device");
}

void lossMidRoll() {
    Rig r;
    r.enter();
    r.tick(1, {{0xb0,18,20},{0x90,36,80}});
    r.ports.clear();
    r.tick(250);
    expect(r.daw.sent == std::vector<Message>{{0x90,60,80},{0xb0,64,0},{0x80,60,0},{0xb0,123,0}},
           "loss cancels overdue attacks and releases the sounding roll");
    expect(r.panel.sent == std::vector<Message>{nativeOn}, "no release to missing hardware");
    r.ports = {r.in,r.out};
    r.tick(1000, {{0x90,37,95}});
    r.gesture();
    expect(r.panel.sent.size() == 1 && r.daw.sent.size() == 4, "no replay on reconnect");
    expect(r.player.arm(), "re-arm reconnected pair");
    r.gesture();
    r.tick(1, {{0x90,36,85}});
    expect(r.daw.sent.size() == 7, "new visit has no stale roll");
}

void armWindow() {
    Rig r;
    r.tick(0);
    r.now = 5;
    r.queue = {{1,{0xb2,24,127}},{1,{0xb2,29,127}}};
    r.player.arm();
    r.tick(0);
    r.tick(600, {{0xb2,24,0},{0xb2,29,0}});
    expect(r.panel.sent.empty(), "only keys pressed after arming count");
    r.tick(30000);
    r.gesture();
    expect(r.panel.sent.empty(), "unused arm expires after 30 seconds");
    r.player.arm();
    r.tick(1, {{0xb2,24,127},{0xb2,29,127}});
    r.ports.clear();
    r.tick(100);
    r.ports = {r.in,r.out};
    r.tick(600);
    r.tick(1, {{0xb2,24,0},{0xb2,29,0}});
    r.gesture();
    expect(r.panel.sent.empty(), "reconnect forgets both the held keys and the arm");
}

void overflowWhileLatched() {
    Rig r;
    r.enter();
    r.tick(10, {{0xb0,38,127},{0x90,36,90},{0x80,36,0}});
    r.queue.assign(257, {r.now,{0x90,37,90}});
    bool reported = false;
    try { r.tick(1); } catch (const std::runtime_error&) { reported = true; }
    expect(reported && r.panel.sent.back() == nativeOff &&
           r.daw.sent == std::vector<Message>{{0x90,60,90},{0x90,64,90},{0x90,67,90},
           {0xb0,64,0},{0x80,60,0},{0x80,64,0},{0x80,67,0},{0xb0,123,0}},
           "overflow drops the batch and silences Hold");
    r.tick(1000);
    expect(r.player.arm(), "can start again after overflow");
    r.gesture();
    r.queue.push_back({r.now,{0x90,36,80}});
    try { r.tick(101); } catch (const std::runtime_error&) {}
    expect(r.panel.sent.back() == nativeOff && r.daw.sent.size() == 10,
           "stale note never plays, only panic follows");
}

void replugDuringSweep() {
    Rig r;
    r.enter();
    r.tick(1, {{0xb0,37,127},{0x90,36,80},{0xb0,64,127},{0xe0,0,0}});
    // A replacement can have the same display name but new endpoint references.
    r.ports[0].ref = 10;
    r.ports[1].ref = 11;
    r.tick(600, {{0xe0,0,60}});
    expect(r.daw.sent == std::vector<Message>{{0x90,60,80},{0xb0,64,0},{0x80,60,0},{0xb0,123,0}},
           "a replaced device cannot continue a held sweep");
    expect(r.panel.sent == std::vector<Message>{nativeOn}, "no release sent to replacement");
    expect(r.player.arm(), "new pair can be armed");
}

void diagnosticDeadline() {
    Rig r;
    Player timed(r, r.daw, {180, false});
    timed.poll();
    r.now = 45000;
    r.queue = {{45000,{0xb2,24,127}},{45000,{0xb2,29,127}}};
    timed.poll();
    r.now += 600;
    r.queue = {{r.now,{0xb2,24,0}},{r.now,{0xb2,29,0}}};
    timed.poll();
    expect(r.panel.sent == std::vector<Message>{nativeOn}, "timed test stays armed during setup");
    r.now = 180000;
    r.queue = {{r.now,{0x90,36,85}}};
    timed.poll();
    expect(timed.finished() && r.panel.sent.back() == nativeOff && r.daw.sent.size() == 2,
           "the timed deadline cancels input before attacks");
}

void ambiguousBeforeRelease() {
    Rig r;
    r.player.arm();
    r.tick(100, {{0xb2,24,127},{0xb2,29,127}});
    r.tick(420);
    r.ports.push_back(r.in);
    r.tick(1, {{0xb2,24,0},{0xb2,29,0}});
    expect(r.panel.sent.empty(), "an ambiguous pair must not be claimed between scans");
}

void lossBeforeNextCheck() {
    Rig r;
    r.enter();
    r.tick(1, {{0xb0,18,1},{0x90,36,90}});
    r.deferNotice = true;
    r.ports.clear();
    r.tick(25);
    expect(r.daw.sent == std::vector<Message>{{0x90,60,90},{0xb0,64,0},{0x80,60,0},{0xb0,123,0}},
           "device removal before next periodic check must beat a scheduled attack");
}

void panelFailureAndShutdown() {
    Rig r;
    r.enter();
    r.tick(5, {{0xb0,37,127},{0x90,36,90},{0xb0,64,127},{0xe0,0,0}});
    r.failPanel = true;
    try { r.tick(101); } catch (const std::runtime_error&) {}
    expect(r.panel.sent.back() == nativeOff && r.daw.sent.back() == Message{0xb0,123,0},
           "panel failure stops notes and releases native control");
    r.failPanel = false;
    r.tick(1000);
    r.player.arm();
    r.gesture();
    r.tick(1, {{0x90,36,80}});
    r.player.stop();
    expect(r.daw.sent.size() == 12 && r.panel.sent.back() == nativeOff, "shutdown drains notes");
    expect(r.player.finished() && !r.player.arm(), "quit cannot accept a final arm");
}

void ignoreOldBatch() {
    Rig r;
    r.tick(500);
    r.queue.assign(257, {1,{0x90,36,90}});
    expect(r.player.arm(), "arm with old input pending");
    r.gesture();
    expect(r.player.active() && r.daw.sent.empty(), "old passive batch cannot poison the next arm");
}

void expiresDuringScan() {
    Rig r;
    r.player.arm();
    r.tick(29000, {{0xb2,24,127},{0xb2,29,127}});
    r.scanMs = 10;
    r.tick(995, {{0xb2,24,0},{0xb2,29,0}});
    expect(r.panel.sent.empty(), "stalled device validation cannot extend an arm");
}

void shutdownDuringRead() {
    Rig r;
    r.enter();
    r.tick(1, {{0xb0,18,1},{0x90,36,90}});
    r.stopOnRead = true;
    r.tick(100, {{0x90,38,90}});
    expect(r.player.finished() && r.daw.sent == std::vector<Message>{{0x90,60,90},{0xb0,64,0},
        {0x80,60,0},{0xb0,123,0}}, "shutdown during input cancels overdue and new attacks");
}

void failedReleaseOnQuit() {
    Rig r;
    r.enter();
    r.tick(1, {{0x90,36,80}});
    r.failRelease = true;
    bool reported = false;
    try { r.player.stop(); } catch (const std::runtime_error&) { reported = true; }
    expect(reported && !r.player.active() && r.daw.sent.size() == 8,
           "release failure is reported after panic and ends ownership");
    r.player.stop();
    expect(r.panel.sent == std::vector<Message>{nativeOn,nativeOff}, "never retry a failed release");
}

void expiredArmRequest() {
    Rig r;
    r.tick(0);
    r.scanMs = 2100;
    expect(!r.player.arm(), "slow validation must not arm after the command times out");
    r.scanMs = 0;
    r.gesture();
    expect(!r.player.active(), "an expired command cannot activate later");
}

void directVisits() {
    Rig r;
    r.tick(1);
    auto id = r.player.connection();
    expect(id && !r.player.active() && r.panel.sent.empty(), "launch is passive");
    r.queue.push_back({1,{0x90,36,80}});
    expect(r.player.enable(id, 1) && r.player.active(), "direct entry without a gesture");
    expect(!r.player.enable(id, 1), "no duplicate entry");
    r.tick(5);
    expect(r.panel.sent == std::vector<Message>{nativeOn} && r.daw.sent.empty(),
           "drop local input and wait before panel feedback");
    r.tick(5, {{0xb0,18,20},{0xb0,38,127},{0xb0,40,127},{0x90,36,80}});
    expect(r.player.performance() == Performance{"CHORD","20ms","On","C","C E G","","Down",1},
           "menu reads original values even with full panel feedback");
    r.now += 60;
    r.queue.push_back({r.now,{0x90,37,85}});
    r.player.panic();
    r.tick(1);
    expect(r.daw.sent == std::vector<Message>{{0x90,67,80},{0xb0,64,0},{0x80,67,0},{0xb0,123,0}},
           "panic cancels overdue rolls and queued strikes before they sound");
    expect(r.player.active() && !r.player.performance().roots && r.player.performance().hold == "Off",
           "panic clears Hold but keeps the visit");
    r.tick(1, {{0x90,37,90}});
    r.player.endVisit();
    r.player.endVisit();
    expect(!r.player.active() && r.player.connection() == id && r.daw.sent.size() == 8 &&
           r.panel.sent == std::vector<Message>{nativeOn,nativeOff}, "disable drains and stays ready");
    expect(r.player.enable(id, r.now), "enable again");
    r.tick(1, {{0xb0,32,127}});
    r.gesture();
    expect(!r.player.active() && r.panel.sent.back() == nativeOff, "page exit stays passive");
}

void validateClick() {
    Rig r;
    r.tick(0);
    auto id = r.player.connection();
    r.scanMs = 1000;
    expect(!r.player.enable(id, r.now), "do not act on expired clicks");
    r.scanMs = 0;
    r.ports[0].ref++;
    expect(!r.player.enable(id, r.now), "click belongs to the original connection");
    id = r.player.connection();
    r.ports.push_back(r.in);
    expect(!r.player.enable(id, r.now) && !r.player.connection(), "revalidate even between scans");
    r.ports.pop_back();
    r.tick(1000);
    expect(!r.player.enable(id, r.now) && r.panel.sent.empty(), "reconnect requires a fresh click");
    r.failPanel = true;
    bool failed = false;
    try { r.player.enable(r.player.connection(), r.now); }
    catch (const std::runtime_error&) { failed = true; }
    r.gesture();
    expect(failed && !r.player.active() && r.panel.sent == std::vector<Message>{nativeOff},
           "failed entry releases and leaves no armed visit");
}

void repeatedVisits() {
    Rig r;
    r.tick(0);
    r.gesture();
    expect(r.panel.sent.empty(), "gesture alone cannot claim the SQ");
    for (Byte page : {32,33,34,35}) {
        expect(r.player.arm(), "arm connected SQ");
        r.gesture();
        expect(r.panel.sent == std::vector<Message>{nativeOn}, "one native claim");
        r.tick(360000, {{0x90,36,85}});
        r.tick(10, {{0xb0,page,127}});
        expect(r.daw.sent == std::vector<Message>{{0x90,60,85},{0x90,64,85},{0x90,67,85},
            {0xb0,64,0},{0x80,60,0},{0x80,64,0},{0x80,67,0},{0xb0,123,0}},
            "play past five minutes and panic before returning to stock");
        expect(r.panel.sent.back() == nativeOff, "release on every page exit");
        r.panel.sent.clear();
        r.daw.sent.clear();
        r.tick(1000);
        r.gesture();
        expect(r.panel.sent.empty() && r.daw.sent.empty(), "fresh arming required");
    }
}
}

int main() {
    directVisits();
    validateClick();
    expiredArmRequest();
    failedReleaseOnQuit();
    shutdownDuringRead();
    expiresDuringScan();
    ignoreOldBatch();
    panelFailureAndShutdown();
    lossBeforeNextCheck();
    ambiguousBeforeRelease();
    diagnosticDeadline();
    replugDuringSweep();
    overflowWhileLatched();
    armWindow();
    lossMidRoll();
    requireVerifiedPair();
    repeatedVisits();
}
