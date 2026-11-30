// SPDX-License-Identifier: MIT
// A race that got going ends the weekend: when its session ends, its parc ferme is forgotten, so a new race at the
// same track starts clean.
#pragma once
#include "pit_hold.hpp"

#include <atomic>

namespace improved_parc_ferme {

// The race in this session got going (the start system says the race has started).
inline std::atomic<bool> g_race_got_going{false};

inline void watch_race_got_going(bool racing)
{
    if (!racing || g_race_got_going.load() || g_race_started_value.load() == 0) {
        return;
    }
    g_race_got_going = true;
    swofty::log("[improved-parc-ferme] the race is under way: parc ferme ends with this race");
}

} // namespace improved_parc_ferme
