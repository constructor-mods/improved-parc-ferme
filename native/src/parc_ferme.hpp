// SPDX-License-Identifier: MIT
// Parc ferme: the setup each car has when it first leaves the pits in qualifying, and the cars that changed a
// locked row after that. Those cars start the next race from the pit lane.
#pragma once
#include "setup_rows.hpp"

#include <swofty/mixin.hpp>

#include <chrono>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace improved_parc_ferme {

using swofty::log;
using Clock = std::chrono::steady_clock;

enum class Phase { other, qualifying, before_start, racing };

// How long after the race start a late setup change still counts (the game applies the grid menu's changes when
// the player leaves it).
constexpr auto kLateChange = std::chrono::seconds(10);

// One setup set of one car.
using SetupKey = std::pair<int, Block>;

// Something to tell the player, shown outside the lock.
struct Message {
    std::string text;
    std::string detail;
};

inline std::mutex g_mutex;
inline Phase g_phase = Phase::other;
inline Clock::time_point g_race_started;
inline std::map<SetupKey, Values> g_last_applied;
inline std::map<SetupKey, Values> g_parc_ferme;
inline std::set<int> g_in_parc_ferme;
inline std::set<int> g_pit_lane_start;
// Pit lane starts found when the race was loaded again, from the setups the game had applied by then.
inline std::set<int> g_found_on_load;
// The track the parc ferme above is from.
inline std::string g_parc_ferme_track;
// The career race the parc ferme above was kept from when the player left it. Empty when no race got going yet.
inline std::string g_kept_race;
inline std::vector<Message> g_messages;
// When the last breach message showed, so the pit lane start message doesn't say it again.
inline Clock::time_point g_breach_told_at{};
constexpr auto kBreachToldFor = std::chrono::seconds(10);
// Set when a car broke parc ferme and it should be saved.
inline bool g_parc_ferme_changed = false;
// Back in a race after the game was closed since qualifying: the setup each car has now is its parc ferme setup.
inline bool g_take_setup_now = false;
// How many times the race has started in this session (a formation lap counts as a start too).
inline int g_race_starts = 0;
// This start is the restart after a red flag: every car lines up on the grid in its race order, the pit lane starter
// too.
inline bool g_restart_from_grid = false;

// A new qualifying: every car is out of parc ferme until it leaves the pits.
inline void start_qualifying()
{
    g_parc_ferme.clear();
    g_in_parc_ferme.clear();
    g_pit_lane_start.clear();
    g_found_on_load.clear();
    g_kept_race.clear();
    g_take_setup_now = false;
}

// The car's setup goes into parc ferme as it is now.
inline void close_parc_ferme(int car)
{
    if (g_in_parc_ferme.count(car)) {
        return;
    }
    g_in_parc_ferme.insert(car);
    for (const auto &[key, values] : g_last_applied) {
        if (key.first == car) {
            g_parc_ferme[key] = values;
        }
    }
    log("[improved-parc-ferme] car %d in parc ferme", car);
}

// Qualifying ends: a car that never left the pits is in parc ferme too.
inline void close_all()
{
    std::set<int> cars;
    for (const auto &[key, values] : g_last_applied) {
        cars.insert(key.first);
    }
    for (int car : cars) {
        close_parc_ferme(car);
    }
}

// Whether a setup change now can still break parc ferme.
inline bool checking()
{
    if (g_phase == Phase::qualifying || g_phase == Phase::before_start) {
        return true;
    }
    return g_phase == Phase::racing && Clock::now() - g_race_started < kLateChange;
}

// The locked rows where a setup differs from the car's parc ferme setup. Empty when it matches or there is none.
inline std::string rows_off_parc_ferme(const SetupKey &key, const Values &values)
{
    auto kept = g_parc_ferme.find(key);
    if (kept == g_parc_ferme.end()) {
        return "";
    }
    return changed_rows(kept->second, values);
}

// Whether every setup the game keeps for a car matches its parc ferme setup (it applies two, one after the other).
inline bool all_setups_match(int car)
{
    for (const auto &[key, values] : g_last_applied) {
        if (key.first == car && !rows_off_parc_ferme(key, values).empty()) {
            return false;
        }
    }
    return true;
}

inline void broke_parc_ferme(int car, const std::string &rows)
{
    g_pit_lane_start.insert(car);
    g_parc_ferme_changed = true;
    log("[improved-parc-ferme] car %d broke parc ferme (%s): pit lane start", car, rows.c_str());
    g_messages.push_back({"Parc ferme broken", "Changed " + rows + ": you start from the pit lane"});
}

// The race was loaded again: who starts from the pit lane comes from the setups the cars have now, not from an earlier
// try at this race (a save from before the change brings the parc ferme setup back).
inline void check_setups_again()
{
    g_pit_lane_start.clear();
    g_found_on_load.clear();
    for (const auto &[key, values] : g_last_applied) {
        if (g_pit_lane_start.count(key.first)) {
            continue;
        }
        std::string rows = rows_off_parc_ferme(key, values);
        if (rows.empty()) {
            continue;
        }
        g_found_on_load.insert(key.first);
        broke_parc_ferme(key.first, rows);
    }
}

// The game applies a setup to a car: keeps it, and checks it against parc ferme.
inline void setup_applied(int car, Block block, const Values &values)
{
    SetupKey key{car, block};
    auto before = g_last_applied.find(key);
    if (before != g_last_applied.end()) {
        std::string changed = changed_rows(before->second, values);
        if (!changed.empty()) {
            log("[improved-parc-ferme] car %d setup %d changed (%s)", car, int(block), changed.c_str());
        }
    }
    g_last_applied[key] = values;
    if (g_take_setup_now && !g_parc_ferme.count(key)) {
        g_parc_ferme[key] = values;
        g_parc_ferme_changed = true;
        return;
    }
    if (!checking()) {
        return;
    }
    std::string rows = rows_off_parc_ferme(key, values);
    // A pit lane start found when the race loaded, from a setup the game hadn't put back yet: the game now applies the
    // parc ferme setup, so the car starts from the grid.
    if (g_found_on_load.count(car)) {
        if (all_setups_match(car)) {
            g_found_on_load.erase(car);
            g_pit_lane_start.erase(car);
            g_parc_ferme_changed = true;
            log("[improved-parc-ferme] car %d has its parc ferme setup again: no pit lane start", car);
        }
        return;
    }
    if (rows.empty() || g_pit_lane_start.count(car)) {
        return;
    }
    broke_parc_ferme(car, rows);
}

} // namespace improved_parc_ferme
