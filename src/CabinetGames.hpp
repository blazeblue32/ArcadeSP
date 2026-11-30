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

// When the manager takes the player to be in an arcade, it knows two-player machines by their slot
// numbers: these, each followed by the machine's second slot.
constexpr int PAIR_SLOTS[] = {7, 13, 15, 30};

inline bool IsStreetCrimes(eArcadeSaveSlot saved)
{
    return saved >= eArcadeSaveSlot::STREET_CRIMES_0 && saved <= eArcadeSaveSlot::STREET_CRIMES_3;
}

// Whether the arcades have this game in this slot.
inline bool IsArcadeSlotOf(const CabinetGame& game, int slot)
{
    const auto saved = g_ArcadeSaveSlots[slot];
    return IsStreetCrimes(game.SavedAs) ? IsStreetCrimes(saved) : saved == game.SavedAs;
}

// Gives each game its first slot in the manager, or -1 for one there is no room for. The manager has rules
// that go by slot number, so a game goes where the arcades have it while there is such a slot free.
inline std::vector<int> LayOutSlots(const std::vector<const CabinetGame*>& games)
{
    // For one-slot machines once the arcades' slots for their game are taken: first those of ordinary video
    // games, and the ones with special rules last. Never part of a pair.
    constexpr int SPARE_SLOTS[] = {10, 11, 12, 21, 22, 23, 24, 25, 26, 27, 28, 29, 32, 33, 34, 17, 18, 19, 20, 3, 4, 5, 6, 35, 36, 37, 38, 39, 40, 9, 0, 1, 2};

    std::array<bool, MANAGER_SLOTS> used{};
    std::vector<int> first(games.size(), -1);
    const auto take = [&](size_t game, int slot) {
        if (used[slot] || (games[game]->Slots > 1 && used[slot + 1]))
            return false;

        for (int i = 0; i < games[game]->Slots; i++)
            used[slot + i] = true;
        first[game] = slot;
        return true;
    };

    // The arcades' own slots first, so that no other game takes them.
    for (size_t i = 0; i < games.size(); i++)
    {
        for (int slot = 0; slot < MANAGER_SLOTS; slot++)
        {
            if (IsArcadeSlotOf(*games[i], slot) && take(i, slot))
                break;
        }
    }

    for (size_t i = 0; i < games.size(); i++)
    {
        if (first[i] >= 0)
            continue;

        if (games[i]->Slots > 1)
        {
            for (int slot : PAIR_SLOTS)
            {
                if (take(i, slot))
                    break;
            }
        }
        else
        {
            for (int slot : SPARE_SLOTS)
            {
                if (take(i, slot))
                    break;
            }
        }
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

    int streetCrimes = 0; // these come in four colours
    for (size_t i = 0; i < games.size() && i < first.size(); i++)
    {
        const int slot = first[i];
        if (slot < 0 || slot >= MANAGER_SLOTS)
            continue;

        auto saved = games[i]->SavedAs;
        if (IsStreetCrimes(saved))
        {
            // The arcades' colour for the slot, or in turn for a slot that isn't one of theirs.
            saved = IsArcadeSlotOf(*games[i], slot) ? g_ArcadeSaveSlots[slot] : static_cast<eArcadeSaveSlot>(static_cast<int>(saved) + streetCrimes % 4);
            streetCrimes++;
        }
        list[slot] = saved;
    }

    return list;
}
