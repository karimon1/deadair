// DEAD AIR - mouse button numbering and wheel weapon selection, kept free of SDL so it can be tested.
#pragma once

#include <cmath>

#include "gameplay/game_types.h"

namespace da {

// "Mouse N" as players know it: 1 left, 2 right, 3 middle, 4/5 side. SDL numbers the middle button 2
// and the right button 3. The mapping is its own inverse.
inline int mouseNumber(int sdlButton) { return sdlButton == 2 ? 3 : (sdlButton == 3 ? 2 : sdlButton); }

constexpr int kBindWheelUp = -6, kBindWheelDown = -7;

// Turns wheel events into whole notches. High-resolution wheels report fractions, which add up.
struct WheelNotches {
    float rest = 0;
    int add(float delta) {
        if (delta * rest < 0) rest = 0;  // direction reversed
        rest += delta;
        int n = (int)std::trunc(rest + (rest > 0 ? 1e-3f : -1e-3f));
        rest -= (float)n;
        return n;
    }
};

// Weapon selected by one wheel notch. A direction bound to a weapon slot selects that weapon and
// nothing else; one bound to NEXT WEAPON steps forward (and the opposite direction backward); one
// bound to any other control (`otherUse`) leaves the weapon alone. Unbound: up = previous, down = next.
inline int wheelWeapon(bool up, const int (&slotBinds)[WP_COUNT], int nextBind, bool otherUse, int current, unsigned mask) {
    int code = up ? kBindWheelUp : kBindWheelDown;
    for (int w = 0; w < WP_COUNT; ++w)
        if (slotBinds[w] == code) return (mask & (1u << w)) ? w : current;
    if (otherUse) return current;
    int dir = up ? -1 : 1;
    if (nextBind == kBindWheelUp) dir = up ? 1 : -1;
    return cycleWeapon(current, mask, dir);
}

}  // namespace da
