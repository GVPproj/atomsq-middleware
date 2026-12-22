#include "ChordEngine.h"
#include <algorithm>
#include <stdexcept>

namespace sq {
using enum NoteEvent::Type;

bool Chord::addNote(int pitch) {
    if (pitch < 0 || pitch > 127 || count < 0 || count >= capacity) return false;
    if (!count) root = pitch;
    int offset = pitch - root;
    auto end = intervals.begin() + count;
    auto pos = std::lower_bound(intervals.begin(), end, offset);
    if (pos != end && *pos == offset) return false;
    std::move_backward(pos, end, end + 1);
    *pos = offset;
    ++count;
    return true;
}

void ChordEngine::emit(NoteEvent event) noexcept {
    // An interpolated crossing can't precede a note already sent by a roll.
    event.time = std::max(lastEvent, event.time);
    lastEvent = event.time;
    out.emit(event);
}

void ChordEngine::attack(Voice& voice, int index, SongTime time) {
    int pitch = voice.notes[index];
    if (voice.sounding[index]) {
        if (owners[pitch] > 1) return;
        emit({time, off, pitch});
    } else {
        voice.sounding[index] = true;
        if (++owners[pitch] > 1) return;
    }
    emit({time, on, pitch, voice.velocity});
}

void ChordEngine::attackNext(Voice& voice) {
    if (!voice.sounding[voice.next]) attack(voice, voice.next, voice.due());
    ++voice.next;
}

void ChordEngine::advanceTo(SongTime time, std::span<const int> pads) {
    if (time < now) throw std::invalid_argument("Song time went backwards");
    for (int pad : pads) {
        if (pad < 0 || pad >= int(voices.size())) throw std::out_of_range("Invalid root pad");
    }
    for (int pad : pads) voices[pad].next = voices[pad].count;

    for (;;) {
        Voice* next = nullptr;
        for (auto& v : voices) {
            if (v.next < v.count && v.due() <= time && (!next || v.due() < next->due()))
                next = &v;
        }
        if (!next) break;
        attackNext(*next);
    }
    now = time;
    for (int pad : pads) release(pad);
}

ChordEngine::Voice ChordEngine::makeVoice(Chord chord, int velocity) {
    if (chord.root < 0 || chord.root > 127 || velocity < 1 || velocity > 127
        || chord.count < 1 || chord.count > Chord::capacity)
        throw std::invalid_argument("Invalid chord or velocity");
    Voice voice;
    voice.count = chord.count;
    for (int i = 0; i < chord.count; ++i) {
        int offset = chord.intervals[i];
        if (offset < -chord.root || offset > 127 - chord.root)
            throw std::invalid_argument("Chord outside MIDI range");
        voice.notes[i] = chord.root + offset;
    }
    voice.velocity = velocity;
    return voice;
}

void ChordEngine::press(int pad, Chord chord, int velocity, SongTime spacing) {
    auto& slot = voices.at(pad);
    auto voice = makeVoice(chord, velocity);
    if (spacing < SongTime{} ||
        (voice.count > 1 && spacing > (SongTime::max() - now) / (voice.count - 1)))
        throw std::invalid_argument("Invalid rake spacing");
    voice.start = now;
    voice.spacing = spacing;
    // Transfer already-sounding common tones even if their new roll slots
    // are not due yet. Their ownership never drops and they don't retrigger.
    for (int i = 0; i < slot.count; ++i) {
        if (!slot.sounding[i]) continue;
        for (int j = 0; j < voice.count; ++j) {
            if (voice.notes[j] == slot.notes[i])
                std::swap(slot.sounding[i], voice.sounding[j]);
        }
    }
    while (voice.next < voice.count && voice.due() == now) attackNext(voice);
    release(pad);
    slot = voice;
}

void ChordEngine::select(int pad, Chord chord, int velocity) {
    auto& slot = voices.at(pad);
    auto voice = makeVoice(chord, velocity);
    if (selected) release(*selected);
    release(pad);
    selected = pad;
    voice.next = voice.count; // only the strip may attack this chord
    slot = voice;
}

void ChordEngine::touchDown(double value, bool resume) {
    if (!selected || !(value >= 0 && value <= 1)) return;
    lift();
    auto& voice = voices[*selected];
    int string = std::min(int(value * voice.count), voice.count - 1);
    if (resume && touch) {
        int previous = touch->string;
        int step = string > previous ? 1 : -1;
        while (previous != string) {
            previous += step;
            attack(voice, previous, now);
        }
    } else {
        attack(voice, string, now);
    }
    touch = Touch{string, value, now};
}

void ChordEngine::move(double value) {
    if (!touch || !(value >= 0 && value <= 1)) return;
    auto& [string, position, sampled, lifted] = *touch;
    if (lifted) return;
    auto& voice = voices[*selected];
    const int step = value > position ? 1 : -1;
    constexpr double zoneMargin = 0.05; // Reject jitter at the boundary.
    while (string + step >= 0 && string + step < voice.count) {
        double boundary = (string + (step > 0 ? 1 + zoneMargin : -zoneMargin)) / voice.count;
        if ((value - boundary) * step < 0) break;
        double fraction = (boundary - position) / (value - position);
        auto time = sampled + std::chrono::round<SongTime>((now - sampled) * fraction);
        string += step;
        attack(voice, string, time);
    }
    position = value;
    sampled = now;
}

void ChordEngine::lift() {
    if (!touch || touch->lifted) return;
    silence(voices[*selected]);
    touch->lifted = true;
}

void ChordEngine::silence(Voice& voice) {
    for (int i = 0; i < voice.count; ++i) {
        if (!voice.sounding[i]) continue;
        voice.sounding[i] = false;
        int pitch = voice.notes[i];
        if (--owners[pitch] == 0) emit({now, off, pitch});
    }
}

void ChordEngine::panic() noexcept {
    emit({now, sustainOff});
    for (int pitch = 0; pitch < 128; ++pitch) {
        if (owners[pitch]) emit({now, off, pitch});
    }
    emit({now, allNotesOff});
    owners = {};
    voices = {};
    selected.reset();
    touch.reset();
}

void ChordEngine::release(int pad) {
    auto& voice = voices.at(pad);
    if (selected == pad) {
        selected.reset();
        touch.reset();
    }
    silence(voice);
    voice = {};
}
}
