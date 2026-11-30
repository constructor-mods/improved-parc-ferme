// SPDX-License-Identifier: MIT
// The cars a person drives. Only those can break parc ferme, so a pit lane start never goes to an AI car (a car
// number kept from another race can belong to someone else now).
#pragma once
#include <swofty/systems/cars.hpp>

#include <set>

namespace improved_parc_ferme {

// Empty when the launcher can't tell who drives (then every pit lane start stays). Calls into the launcher: never
// while holding g_mutex.
inline std::set<int> human_cars()
{
    std::set<int> humans;
    for (const swofty::cars::live::Car &car : swofty::cars::live::cars()) {
        if (!car.is_ai()) {
            humans.insert(int(car.index()));
        }
    }
    return humans;
}

} // namespace improved_parc_ferme
