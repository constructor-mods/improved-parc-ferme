// SPDX-License-Identifier: MIT
// Improved Parc Ferme: the setup rows stay open after qualifying, but changing a locked one means starting the race
// from the pit lane, like the real rule.
// Include mixin.hpp first: registry.hpp redefines SWOFTY_ADDON so the DLL exports SwoftyAddonRegister.
#include <swofty/mixin.hpp>
#include <swofty/mem.hpp>

#include <swofty/events.hpp>
#include <swofty/game.hpp>
#include <swofty/hud.hpp>
#include <swofty/registry.hpp>
#include <swofty/services.hpp>
#include <swofty/systems/cars.hpp>

#include "game_lock.hpp"
#include "human_cars.hpp"
#include "parc_ferme.hpp"
#include "parc_ferme_store.hpp"
#include "pit_exit.hpp"
#include "pit_exit_hold.hpp"
#include "pit_hold.hpp"
#include "pit_start.hpp"
#include "race_end.hpp"
#include "race_hud.hpp"
#include "rows_service.hpp"
#include "rules_setting.hpp"
#include "sessions.hpp"
#include "setup_rows.hpp"
#include "test_switch.hpp"
#include "unlock.hpp"

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <vector>

// The setup function is listed by address only in the headers: this gives it a type so it can be wrapped.
namespace swofty::game {
using Car_Setup_ApplyTuning_t = uint64_t(void *setup_manager, uint64_t *skip_mask, uint8_t *setup);
}

using namespace swofty;
using namespace improved_parc_ferme;

namespace {

// Cars sent to their garage at this race start, and when.
std::map<int, Clock::time_point> g_in_garage;
std::set<int> g_driven_out;
// Cars that drive to the end of the pit lane at this race start, and when they went to their garage.
std::map<int, Clock::time_point> g_at_pit_exit;
// A pit exit starter goes from its garage this soon.
constexpr auto kPitExitDriveOut = std::chrono::seconds(1);

// The test switch: the session started at this time and its test car isn't set up yet.
bool g_test_waiting = false;
Clock::time_point g_test_since;
constexpr auto kTestDelay = std::chrono::seconds(1);

// With the test switch: the test car gets a pit lane start in this session, as if the race had just started.
void apply_test_switch()
{
    if (g_test_car < 0 || !g_test_waiting || Clock::now() - g_test_since < kTestDelay) {
        return;
    }
    g_test_waiting = false;
    g_phase = Phase::racing;
    g_race_started = Clock::now();
    g_pit_lane_start = {g_test_car};
    g_in_garage.clear();
    g_driven_out.clear();
    g_at_pit_exit.clear();
    log("[improved-parc-ferme] test switch: car %d has a pit lane start", g_test_car);
}

// The session's car number for a car, or -1 if it isn't on the live car list.
int car_number(uintptr_t car)
{
    for (const auto &[number, handle] : improved_parc_ferme::car_handles()) {
        if (handle == car) {
            return number;
        }
    }
    return -1;
}

uint64_t service_locked_rows(int car)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (car < 0 || !checking() || g_pit_lane_start.count(car)) {
        return 0;
    }
    if (!g_parc_ferme.count({car, Block::first}) && !g_parc_ferme.count({car, Block::second})) {
        return 0;
    }
    return locked_row_bits();
}

int service_pit_lane_start(int car)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_pit_lane_start.count(car) ? 1 : 0;
}

uint32_t g_session = 0;
// The last race.start, to tell Restart Session from the formation lap and the red flag (both start the race again).
Clock::time_point g_last_race_start{};
// The last time the game came out of its pause menu (Restart Session is picked there).
Clock::time_point g_last_resume{};
// Restart Session in a race starts no new session: only the race started value goes back to 0, with no race.start
// around it. This long after the drop with no race.start, it was a restart.
constexpr auto kRestartWait = std::chrono::seconds(2);
// The session ended and no new one has been followed since.
bool g_session_ended = false;
// The game's Parc Ferme Rules setting for the session.
bool g_rules_on = true;

