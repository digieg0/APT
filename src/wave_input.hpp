#pragma once

#include <cstdint>

namespace ap {
    // A pause or input flush can release a button while the plan still holds it.
    // Repair only unchanged wave inputs. Explicit edges and taps are queued by
    // the caller, and a shared dual has only one physical button.
    template<class Layer, class Emit>
    void reconcileWaveButtons(Layer* layer, uint8_t desired, uint8_t explicitEdges, Emit emit) {
        bool const independent = layer->m_levelSettings && layer->m_levelSettings->m_twoPlayerMode &&
                                 layer->m_gameState.m_isDualMode;
        for (int i = 0; i < (independent ? 2 : 1); ++i) {
            auto* p = i ? layer->m_player2 : layer->m_player1;
            int const mask = 1 << i;
            if ((explicitEdges & mask) || !p || !p->m_isDart || p->m_controlsDisabled) continue;
            auto const it = p->m_holdingButtons.find(1);
            bool const held = it != p->m_holdingButtons.end() && it->second;
            bool const want = (desired & mask) != 0;
            if (held != want) emit(want, i == 1);
        }
    }
}
