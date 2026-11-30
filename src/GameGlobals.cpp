#include "GameGlobals.hpp"
#include "ScriptData.hpp"

namespace
{
    constexpr int NEAR_CABINET_SLOT = 441 + 1; // within the player's block. Build 3889.

    // The player data is an array with one block per player, after the array's size.
    UINT64& PlayerData(int offset)
    {
        return *getGlobalPtr(g_ScriptData.Glb.Gpbd.Index + 1 + offset);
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
}
