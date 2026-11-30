#pragma once

#include "CabinetGames.hpp"
#include <span>

// Game script variables used both inside the arcades and out in the world, so that where each is kept is
// only worked out here. ScriptData must be initialised first. "Player" is player 0, the only one in
// single player.
namespace GameGlobals
{
    // Bits of CabManagerFlags.
    constexpr UINT64 ACM_QUIT = 1 << 0;
    constexpr UINT64 ACM_HIDE_PLAYER = 1 << 1;
    constexpr UINT64 ACM_REFRESH = 1 << 3; // re-reads each slot's game from the online save data

    UINT64& CabManagerFlags(); // shared by the cabinet manager and the arcade scripts
    UINT64& CurrentProperty(); // the property the player is in, -1 if none
    UINT64& NearCabinetSlot(); // the slot the cabinet manager has the player at, -1 if none. Build 3889.

    // The cabinet games quit unless this is -1, as it is for them in the arcades. What else it stands for
    // isn't known. Build 3889.
    UINT64& InteriorGameValue();

    // The player's arcade's list of which machine is in each of the manager's slots.
    UINT64& CabinetSaveSlot(int slot);
    void WriteSlotList(std::span<const eArcadeSaveSlot, MANAGER_SLOTS> list);
}
