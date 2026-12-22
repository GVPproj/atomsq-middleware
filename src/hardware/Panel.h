#pragma once

#include "MidiTransport.h"
#include <array>
#include <string_view>

namespace sq {
struct Color { Byte red, green, blue; };
enum class Alignment : Byte { center, left, right };
enum class PadState : Byte { off = 0, blink = 1, pulse = 2, steady = 127 };

// Construct a fresh panel for each native session. Updates are descriptions,
// not immediate sends; the event loop decides when to spend a message.
class Panel {
public:
    void setPadColor(int index, Color color, PadState state = PadState::steady);
    void setButtonLight(int cc, bool on);
    void setStripLed(int index, bool on);
    void setDisplayField(int id, std::string_view text, Color color,
                         Alignment alignment = Alignment::center);
    void clearDisplay();
    bool flushOne(MidiTransport& out);

private:
    static constexpr int buttonStart = 32 * 4;
    static constexpr int stripStart = buttonStart + 11;
    static constexpr int lcdStart = stripStart + 25;
    struct Slot { Message pending, sent; };
    std::array<Slot, lcdStart + 14> slots;
    size_t cursor = 0;
};
}
