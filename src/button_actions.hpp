#pragma once

#include "macro.hpp"
#include "../sim/button_input.hpp"

namespace ap {
    inline void appendToggles(Macro& macro, std::vector<uint8_t> const& inputs) {
        uint8_t previous = 0;
        for (size_t i = 0; i < inputs.size(); ++i) {
            emitButtons(previous, inputs[i], [&](bool down, bool p2) {
                macro.toggles.push_back(Toggle{static_cast<int>(i), down, p2});
            });
            previous = inputs[i] & 3;
        }
    }
}
