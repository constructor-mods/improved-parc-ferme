// SPDX-License-Identifier: MIT
// Leaving a race that got going. In a career the same race can be loaded again, so its parc ferme is kept for that race.
// Anywhere else it is forgotten, so a new race at the same track starts clean.
#pragma once
#include "parc_ferme.hpp"
#include "parc_ferme_store.hpp"
#include "pit_hold.hpp"
#include "start_lights.hpp"

#include <swofty/events.hpp>

#include <atomic>
#include <string>

namespace improved_parc_ferme {

// The race in this session got going: the lights went out. The formation lap doesn't count.
inline std::atomic<bool> g_race_got_going{false};

inline void watch_race_got_going(bool racing)
{
    if (!racing || g_race_got_going.load() || g_race_started_value.load() == 0) {
        return;
    }
    // The start system also says "started" on the formation lap, before the lights.
    if (g_start_lights_update != nullptr && !g_lights_begun_in_session.load()) {
        return;
    }
    g_race_got_going = true;
    swofty::log("[improved-parc-ferme] the race is under way");
}

// Which career race this session is: the career, its season and round, and the session (a sprint and the Grand Prix are
// different races). Empty outside a career.
inline std::string career_race(const swofty::events::Context &context, uint32_t session)
{
    swofty::events::Mode mode = context.mode();
    if (mode != swofty::events::Mode::driver_career && mode != swofty::events::Mode::my_team) {
        return "";
    }
    const auto &career = context.career();
    if (!career) {
        return "";
    }
    return career->id + " season " + std::to_string(career->season) + " round " + std::to_string(career->round) +
           " session " + std::to_string(session);
}

// The player left a race that got going. Called while holding g_mutex.
inline void left_the_race()
{
    if (!g_this_race.empty() && !g_parc_ferme.empty()) {
        g_kept_race = g_this_race;
        save_parc_ferme();
        log("[improved-parc-ferme] race left: parc ferme kept for this race (%s)", g_kept_race.c_str());
        return;
    }
    start_qualifying();
    g_parc_ferme_track.clear();
    forget_saved_parc_ferme();
    log("[improved-parc-ferme] race over: parc ferme forgotten");
}

} // namespace improved_parc_ferme