// A new session: qualifying (or a sprint shootout) starts parc ferme over, a race checks it until the start,
// practice forgets it.
void follow_session(uint32_t session, bool rules_on)
{
    if (session == g_session || session == 0) {
        return;
    }
    g_session = session;
    g_session_ended = false;
    g_race_got_going = false;
    g_pit_lane = nullptr;
    SessionKind kind = kind_of(session);
    // Parc Ferme Rules off in the game's settings: no parc ferme this session.
    if (!rules_on && kind != SessionKind::practice) {
        g_phase = Phase::other;
        g_pit_lane_start.clear();
        g_take_setup_now = false;
        log("[improved-parc-ferme] session %u: Parc Ferme Rules are off, nothing to do", session);
        return;
    }
    if (kind == SessionKind::qualifying) {
        g_phase = Phase::qualifying;
        start_qualifying();
        forget_saved_parc_ferme();
    } else if (kind == SessionKind::race) {
        g_phase = Phase::before_start;
        load_parc_ferme();
    } else {
        g_phase = Phase::other;
        g_pit_lane_start.clear();
        if (kind == SessionKind::practice) {
            forget_saved_parc_ferme();
        }
    }
    log("[improved-parc-ferme] session %u", session);
}

// Restart Session in the race: back to before the start, as at the session's start. Pit lane starts are kept.
void restart_race_session()
{
    stop_waiting();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_phase != Phase::racing) {
        return;
    }
    log("[improved-parc-ferme] race session restarted: parc ferme is checked again until the start");
    g_phase = Phase::before_start;
    g_race_starts = 0;
    g_restart_from_grid = false;
    g_race_got_going = false;
    new_session_lights();
    g_in_garage.clear();
    g_driven_out.clear();
    g_at_pit_exit.clear();
    crews_stay_hidden(false);
    hud_stays_in_garage(false);
}

// Watches the race started value for a Restart Session.
void follow_restarts()
{
    static uint64_t drops_seen = 0;
    static bool waiting = false;
    static Clock::time_point dropped_at{};
    uint64_t drops = g_race_start_drops.load();
    auto now = Clock::now();
    if (drops != drops_seen) {
        drops_seen = drops;
        waiting = true;
        dropped_at = now;
    }
    if (!waiting || now - dropped_at < kRestartWait) {
        return;
    }
    waiting = false;
    Clock::time_point last_start{};
    Clock::time_point last_resume{};
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        last_start = g_last_race_start;
        last_resume = g_last_resume;
    }
    // A race.start close to the drop: the formation lap is over or a red flag restart, not Restart Session.
    auto gap = last_start - dropped_at;
    if (gap < kRestartWait && gap > -kRestartWait) {
        return;
    }
    // Restart Session comes straight out of the pause menu.
    auto since_resume = dropped_at - last_resume;
    if (since_resume < Clock::duration::zero() || since_resume > kRestartWait) {
        return;
    }
    restart_race_session();
}

