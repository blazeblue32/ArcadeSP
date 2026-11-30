#pragma once

#include "Footprint.hpp"
#include <string>

// The old decorative machines whose places working cabinets take. They are hidden while the cabinets are
// there: any that stand where a cabinet is, and ones listed for a cabinet in the ini.
namespace OldMachines
{
    // A cabinet that is in the world.
    struct Cabinet
    {
        std::string Name;
        Footprint Area;
    };

    Footprint FootprintOf(uint32_t model, const Vector3& origin, float heading);

    // Hides the machine of this model standing here, unless that is done already. The cabinet's name and
    // the reason are for the log.
    void Hide(const std::string& cabinet, uint32_t model, const Vector3& at, const char* why);

    // Hides the old machines overlapping these cabinets. They load one by one, so this needs repeating.
    void HideOverlapped(const std::vector<Cabinet>& cabinets);

    // Brings back everything hidden.
    void Restore();
}
