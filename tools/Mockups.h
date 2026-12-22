#pragma once
#include "hardware/Panel.h"

namespace sq {
inline void mockup(Panel& panel, bool harp) {
    const Color accent{0,100,86}, white{96,96,96}, dim{36,40,48};
    panel.setDisplayField(0, "Mode", dim);
    panel.setDisplayField(1, "Hold", dim);
    panel.setDisplayField(2, "Lead", dim);
    panel.setDisplayField(3, harp ? "HARP" : "CHORD", accent);
    panel.setDisplayField(4, harp ? "On" : "Off", white);
    panel.setDisplayField(5, harp ? "Off" : "On", white);
    panel.setDisplayField(6, harp ? "Dm9" : "Cmaj7", accent);
    panel.setDisplayField(7, harp ? "D F A C E" : "C E G B", white);
    panel.setDisplayField(8, harp ? "D2" : "C2", white);
    panel.setDisplayField(9, harp ? "1" : "0", white);
    panel.setDisplayField(10, harp ? "Open" : "Closed", white);
    panel.setDisplayField(11, "Bass", dim);
    panel.setDisplayField(12, "Inv", dim);
    panel.setDisplayField(13, "Spread", dim);
}
}
