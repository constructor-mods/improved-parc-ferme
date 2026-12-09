// SPDX-License-Identifier: MIT
// Following the cars that drive out of the pits, and the pit exit of the track each session.
#pragma once
#include "pit_exit.hpp"

namespace improved_parc_ferme {

// A car's pit status changed (from the game's own pit status hook). No game calls in here.
inline void pit_status_changed(int car, uint32_t status)
{
    std::lock_guard<std::mutex> lock(g_exit_mutex);
    uint32_t before = g_pit_status[car];
    g_pit_status[car] = status;
    if (status == kBackOnTrack && before == kLeavingPitLane) {
        g_just_exited.push_back(car);
    } else if (status != kLeavingPitLane) {
        g_pit_lane_path.erase(car);
    }
}

// In practice and qualifying, every frame: follows the cars driving down the pit lane and keeps where the end of the
// pit lane is.
inline void learn_pit_exit(void *pit_lane)
{
    std::lock_guard<std::mutex> lock(g_exit_mutex);
    auto now = ExitClock::now();
    for (const auto &[car, status] : g_pit_status) {
        if (status != kLeavingPitLane) {
            continue;
        }
        float *matrix = car_matrix(car_handle(car));
        if (!matrix) {
            continue;
        }
        std::deque<Sample> &path = g_pit_lane_path[car];
        path.push_back({now, copy_of(matrix), speed_limit_of(pit_lane, car)});
        if (path.size() > kMostSamples) {
            path.pop_front();
        }
    }
    for (int car : g_just_exited) {
        if (g_not_learned_from.count(car)) {
            g_pit_lane_path.erase(car);
            continue;
        }
        auto path = g_pit_lane_path.find(car);
        float *matrix = car_matrix(car_handle(car));
        if (path == g_pit_lane_path.end() || path->second.empty() || !matrix) {
            continue;
        }
        std::optional<PitExit> exit = pit_exit_from_path(path->second);
        g_pit_lane_path.erase(path);
        // The addon's list is kept over a car's own drive out: on some tracks the game's speed limit zone doesn't
        // show where the pit lane ends, so a drive out can find the wrong spot.
        if (!exit || g_pit_exit) {
            continue;
        }
        swofty::log("[improved-parc-ferme] pit exit found on %s: wait at %.1f %.1f %.1f, exit at %.1f %.1f",
                    g_track.c_str(), exit->spot[kPositionX], exit->spot[kPositionY], exit->spot[kPositionZ],
                    exit->exit_x, exit->exit_z);
        save_pit_exit(g_track, *exit);
        g_pit_exit = exit;
    }
    g_just_exited.clear();
}

// A session starts on a track: its pit exit, if a car has driven out of the pits there before.
inline void at_track(const std::string &track)
{
    std::lock_guard<std::mutex> lock(g_exit_mutex);
    g_pit_lane_path.clear();
    g_pit_status.clear();
    g_just_exited.clear();
    g_held.reset();
    if (track == g_track && g_pit_exit) {
        return;
    }
    g_track = track;
    g_pit_exit.reset();
    g_pit_exit_built_in = false;
    PitExit exit;
    if (track.empty()) {
        return;
    }
    const char *known = known_pit_exit(track);
    if (known && pit_exit_from(known, exit)) {
        g_pit_exit = exit;
        g_pit_exit_built_in = true;
        swofty::log("[improved-parc-ferme] pit exit of %s known from the addon", track.c_str());
        return;
    }
    if (load_pit_exit(track, exit)) {
        g_pit_exit = exit;
        swofty::log("[improved-parc-ferme] pit exit of %s known from an earlier visit", track.c_str());
    }
}

// The track wasn't known when the session started (its length comes later on some loads): look again, at most once
// a second. Never called while holding a lock.
inline void find_track_again()
{
    static std::chrono::steady_clock::time_point next{};
    auto now = std::chrono::steady_clock::now();
    if (now < next) {
        return;
    }
    next = now + std::chrono::seconds(1);
    {
        std::lock_guard<std::mutex> lock(g_exit_mutex);
        if (!g_track.empty() && g_track.rfind("length_", 0) == 0) {
            return;
        }
    }
    std::string track = track_name("");
    if (track.rfind("length_", 0) == 0) {
        swofty::log("[improved-parc-ferme] track found after the session start: %s", track.c_str());
        at_track(track);
    }
}

inline bool pit_exit_known()
{
    std::lock_guard<std::mutex> lock(g_exit_mutex);
    return g_pit_exit.has_value();
}

} // namespace improved_parc_ferme
