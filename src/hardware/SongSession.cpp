#include "SongSession.h"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace sq {
using namespace std::chrono_literals;

// LCD titles sit next to the screen keys, with values one row inward.
static constexpr int chordValue = 3, sweepValue = 4, bottomTitles = 11;

bool SongSession::activate(SongTime now, const Message& m) {
    if (m.size() != 3 || m[0] != 0xb2 || (m[1] != 24 && m[1] != 29)) return false;
    constexpr int bothKeys = 3;
    const int key = m[1] == 24 ? 1 : 2;
    if (m[2] == 127) {
        if (!heldKeys) firstPress = now;
        if (heldKeys & key) return false;
        heldKeys |= key;
        overlap = heldKeys == bothKeys && now >= firstPress && now - firstPress <= 150ms;
        if (overlap) overlapStart = now;
    } else if (m[2] == 0 && (heldKeys & key)) {
        if (heldKeys == bothKeys && now - overlapStart < 400ms) overlap = false;
        heldKeys &= ~key;
        if (!heldKeys) return overlap && now - firstPress <= 4s;
    }
    return false;
}

void SongSession::emit(NoteEvent note) noexcept {
    using enum NoteEvent::Type;
    try {
        switch (note.type) {
        case on:
            if (!failed) daw.send({0x90, Byte(note.pitch), Byte(note.velocity)});
            break;
        case off: daw.send({0x80, Byte(note.pitch), 0}); break;
        case sustainOff: daw.send({0xb0, 64, 0}); break;
        case allNotesOff: daw.send({0xb0, 123, 0}); break;
        }
    } catch (...) {
        failed = true; // Still attempt each remaining note-off.
    }
}

Performance SongSession::performance() const {
    return {fields[3], fields[4], fields[5], fields[6], fields[7], fields[8], fields[9], roots};
}

void SongSession::text(int field, std::string_view value) {
    fields.at(field) = value; // The menu reads the original values, not the LCD labels.
    if (preview) {
        if (field == chordValue) {
            field = sweepValue;
            value = value == "SWEEP" ? "On" : "Off";
        } else if (field == sweepValue) field = chordValue; // Roll spacing under CHORD.
        bool title = field < chordValue || field >= bottomTitles;
        display.setDisplayField(field, value, title ? Color{0,96,80} : Color{90,90,90});
    }
    dirty = true;
}

void SongSession::padLight(int pad, bool active) {
    if (pad < 16) {
        if (active) roots |= 1u << pad;
        else roots &= ~(1u << pad);
    }
    if (!preview) return;
    Color color = pad < 16 ? Color{0,18,16} : Color{4,4,14};
    if (pad == 16) color = {0,50,8}; // major
    if (pad == 17) color = {44,8,38}; // minor
    if (active) color = {127,85,24};
    display.setPadColor(pad, color);
    dirty = true;
}

void SongSession::refresh(SongTime now) {
    if (!dirty || now < nextDisplay) return;
    if (!preview) stageSummary();
    bool sent = display.flushOne(panel);
    if (sent) nextDisplay = now + 10ms;
    dirty = preview && sent;
}

void SongSession::stageSummary() {
    const auto& mode = fields[3];
    const auto& roll = fields[4];
    const auto& hold = fields[5];
    const auto& size = fields[8];
    const auto& pattern = fields[9];
    const auto& title = fields[6];
    std::string label = mode + " " + title;
    std::string suffix = hold == "On" ? " H" : "";
    if (title == "Learning") label += " " + size;
    else if (!page->sweeping() && roll != "Block") {
        label += " " + roll + " ";
        // The longest summary leaves one character for Up, Down, Alternate or Random.
        if (label.size() + pattern.size() + suffix.size() <= 25) label += pattern;
        else label += pattern == "Up/Down" ? "A" : pattern.substr(0, 1);
    }
    label += suffix;
    display.setDisplayField(6, label, {0,96,80});
}

static bool nearCenter(int position) {
    return std::abs(position - 8192) <= 1024;
}

std::optional<instrument::Event> SongSession::Strip::contact(SongTime captured, Byte value) {
    if (value == 127) state = awaitingPosition;
    if (value != 0) return {};

    // Never delay a release. Remember only a fast approach to center.
    centerLift.reset();
    if (state == tracking && lastEdge != Edge::none && nearCenter(position) &&
        captured - edgeTime <= 200ms && captured - sampleTime <= 40ms)
        centerLift = captured;
    state = idle;
    return instrument::Event{instrument::Event::lift};
}

std::optional<instrument::Event> SongSession::Strip::bend(SongTime captured, std::int16_t next) {
    using instrument::Event;
    if (state == idle) return {};

    // The SQ can merge alternating taps into one contact. A single step
    // over three quarters of the strip is a new pluck, not a sweep.
    int step = std::abs(next - position);
    bool tap = state == awaitingPosition || step > 12288;
    // An isolated midpoint can appear between taps. Reject an implausible
    // edge-to-center speed only when distinct capture times establish it.
    if (!tap && captured > sampleTime && captured - sampleTime <= 15ms &&
        step > 6144 && nearCenter(next)) return {};

    Edge edge = next < 2048 ? Edge::left : next >= 14336 ? Edge::right : Edge::none;
    auto kind = tap ? Event::touch : Event::move;
    if (centerLift && captured - *centerLift <= 90ms && edge != Edge::none && edge != lastEdge)
        kind = Event::resume;
    centerLift.reset();
    if (tap) lastEdge = Edge::none;
    if (edge != Edge::none) {
        lastEdge = edge;
        edgeTime = captured;
    }
    state = tracking;
    position = next;
    sampleTime = captured;
    return Event{kind, 0, next};
}

