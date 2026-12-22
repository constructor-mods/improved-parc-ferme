// SPDX-License-Identifier: MIT
// Quitting the game between qualifying and the race doesn't get you out of parc ferme. The addon keeps which track
// had its qualifying and each car's parc ferme setup. Back in the race, a car whose setup differs from it starts from
// the pit lane; a car whose setup matches it (a save from before the change loaded again) starts from the grid. One
// weekend at a time: practice, a new qualifying or a race at another track starts it over. A career race left after its
// start keeps it too, for that same race only.
#pragma once
#include "parc_ferme.hpp"

#include <swofty/storage.hpp>

#include <map>
#include <sstream>
#include <string>

namespace improved_parc_ferme {

constexpr const char *kParcFermeFile = "parc_ferme.txt";

// The track of this weekend, from the session start.
inline std::string g_weekend_track;
// The session has started, so the track and the race below are this session's and not the last one's.
inline bool g_weekend_known = false;
// Which career race this is. Empty outside a career.
inline std::string g_this_race;

// Called while holding g_mutex. The file is ours: no game call.
inline void save_parc_ferme()
{
    g_parc_ferme_changed = false;
    if (g_weekend_track.empty()) {
        return;
    }
    std::string text = "track " + g_weekend_track + "\n";
    if (!g_kept_race.empty()) {
        text += "race " + g_kept_race + "\n";
    }
    for (const auto &[key, values] : g_parc_ferme) {
        text += "setup " + std::to_string(key.first) + " " + std::to_string(int(key.second));
        for (const LockedRow &row : kLockedRows) {
            text += " " + std::to_string(row_value(values, row.offset));
        }
        text += "\n";
    }
    swofty::storage::write(kParcFermeFile, text);
}

// Called while holding g_mutex.
inline void forget_saved_parc_ferme()
{
    swofty::storage::write(kParcFermeFile, "");
}

// One "setup" line of the file into a parc ferme setup. False if the line is broken.
inline bool read_setup_line(std::istringstream &line, SetupKey &key, Values &values)
{
    int car = -1;
    int block = 0;
    if (!(line >> car >> block) || car < 0 || (block != 0 && block != 1)) {
        return false;
    }
    key = {car, Block(block)};
    for (const LockedRow &row : kLockedRows) {
        int32_t value = 0;
        if (!(line >> value)) {
            return false;
        }
        set_row_value(values, row.offset, value);
    }
    return true;
}

// A race with no parc ferme from this launch: if qualifying at this track was before the game was closed, parc
// ferme goes on with the setups kept then. Called while holding g_mutex.
inline void load_parc_ferme()
{
    if (!g_weekend_known || !g_parc_ferme.empty() || g_take_setup_now || g_weekend_track.empty()) {
        return;
    }
    std::string text;
    if (swofty::storage::read(kParcFermeFile, text) != swofty::storage::Result::ok) {
        return;
    }
    std::istringstream input(text);
    std::string word;
    std::string track;
    if (!(input >> word >> track) || word != "track") {
        return;
    }
    // A race at another track: that weekend is over.
    if (track != g_weekend_track) {
        forget_saved_parc_ferme();
        return;
    }
    std::string kept_race;
    std::map<SetupKey, Values> kept;
    std::string line;
    std::getline(input, line);
    while (std::getline(input, line)) {
        std::istringstream words(line);
        SetupKey key{};
        Values values;
        if (!(words >> word)) {
            continue;
        }
        if (word == "race") {
            std::getline(words >> std::ws, kept_race);
        } else if (word == "setup" && read_setup_line(words, key, values)) {
            kept[key] = values;
        }
    }
    // Kept from another race at this track: that weekend is over.
    if (!kept_race.empty() && kept_race != g_this_race) {
        forget_saved_parc_ferme();
        log("[improved-parc-ferme] parc ferme was from another race (%s): forgotten", kept_race.c_str());
        return;
    }
    g_kept_race = kept_race;
    g_parc_ferme_track = track;
    if (kept.empty()) {
        // A file from an older version (no setups in it): the setups the cars have now are the parc ferme setups.
        g_parc_ferme = g_last_applied;
        g_take_setup_now = true;
        g_parc_ferme_changed = true;
        log("[improved-parc-ferme] qualifying at %s was before the game was closed: parc ferme goes on with the "
            "setups the cars have now",
            track.c_str());
        return;
    }
    g_parc_ferme = kept;
    log("[improved-parc-ferme] qualifying at %s was before the game was closed: parc ferme goes on (%zu setups)",
        track.c_str(), kept.size());
    check_setups_again();
}

} // namespace improved_parc_ferme
