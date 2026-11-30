#pragma once

#include <array>
#include <cstdint>
#include <vector>

// The games the cabinet manager can run.
struct CabinetGame
{
    const char* Name;
    int Type;        // the manager's number for it
    uint32_t Model;  // used for working out where the cabinet goes
    uint32_t Script; // runs while the game is being played
    int Slots;       // how many of the manager's slots it takes
    int Colour;      // default map icon colour
};

extern const std::array<CabinetGame, 17> g_CabinetGames;

// Gives each game, in order, the next free slots of a manager that has this many. The result is each
// game's first slot, or -1 for one that doesn't fit.
inline std::vector<int> LayOutSlots(const std::vector<const CabinetGame*>& games, int capacity)
{
    std::vector<int> first;
    int used = 0;
    for (const auto* game : games)
    {
        const bool fits = used + game->Slots <= capacity;
        first.push_back(fits ? used : -1);
        if (fits)
            used += game->Slots;
    }

    return first;
}
