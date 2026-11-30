// SPDX-License-Identifier: MIT
// The chequered flag ends the weekend: once the race has been run to the flag, its parc ferme is forgotten, so a new
// race at the same track starts clean.
#pragma once
#include <swofty/live.hpp>

#include <atomic>

namespace improved_parc_ferme {

// Seen the chequered flag in this race session.
inline std::atomic<bool> g_chequered_seen{false};

// Reads the game's flag. Calls into the launcher: never while holding g_mutex.
inline void watch_for_chequered_flag(bool racing)
{
    if (!racing || g_chequered_seen.load()) {
        return;
    }
    std::optional<swofty::live::Session> session = swofty::live::session();
    if (!session || !session->chequered) {
        return;
    }
    g_chequered_seen = true;
    swofty::log("[improved-parc-ferme] chequered flag: parc ferme ends with this race");
}

} // namespace improved_parc_ferme
