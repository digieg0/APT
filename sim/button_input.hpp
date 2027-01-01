#pragma once

#include <cstdint>
#include <initializer_list>

namespace ap {
    // Low bits are held states. High bits add a press and release inside this tick.
    template <class Emit>
    void emitButtons(uint8_t previous, uint8_t action, Emit emit) {
        for (int mask : {1, 2}) {
            if (action & (mask << 2)) {
                emit(true, mask == 2);
                emit(false, mask == 2);
                previous &= ~mask;
            }
            if ((action ^ previous) & mask) {
                emit((action & mask) != 0, mask == 2);
            }
        }
    }

    inline int pressCount(int previous, int action, int mask) {
        bool const tap = (action & (mask << 2)) != 0;
        return int(tap) + int((action & mask) && (tap || !(previous & mask)));
    }
}
