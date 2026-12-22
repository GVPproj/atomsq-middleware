#pragma once

#include <array>
#include <chrono>
#include <optional>
#include <span>

namespace sq {
using SongTime = std::chrono::microseconds;

struct NoteEvent {
    enum class Type { on, off, sustainOff, allNotesOff };
    SongTime time;
    Type type;
    int pitch = 0;
    int velocity = 0;
    bool operator==(const NoteEvent&) const = default;
};

// Dedicated performance output. Consume synchronously without re-entering
// the engine. Times are musical timestamps, not future send requests.
struct NoteSink {
    virtual ~NoteSink() = default;
    virtual void emit(NoteEvent event) noexcept = 0;
};

enum class Quality { major, minor };
enum class Seventh { none, flat, major };

struct Chord {
    static constexpr int capacity = 8;
    int root = 0;
    std::array<int, capacity> intervals{};
    int count = 0;

    // An empty shape learns relative to its first note, including lower pitches.
    Chord() = default;
    bool addNote(int pitch);
    Chord(int root, Quality quality = Quality::major, Seventh seventh = Seventh::none)
        : root(root), intervals{0, quality == Quality::minor ? 3 : 4, 7,
                                seventh == Seventh::flat ? 10 : 11},
          count(seventh == Seventh::none ? 3 : 4) {}
};

// One instance per Song visit. Destroy before detaching the sink, including
// on disconnect or shutdown. No physical pad or strip encoding is assumed.
class ChordEngine {
public:
    explicit ChordEngine(NoteSink& sink) : out(sink) {}
    ~ChordEngine() { panic(); }
    ChordEngine(const ChordEngine&) = delete;
    ChordEngine& operator=(const ChordEngine&) = delete;

    // Elapsed time since page entry. Advance before gestures and on idle ticks.
    // Include simultaneous pad ups here to cancel even overdue attacks first.
    void advanceTo(SongTime time, std::span<const int> released = {});
    // Pad IDs 0..15 own notes. Zero spacing plays a block; select is silent.
    void press(int pad, Chord chord, int velocity, SongTime spacing = {});
    void select(int pad, Chord chord, int velocity);
    void release(int pad);
    // For a timestamped release, use this instead of advancing first:
    // cancel even overdue attacks on this pad before draining the others.
    void release(int pad, SongTime time) { advanceTo(time, std::span(&pad, 1)); }

    // Normalized 0..1. A lift silences this touch, not the selection.
    // After a brief interruption, resume plucks only the newly crossed zones.
    void touchDown(double position, bool resume = false);
    void move(double position);
    void lift();
    void panic() noexcept;

private:
    NoteSink& out;
    SongTime now{}, lastEvent{};
    void emit(NoteEvent event) noexcept;
    struct Voice {
        std::array<int, Chord::capacity> notes{};
        int count = 0;
        int velocity = 0;
        std::array<bool, Chord::capacity> sounding{};
        int next = 0;
        SongTime start{}, spacing{};
        SongTime due() const { return start + next * spacing; }
    };
    static Voice makeVoice(Chord chord, int velocity);
    void attack(Voice& voice, int index, SongTime time);
    void attackNext(Voice& voice);
    void silence(Voice& voice);
    struct Touch {
        int string;
        double position;
        SongTime sampled;
        bool lifted = false;
    };
    std::optional<int> selected;
    std::optional<Touch> touch;
    std::array<Voice, 16> voices{};
    std::array<int, 128> owners{};
};
}