void frame(double, void *)
{
    follow_restarts();
    std::vector<Message> messages;
    std::vector<int> to_garage;
    std::vector<int> to_pit_exit;
    std::vector<int> to_drive_out;
    void *pit_lane = g_pit_lane;
    bool racing = false;
    bool waiting_in_garage = false;
    std::vector<int> to_exit_garage;
    find_track_again();
    bool exit_known = can_stop_cars() && pit_exit_known();
    bool exit_fits = false;
    if (exit_known) {
        exit_fits = pit_exit_fits_the_grid();
    }
    // The game's Parc Ferme Rules setting, read once per session (a game call: outside the lock).
    static uint32_t rules_session = 0;
    uint32_t session = session_number();
    if (session != rules_session && session != 0) {
        rules_session = session;
        bool rules_on = parc_ferme_rules_on();
        std::lock_guard<std::mutex> lock(g_mutex);
        g_rules_on = rules_on;
        log("[improved-parc-ferme] session %u: Parc Ferme Rules %s", session, rules_on ? "on" : "off");
    }
    // Who drives, only while a pit lane start still waits to be served.
    bool start_waiting = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (int car : g_pit_lane_start) {
            if (!g_in_garage.count(car) && !g_at_pit_exit.count(car)) {
                start_waiting = true;
            }
        }
    }
    std::set<int> humans;
    if (start_waiting && pit_lane) {
        humans = human_cars();
        static std::set<int> humans_logged;
        if (humans != humans_logged) {
            humans_logged = humans;
            std::string list;
            for (int car : humans) {
                list += " " + std::to_string(car);
            }
            log("[improved-parc-ferme] cars a person drives:%s", list.empty() ? " not known" : list.c_str());
        }
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        follow_session(session, g_rules_on);
        keep_seen_setups_open();
        parc_ferme_from_game_lock();
        apply_test_switch();
        if (g_parc_ferme_changed) {
            save_parc_ferme();
        }
        messages.swap(g_messages);
        racing = g_phase == Phase::racing;
        // The pit lane start waits for the start lights (after a formation lap they come at the second start). After
        // a red flag the race restarts from the grid: no pit lane start then.
        if (racing && pit_lane && !g_restart_from_grid && lights_coming()) {
            auto now = Clock::now();
            // An AI car never starts from the pit lane: only a person can break parc ferme.
            std::vector<int> ai_cars;
            for (int car : g_pit_lane_start) {
                if (!humans.empty() && !humans.count(car) && car != g_test_car) {
                    ai_cars.push_back(car);
                }
            }
            for (int car : ai_cars) {
                g_pit_lane_start.erase(car);
                g_parc_ferme_changed = true;
                log("[improved-parc-ferme] car %d is driven by the AI: no pit lane start", car);
            }
            for (int car : g_pit_lane_start) {
                if (g_in_garage.count(car) || g_at_pit_exit.count(car)) {
                    continue;
                }
                // The end of the pit lane when we know where it is on this track, else the garage.
                if (exit_known && exit_fits && g_at_pit_exit.empty()) {
                    g_at_pit_exit[car] = now;
                    to_pit_exit.push_back(car);
                } else {
                    if (exit_known && !exit_fits) {
                        log("[improved-parc-ferme] the known pit exit points against the grid: garage start");
                    }
                    g_in_garage[car] = now;
                    to_garage.push_back(car);
                }
            }
            for (const auto &[car, since] : g_in_garage) {
                if (g_driven_out.count(car)) {
                    continue;
                }
                if (now - since >= kDriveOutDelay) {
                    g_driven_out.insert(car);
                    to_drive_out.push_back(car);
                } else {
                    waiting_in_garage = true;
                }
            }
            for (const auto &[car, since] : g_at_pit_exit) {
                if (g_driven_out.count(car)) {
                    continue;
                }
                if (now - since >= kPitExitDriveOut) {
                    g_driven_out.insert(car);
                    to_drive_out.push_back(car);
                } else {
                    waiting_in_garage = true;
                }
            }
        }
    }
    // Outside the lock: all of these call into the game.
    watch_race_got_going(racing);
    // Every session, the race too: a car driving out of the pits shows where the end of the pit lane is.
    learn_pit_exit(pit_lane);
    for (const Message &message : messages) {
        if (hud::available()) {
            hud::toast(message.text, message.detail, 5, "generic");
            g_breach_told_at = Clock::now();
        }
    }
    // The breach message already says it; the pit lane start message is for a restart or a reload.
    bool breach_just_told = Clock::now() - g_breach_told_at < kBreachToldFor;
    if (!to_pit_exit.empty()) {
        for (int car : to_pit_exit) {
            start_at_pit_exit(car);
        }
        send_to_garage(pit_lane, to_pit_exit);
        if (!breach_just_told && hud::available()) {
            hud::toast("Pit lane start", "Parc ferme: wait at the pit exit until the field has passed", 5, "generic");
        }
    }
    if (racing) {
        HoldNews news = hold_at_pit_exit();
        if (news.waiting >= 0) {
            keep_parked_timer_full(news.waiting);
        }
        if (news.drive_out_again >= 0) {
            log("[improved-parc-ferme] car %d still in its garage at lights out: drives out now", news.drive_out_again);
            drive_out(pit_lane, {news.drive_out_again});
        }
        if (news.free_to_go && hud::available()) {
            hud::toast("Pit exit open", "Go!", 4, "generic");
        }
    }
    if (!to_garage.empty()) {
        // No stop at the pit exit line on this start: the lights don't wait for the car.
        let_lights_go();
        log("[improved-parc-ferme] garage start: the lights go as normal, the car drives out %lld s later",
            static_cast<long long>(kDriveOutDelay.count()));
        send_to_garage(pit_lane, to_garage);
        if (!breach_just_told && hud::available()) {
            hud::toast("Pit lane start", "Parc ferme: setup changed after qualifying", 5, "generic");
        }
    }
    if (waiting_in_garage) {
        keep_race_hud_on();
    }
    if (!to_drive_out.empty()) {
        drive_out(pit_lane, to_drive_out);
    }
}

} // namespace

