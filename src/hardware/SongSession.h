#pragma once
#include "Panel.h"
#include "instrument/Chords.h"
#include <string>

namespace sq {
struct ControllerInput {
    SongTime captured;
    Message bytes;
};

// The instrument's last displayed chord and the roots still held/selected.
struct Performance {
    std::string mode, roll, hold, title, notes, detail, pattern;
    uint16_t roots = 0;
    bool operator==(const Performance&) const = default;
};

// One explicitly requested visit. A fresh session is required after exit or loss.
class SongSession final : private instrument::Output {
public:
    SongSession(MidiTransport& panel, MidiTransport& daw, bool panelPreview = false)
        : panel(panel), daw(daw), preview(panelPreview) {}
    void enter(SongTime now);
    void update(SongTime now, std::span<const ControllerInput> input = {});
    void panic(SongTime now);
    Performance performance() const;
    void stop();
    bool active() const { return native.has_value(); }
    bool finished() const { return done; }

private:
    MidiTransport& panel;
    MidiTransport& daw;
    const bool preview;
    std::optional<NativeMode> native;
    bool done = false;
    int heldKeys = 0;
    bool overlap = false;
    SongTime firstPress{}, overlapStart{};
    bool failed = false;
    SongTime entered{}, nextDisplay{};
    Panel display;
    std::array<std::string, 14> fields;
    uint16_t roots = 0;
    std::optional<SongTime> discardThrough;
    bool dirty = false;
    struct Strip {
        enum State { idle, awaitingPosition, tracking } state = idle;
        enum class Edge { none, left, right };
        Edge lastEdge = Edge::none;
        int position = 0;
        SongTime edgeTime{}, sampleTime{};
        std::optional<SongTime> centerLift;
        std::optional<instrument::Event> contact(SongTime captured, Byte value);
        std::optional<instrument::Event> bend(SongTime captured, std::int16_t next);
    } strip;
    // Destroy the page first: its panic reaches the DAW before native release.
    std::optional<instrument::Chords> page;
    std::optional<instrument::Event> mapControl(const ControllerInput& input);
    bool activate(SongTime now, const Message& m);
    void emit(NoteEvent note) noexcept override;
    void text(int field, std::string_view value) override;
    void stageSummary();
    void refresh(SongTime now);
    void padLight(int pad, bool active) override;
};
}
