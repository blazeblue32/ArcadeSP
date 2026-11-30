#pragma once

#include "Constants.hpp"
#include <array>
#include <cstdint>
#include <vector>

constexpr int MANAGER_SLOTS = 41;

// The games the cabinet manager can run.
struct CabinetGame
{
    const char* Name;
    int Type;        // the manager's number for it
    uint32_t Model;  // used for working out where the cabinet goes
    uint32_t Script; // runs while the game is being played
    int Slots;       // how many of the manager's slots it takes
    int Colour;      // default map icon colour
    eArcadeSaveSlot SavedAs; // its entry in the games' slot list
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

// The games keep their own list of which machine is in each of the manager's slots, and may read it to know
// what they are. This is what it should say for these games, given each one's first slot as above. Slots
// without a machine of their own, such as a two-player machine's second, are INVALID.
inline std::array<eArcadeSaveSlot, MANAGER_SLOTS> SlotList(const std::vector<const CabinetGame*>& games, const std::vector<int>& first)
{
    std::array<eArcadeSaveSlot, MANAGER_SLOTS> list;
    list.fill(eArcadeSaveSlot::INVALID);

    int streetCrimes = 0; // these come in four colours, taken in turn
    for (size_t i = 0; i < games.size() && i < first.size(); i++)
    {
        if (first[i] < 0 || first[i] >= MANAGER_SLOTS)
            continue;

        auto saved = games[i]->SavedAs;
        if (saved == eArcadeSaveSlot::STREET_CRIMES_0)
            saved = static_cast<eArcadeSaveSlot>(static_cast<int>(saved) + streetCrimes++ % 4);
        list[first[i]] = saved;
    }

    return list;
}
