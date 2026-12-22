// SPDX-License-Identifier: MIT
// The game's own lock on the setup rows. A weekend whose qualifying ran before this addon was turned on comes back
// with the rows locked, so they are opened here as well, and parc ferme goes on with the setups the cars have.
#pragma once
#include "parc_ferme.hpp"
#include "parc_ferme_store.hpp"
#include "setup_rows.hpp"

#include <swofty/mem.hpp>

#include <cstdint>
#include <map>

namespace improved_parc_ferme {

// Where a car's setup keeps the rows the game has locked, and the rows parc ferme rules lock.
constexpr uintptr_t kLockMask = 0x08;
constexpr uintptr_t kSetupChanged = 0x38;
constexpr uint64_t kParcFermeRows = 0x1203ff82;

// The unlock patch went in: this is the game build the setup layout above is from.
inline bool g_can_open_rows = false;
// Car setups the game applied in this session and the car each belongs to, to open again if the game locks them
// after that.
inline std::map<uintptr_t, uintptr_t> g_seen_setups;
// The game had rows locked in this session.
inline bool g_game_locked_rows = false;
// What was logged this session, so each line shows once.
inline bool g_told_lock = false;
inline bool g_told_lock_again = false;
inline bool g_told_seen = false;

// Opens a car setup the game has locked with the parc ferme rows. False if it wasn't. Called while holding g_mutex.
inline bool open_locked_rows(uintptr_t setup, const char *where, bool &told)
{
    uint64_t locked = 0;
    if (!swofty::mem::read(setup + kLockMask, locked)) {
        return false;
    }
    if ((locked & kParcFermeRows) != kParcFermeRows) {
        return false;
    }
    *reinterpret_cast<uint64_t *>(setup + kLockMask) = locked & ~kParcFermeRows;
    *reinterpret_cast<uint8_t *>(setup + kSetupChanged) = 1;
    g_game_locked_rows = true;
    if (!told) {
        told = true;
        log("[improved-parc-ferme] the game had the setup rows locked (0x%llx): opened %s",
            static_cast<unsigned long long>(locked), where);
    }
    return true;
}

// Whether a setup kept earlier still belongs to the same car, so it is safe to write to.
inline bool still_same_setup(uintptr_t setup, uintptr_t car)
{
    uintptr_t now = 0;
    if (!swofty::mem::read(setup + kSetupCar, now)) {
        return false;
    }
    return now == car;
}

// The game applies a car setup: open it if it is locked, and keep it to check again. Called while holding g_mutex.
inline void setup_seen(void *setup, uintptr_t car)
{
    if (!g_can_open_rows || !setup || !car) {
        return;
    }
    uintptr_t address = reinterpret_cast<uintptr_t>(setup);
    g_seen_setups[address] = car;
    open_locked_rows(address, "when the game applied it", g_told_lock);
}

// Before the race start: the setups seen this session stay open. Called while holding g_mutex.
inline void keep_seen_setups_open()
{
    if (g_phase != Phase::before_start) {
        return;
    }
    if (!g_told_seen) {
        g_told_seen = true;
        log("[improved-parc-ferme] %zu car setups seen before the race start", g_seen_setups.size());
    }
    for (auto entry = g_seen_setups.begin(); entry != g_seen_setups.end();) {
        if (!still_same_setup(entry->first, entry->second)) {
            entry = g_seen_setups.erase(entry);
            continue;
        }
        open_locked_rows(entry->first, "again before the race start", g_told_lock_again);
        ++entry;
    }
}

// The game had the rows locked but the addon has no parc ferme for this race: qualifying ran before the addon was
// on. The setups the cars have now become their parc ferme setups. Called while holding g_mutex.
inline void parc_ferme_from_game_lock()
{
    if (!g_game_locked_rows || !g_weekend_known || g_phase != Phase::before_start) {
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

// The session is over: the setups seen in it may be gone. Called while holding g_mutex.
inline void forget_seen_setups()
{
    g_seen_setups.clear();
    g_game_locked_rows = false;
    g_told_lock = false;
    g_told_lock_again = false;
    g_told_seen = false;
}

} // namespace improved_parc_ferme
