#include "hardware/Panel.h"
#include "Mockups.h"
#include <stdexcept>

using namespace sq;
namespace {
void expect(bool ok) { if (!ok) throw std::runtime_error("Panel test failed"); }
template<class F> void rejects(F f) {
    try { f(); } catch (const std::logic_error&) { return; }
    throw std::runtime_error("Invalid panel operation allowed");
}

struct Output : MidiTransport {
    std::vector<Message> history;
    bool fail = false;
    void send(const Message& m) override {
        if (fail) throw std::runtime_error("simulated failure");
        history.push_back(m);
    }
    void drain(Panel& p) {
        history.clear();
        while (p.flushOne(*this)) expect(history.size() <= 178);
    }
};
}

int main() {
    Panel panel;
    Output out;
    expect(!panel.flushOne(out));
    panel.setPadColor(0, {0,0,127});
    panel.setPadColor(0, {127,0,0});
    out.drain(panel);
    expect(out.history == std::vector<Message>{{0x91,36,127},{0x92,36,0},{0x93,36,0},{0x90,36,127}});
    panel.setPadColor(0, {127,0,0});
    expect(!panel.flushOne(out));
    panel.setPadColor(0, {127,50,0});
    out.drain(panel);
    expect(out.history == std::vector<Message>{{0x92,36,50}});
    panel.setButtonLight(7, true);
    panel.setStripLed(24, false);
    out.drain(panel);
    expect(out.history == std::vector<Message>{{0xb0,7,127},{0xb0,79,0}});

    panel.setDisplayField(6, "C", {0,96,0});
    out.fail = true;
    try { panel.flushOne(out); return 1; } catch (const std::runtime_error&) {}
    out.fail = false;
    out.drain(panel);
    expect(out.history == std::vector<Message>{{0xf0,0,1,6,0x22,0x12,6,0,96,0,0,67,0xf7}});
    mockup(panel, false);
    out.drain(panel);
    expect(out.history.size() == 14);
    mockup(panel, false);
    expect(!panel.flushOne(out));
    mockup(panel, true);
    out.drain(panel);
    expect(out.history.size() == 8);
    panel.clearDisplay();
    out.drain(panel);
    expect(out.history.size() == 14 && out.history.front().size() == 12);

    rejects([&]{ panel.setDisplayField(14, "C", {}); });
    rejects([&]{ panel.setDisplayField(0, "12345678", {}); });
    rejects([&]{ panel.setDisplayField(6, "\xf7", {}); });
    rejects([&]{ panel.setPadColor(32, {}); });
    rejects([&]{ panel.setPadColor(0, {128,0,0}); });
    rejects([&]{ panel.setStripLed(25, true); });
    rejects([&]{ panel.setButtonLight(64, true); });
    expect(!panel.flushOne(out));
}
