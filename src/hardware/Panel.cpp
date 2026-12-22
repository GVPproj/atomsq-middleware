#include "Panel.h"
#include <algorithm>
#include <stdexcept>

namespace sq {
static void validate(Color c) {
    if (c.red > 127 || c.green > 127 || c.blue > 127)
        throw std::invalid_argument("RGB must be 7-bit");
}

void Panel::setPadColor(int index, Color c, PadState state) {
    if (index < 0 || index >= 32) throw std::out_of_range("Pad index");
    if (state != PadState::off && state != PadState::steady &&
        state != PadState::blink && state != PadState::pulse)
        throw std::invalid_argument("Pad state");
    validate(c);
    const Byte note = 36 + index;
    slots[index * 4].pending = {0x91, note, c.red};
    slots[index * 4 + 1].pending = {0x92, note, c.green};
    slots[index * 4 + 2].pending = {0x93, note, c.blue};
    slots[index * 4 + 3].pending = {0x90, note, Byte(state)};
}

void Panel::setButtonLight(int cc, bool on) {
    // Only the reported host-switchable subset, never arbitrary CC.
    constexpr int ids[] = {0,1,2,3,4,5,6,7,105,107,109};
    auto it = std::find(std::begin(ids), std::end(ids), cc);
    if (it == std::end(ids)) throw std::out_of_range("Unsupported button LED");
    slots[buttonStart + (it - ids)].pending = {0xb0, Byte(cc), Byte(on ? 127 : 0)};
}

void Panel::setStripLed(int index, bool on) {
    if (index < 0 || index >= 25) throw std::out_of_range("Strip LED index");
    slots[stripStart + index].pending = {0xb0, Byte(55 + index), Byte(on ? 127 : 0)};
}

void Panel::setDisplayField(int id, std::string_view text, Color c, Alignment alignment) {
    if (id < 0 || id >= 14) throw std::out_of_range("LCD field");
    validate(c);
    if (alignment > Alignment::right || text.size() > (id == 6 || id == 7 ? 25u : 7u)
        || !std::all_of(text.begin(), text.end(), [](unsigned char v){ return v >= 32 && v <= 126; }))
        throw std::invalid_argument("Invalid alignment, non-printable ASCII or LCD overflow");
    Message m{0xf0,0,1,6,0x22,0x12,Byte(id),c.red,c.green,c.blue,Byte(alignment)};
    m.insert(m.end(), text.begin(), text.end());
    m.push_back(0xf7);
    slots[lcdStart + id].pending = std::move(m);
}

void Panel::clearDisplay() {
    for (int i = 0; i < 14; ++i) setDisplayField(i, "", {0,0,0});
}

bool Panel::flushOne(MidiTransport& out) {
    for (size_t i = 0; i < slots.size(); ++i) {
        auto& slot = slots[cursor];
        cursor = (cursor + 1) % slots.size();
        if (slot.pending == slot.sent) continue;
        out.send(slot.pending);
        slot.sent = slot.pending;
        return true;
    }
    return false;
}
}
