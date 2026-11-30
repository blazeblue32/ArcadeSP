#include "GameGlobals.hpp"
#include "ScriptData.hpp"

namespace
{
    constexpr int NEAR_CABINET_SLOT = 441 + 1; // within the player's block. Build 3889.
    constexpr int INTERIOR_GAME_VALUE = 5379 + 1; // within the interior data. Build 3889.

    // The player data is an array with one block per player, after the array's size.
    UINT64& PlayerData(int offset)
    {
        return *getGlobalPtr(g_ScriptData.Glb.Gpbd.Index + 1 + offset);
    }

    // The same again, for the data about the player's properties.
    UINT64& PlayerPropertyData(int offset)
    {
        return *getGlobalPtr(g_ScriptData.Glb.GpbdFm.Index + 1 + g_ScriptData.Glb.GpbdFm.PropertyData + offset);
    }
}

namespace GameGlobals
{
    UINT64& CabManagerFlags()
    {
        return *getGlobalPtr(g_ScriptData.Glb.AcmData);
    }

    UINT64& CurrentProperty()
    {
        return PlayerData(g_ScriptData.Glb.Gpbd.SimpleInteriorData + g_ScriptData.Glb.Gpbd.CurSimpleInterior);
    }

    UINT64& NearCabinetSlot()
    {
        return PlayerData(NEAR_CABINET_SLOT);
    }

    UINT64& InteriorGameValue()
    {
        return *getGlobalPtr(g_ScriptData.Glb.SmplInteriorData.Index + INTERIOR_GAME_VALUE);
    }

    UINT64& CabinetSaveSlot(int slot)
    {
        return PlayerPropertyData(g_ScriptData.Glb.GpbdFm.ArcCabSaveSlots + 1 + slot); // after the array's size
    }

    void WriteSlotList(std::span<const eArcadeSaveSlot, MANAGER_SLOTS> list)
    {
        for (int i = 0; i < MANAGER_SLOTS; i++)
            CabinetSaveSlot(i) = static_cast<int64_t>(list[i]);
    }
}