SWOFTY_WRAP(Car_Setup_ApplyTuning, uint64_t, void *setup_manager, uint64_t *skip_mask, uint8_t *setup)
{
    uintptr_t car = 0;
    Block block = Block::first;
    Values values;
    if (read_setup(setup_manager, setup, car, block, values)) {
        int number = car_number(car);
        if (number >= 0) {
            std::lock_guard<std::mutex> lock(g_mutex);
            setup_seen(setup_manager, car);
            setup_applied(number, block, values);
        }
    }
    return orig(setup_manager, skip_mask, setup);
}

SWOFTY_WRAP(Game_Pitlane_SetVehicleStatus, void, void *self, uint8_t vehicle, uint32_t status)
{
    orig(self, vehicle, status);
    g_pit_lane = self;
    pit_status_changed(int(vehicle), status);
    if (status != kOnTrack) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_phase == Phase::qualifying) {
        close_parc_ferme(int(vehicle));
    }
}

// The race start's clutch prompt: not for the car driving down the pit lane.
SWOFTY_WRAP(Game_VehicleAntiStallSystem_IsStartPromptActive, bool, void *self, uint8_t vehicle)
{
    if (hide_start_prompt(int(vehicle))) {
        return false;
    }
    return orig(self, vehicle);
}

SWOFTY_ON_LOAD
{
    g_can_open_rows = keep_rows_open();
    follow_start_system();
    follow_gear_box();
    follow_lights_wait();
    follow_start_lights();
    read_test_switch();
    events::on_frame(frame);
}