std::optional<instrument::Event> SongSession::mapControl(const ControllerInput& input) {
    const auto& [captured, m] = input;
    using instrument::Event;
    if (m.size() != 3 || m[1] > 127 || m[2] > 127) return {};
    if (m[0] == 0xb0 && m[1] == 64) return strip.contact(captured, m[2]);
    if (m[0] == 0xe0) return strip.bend(captured, std::int16_t(m[1] + 128 * m[2]));
    if ((m[0] == 0x90 || m[0] == 0x80) && m[1] >= 36 && m[1] <= 67) {
        bool down = m[0] == 0x90 && m[2];
        return Event{down ? Event::padDown : Event::padUp, Byte(m[1] - 36), m[2]};
    }
    if (m[0] == 0xb0 && m[1] == 18) {
        int steps = m[2] & 63;
        return Event{Event::turn, 4, std::int16_t(m[2] & 64 ? -steps : steps)};
    }
    if (m[0] == 0xb0 && m[1] >= 36 && m[1] <= 41 && (m[2] == 0 || m[2] == 127)) {
        return Event{m[2] ? Event::buttonDown : Event::buttonUp, Byte(m[1] - 36)};
    }
    return {};
}

void SongSession::enter(SongTime now) {
    if (done || native) return;
    native.emplace(panel);
    entered = now;
    nextDisplay = now + 100ms;
    page.emplace(static_cast<instrument::Output&>(*this));
    if (preview) {
        for (int i = 0; i < 32; ++i) padLight(i, false);
    }
}

void SongSession::panic(SongTime now) {
    if (!page) return;
    discardThrough = now;
    strip = {};
    page->stop(); // Silence and unlatch without forgetting the learned voicing.
    if (failed) throw std::runtime_error("Panic failed; check for hanging notes");
}

void SongSession::update(SongTime now, std::span<const ControllerInput> input) {
    if (done) return;
    if (!page) {
        for (auto& event : input) {
            if (!activate(event.captured, event.bytes)) continue;
            enter(now);
            break;
        }
        return;
    }
    using instrument::Event;
    std::vector<Event> scan;
    bool pressed[32]{};
    size_t releases = 0;
    for (auto& item : input) {
        auto& m = item.bytes;
        if (m.size() == 3 && m[0] == 0xb0 && m[1] >= 32 && m[1] <= 35 && m[2] == 127) {
            stop();
            return;
        }
        // Panic drops queued strikes, never a physical page exit.
        if (discardThrough && item.captured <= *discardThrough) continue;
        auto event = mapControl(item);
        if (!event) continue;
        // Even a jump must not start an old contact on a new root.
        if (event->kind == Event::padDown && event->index < 16) strip = {};
        // Collect releases of pre-existing gestures before any subscan can
        // tick a late roll. Keep down/up pairs from this poll in order.
        // Sweep has no pending roll. Keep root releases after earlier strip motion.
        if (!page->sweeping() && event->kind == Event::padUp && !pressed[event->index]) {
            scan.insert(scan.begin() + releases, *event);
            ++releases;
        } else {
            if (event->kind == Event::padDown) pressed[event->index] = true;
            scan.push_back(*event);
        }
    }
    // A delayed poll may contain several edges for the same control. Split
    // those into ordered scans so a fast down/up never becomes up/down.
    size_t start = 0;
    bool pads[32]{}, keys[6]{}, afterStrip = false;
    for (size_t i = 0; i < scan.size(); ++i) {
        auto e = scan[i];
        bool button = e.kind == Event::buttonDown || e.kind == Event::buttonUp;
        bool pad = e.kind == Event::padDown || e.kind == Event::padUp;
        bool seen = (button && keys[e.index]) || (pad && pads[e.index]);
        // Only split for strip traffic in Sweep. An irrelevant bend in Chord
        // must not tick an overdue roll before a queued mode change cancels it.
        bool sweep = page->sweeping() || keys[instrument::sweepButton];
        bool stripEdge = sweep && (e.kind == Event::touch || e.kind == Event::resume ||
                                   e.kind == Event::move || e.kind == Event::lift);
        bool leaveSweep = sweep && e.kind == Event::buttonDown && e.index == instrument::chordButton;
        bool boundary = leaveSweep || (button && e.index == instrument::learnButton);
        if (seen || (i != start && (boundary || stripEdge || afterStrip))) {
            page->handle(now - entered, std::span(scan).subspan(start, i - start));
            start = i;
            std::fill_n(pads, 32, false);
            std::fill_n(keys, 6, false);
        }
        if (button) keys[e.index] = true;
        if (pad) pads[e.index] = true;
        afterStrip = stripEdge;
    }
    page->handle(now - entered, std::span(scan).subspan(start));
    if (failed) throw std::runtime_error("Performance output failed");
    refresh(now);
}

void SongSession::stop() {
    if (done) return;
    done = true;
    page.reset();
    if (native) native->exitNativeMode();
    native.reset();
    if (failed) throw std::runtime_error("Performance cleanup failed; check for hanging notes");
}
}
