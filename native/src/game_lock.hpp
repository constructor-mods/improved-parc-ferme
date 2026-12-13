// SPDX-License-Identifier: MIT
// The game's own lock on the setup rows. A weekend whose qualifying ran before this addon was turned on comes back
// with the rows locked, so they are opened here as well, and parc ferme goes on with the setups the cars have.
#pragma once
#include "parc_ferme.hpp"
#include "parc_ferme_store.hpp"

#include <swofty/mem.hpp>

#include <cstdint>
#include <set>

namespace improved_parc_ferme {

// Where a car's setup keeps the rows the game has locked, and the rows parc ferme rules lock.
constexpr uintptr_t kLockedRows = 0x08;
constexpr uintptr_t kSetupChanged = 0x38;
constexpr uint64_t kParcFermeRows = 0x1203ff82;

// The unlock patch went in: this is the game build the setup layout above is from.
inline bool g_can_open_rows = false;
// Car setups the game applied in this session, to open again if the game locks them after that.
inline std::set<uintptr_t> g_seen_setups;
// The game had rows locked in this session.
inline bool g_game_locked_rows = false;

// Opens a car setup the game has locked. False if it wasn't locked. Called while holding g_mutex.
inline bool open_locked_rows(uintptr_t setup)
{
    uint64_t locked = 0;
    if (!swofty::mem::read(setup + kLockedRows, locked) || locked == 0) {
        return false;
    }
    // Anything else than parc ferme rows: not a setup we know, leave it.
    if ((locked & ~kParcFermeRows) != 0) {
        return false;
    }
    *reinterpret_cast<uint64_t *>(setup + kLockedRows) = 0;
    *reinterpret_cast<uint8_t *>(setup + kSetupChanged) = 1;
    g_game_locked_rows = true;
    return true;
}

// The game applies a car setup: open it if it is locked, and keep it to check again. Called while holding g_mutex.
inline void setup_seen(void *setup)
{
    if (!g_can_open_rows || !setup) {
        return;
    }
    uintptr_t address = reinterpret_cast<uintptr_t>(setup);
    g_seen_setups.insert(address);
    bool first = !g_game_locked_rows;
    if (open_locked_rows(address) && first) {
        log("[improved-parc-ferme] the game had the setup rows locked: opened");
    }
}

// Before the race start: the setups seen this session stay open. Called while holding g_mutex.
inline void keep_seen_setups_open()
{
    static bool told = false;
    if (g_phase != Phase::before_start) {
        told = false;
        return;
    }
    int opened = 0;
    for (uintptr_t setup : g_seen_setups) {
        if (open_locked_rows(setup)) {
            opened += 1;
        }
    }
    if (opened > 0 && !told) {
        told = true;
        log("[improved-parc-ferme] the game locked the setup rows again (%d cars): opened", opened);
    }
}

// The game had the rows locked but the addon has no parc ferme for this race: qualifying ran before the addon was
// on. The setups the cars have now become their parc ferme setups. Called while holding g_mutex.
inline void parc_ferme_from_game_lock()
{
    if (!g_game_locked_rows || g_phase != Phase::before_start) {
        return;
    }
    g_game_locked_rows = false;
    if (!g_parc_ferme.empty() || g_take_setup_now || g_weekend_track.empty()) {
        return;
    }
    g_parc_ferme = g_last_applied;
    g_parc_ferme_track = g_weekend_track;
    g_take_setup_now = true;
    g_parc_ferme_changed = true;
    log("[improved-parc-ferme] qualifying ran before the addon was on: parc ferme goes on with the setups the cars "
        "have now");
}

// The cars are built again: the setups seen so far may be gone. Called while holding g_mutex.
inline void forget_seen_setups()
{
    g_seen_setups.clear();
}

} // namespace improved_parc_ferme