SWOFTY_REGISTER
{
    // Tell other addons which setup rows are under parc ferme.
    static ParcFermeRows rows{};
    rows.size = sizeof rows;
    rows.locked_rows = service_locked_rows;
    rows.pit_lane_start = service_pit_lane_start;
    log("[improved-parc-ferme] rows service: %s", services::name(services::publish(rows)));
    // The track of the session, for the end of its pit lane.
    events::on("session.start").after([](std::span<const std::byte>, const events::Context &context) {
        std::string track;
        if (context.session()) {
            track = std::string(context.session()->track.id());
        }
        std::string name = track_name(track);
        std::string race = career_race(context, session_number());
        log("[improved-parc-ferme] session start at track \"%s\" (%s)", track.c_str(), name.c_str());
        stop_waiting();
        at_track(name);
        std::lock_guard<std::mutex> lock(g_mutex);
        // The weekend keeps the name it always had (the session's id, else the length).
        if (!track.empty()) {
            g_weekend_track = track;
        } else {
            g_weekend_track = name;
        }
        g_this_race = race;
        g_weekend_known = true;
        g_race_starts = 0;
        g_restart_from_grid = false;
        new_session_lights();
        g_test_waiting = g_test_car >= 0;
        g_test_since = Clock::now();
        // The session ended and this one has the same number (the race loaded again): follow it again.
        bool loaded_again = g_session_ended;
        if (g_session_ended) {
            uint32_t again = g_session;
            g_session = 0;
            follow_session(again, g_rules_on);
        }
        if (g_phase == Phase::before_start) {
            // Parc ferme from another track's weekend doesn't count here.
            if (g_parc_ferme_track != g_weekend_track) {
                start_qualifying();
            }
            // Nor does parc ferme kept from another career race at this track.
            if (!g_kept_race.empty() && g_kept_race != g_this_race) {
                log("[improved-parc-ferme] parc ferme was from another race (%s): forgotten", g_kept_race.c_str());
                start_qualifying();
                forget_saved_parc_ferme();
            }
            bool had_parc_ferme = !g_parc_ferme.empty();
            load_parc_ferme();
            // The race loaded again in this launch: who starts from the pit lane comes from the setups now.
            bool race_again = loaded_again || !g_kept_race.empty();
            if (race_again && had_parc_ferme && !g_take_setup_now) {
                check_setups_again();
            }
        }
    });
    // A restart in qualifying builds the cars again: parc ferme starts over.
    events::on("car.built").after([](std::span<const std::byte>, const events::Context &) {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_phase == Phase::qualifying && !g_in_parc_ferme.empty()) {
            log("[improved-parc-ferme] qualifying restarted: parc ferme starts over");
            g_parc_ferme.clear();
            g_in_parc_ferme.clear();
            g_pit_lane_start.clear();
        }
    });
    // race.start comes again for the lights after a formation lap, and for the restart after a red flag.
    events::on("race.start").after([](std::span<const std::byte>, const events::Context &) {
        stop_waiting();
        std::lock_guard<std::mutex> lock(g_mutex);
        g_race_starts += 1;
        g_last_race_start = Clock::now();
        g_phase = Phase::racing;
        g_restart_from_grid = restart_after_red_flag(g_race_starts);
        if (g_race_starts == 1) {
            g_race_started = Clock::now();
        } else if (g_restart_from_grid) {
            log("[improved-parc-ferme] race restarted after a red flag: every car starts from the grid");
        } else {
            log("[improved-parc-ferme] race start %d: the grid has formed up after the formation lap", g_race_starts);
        }
        new_lights(!g_restart_from_grid && !g_pit_lane_start.empty(), !g_restart_from_grid && !g_parc_ferme.empty());
        g_in_garage.clear();
        g_driven_out.clear();
        g_at_pit_exit.clear();
        crews_stay_hidden(false);
        hud_stays_in_garage(false);
    });
    events::on("game.resume").after([](std::span<const std::byte>, const events::Context &) {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_last_resume = Clock::now();
    });
    events::on("session.end").after([](std::span<const std::byte>, const events::Context &) {
        stop_waiting();
        std::lock_guard<std::mutex> lock(g_mutex);
        g_test_waiting = false;
        if (g_phase == Phase::qualifying) {
            close_all();
            g_parc_ferme_track = g_weekend_track;
            save_parc_ferme();
        }
        if (g_phase == Phase::racing && g_race_got_going) {
            left_the_race();
        }
        g_weekend_known = false;
        g_race_got_going = false;
        forget_seen_setups();
        // Quitting the race keeps parc ferme and the pit lane starts: loading the weekend again gives the same race.
        g_session_ended = true;
        g_phase = Phase::other;
        g_take_setup_now = false;
        crews_stay_hidden(false);
        hud_stays_in_garage(false);
    });
}

SWOFTY_ADDON()
