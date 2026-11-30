#include "CabinetUpkeep.hpp"
#include "GameGlobals.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>

namespace
{
    // Static variables of road_arcade, which runs the racing games. Build 3889.
    constexpr int RACING_STATE = 951;
    constexpr int RACING_VARIANT = 893;

    bool g_PlayerHidden = false;
    int g_RacingState = -1;

    // The claw crane doesn't ask for the player to be hidden, but needs it while its camera is in use.
    bool IsClawCameraActive()
    {
        auto thread = rage::scrThread::GetThread("am_mp_arcade_claw_crane"_J);
        auto stack = thread ? thread->Stack() : nullptr;
        return stack && CAM::DOES_CAM_EXIST(stack[g_ScriptData.Stc.ArcClawCrane.ClawCraneData + g_ScriptData.Stc.ArcClawCrane.ClawCraneCamera].Int);
    }

    // The cabinets ask for the player to be hidden during some games, and the way they do it
    // (SET_ENTITY_LOCALLY_INVISIBLE) doesn't work in single player. Visibility is only touched for that, so
    // this doesn't fight anything else that changes it.
    void UpdatePlayerHiding()
    {
        const bool hide = (GameGlobals::CabManagerFlags() & GameGlobals::ACM_HIDE_PLAYER) != 0 || IsClawCameraActive();
        if (!hide && !g_PlayerHidden)
            return;

        ENTITY::SET_ENTITY_VISIBLE(PLAYER::PLAYER_PED_ID(), !hide, FALSE);
        if (hide != g_PlayerHidden)
        {
            LOGF("Player %s.", hide ? "hidden" : "shown again");
            g_PlayerHidden = hide;
        }
    }

    // The racing game's progress, logged to show where it stops if it leaves the player stuck.
    void LogRacingGame()
    {
        auto thread = rage::scrThread::GetThread("road_arcade"_J);
        auto program = thread ? rage::scrProgram::GetProgram(*thread->Context()->ProgramHash()) : nullptr;
        auto stack = program && program->m_StaticCount > RACING_STATE ? thread->Stack() : nullptr;
        const int state = stack ? stack[RACING_STATE].Int : -1;
        if (state == g_RacingState)
            return;

        g_RacingState = state;
        if (stack)
            LOGF("Racing game: state %d, variant %d.", state, stack[RACING_VARIANT].Int);
        else
            LOG("Racing game: ended.");
    }

    // While Madam Nazar talks, her script layers a mouth animation (prop_mouth_loop) over her body
    // animation, which wrecks her arms and mouth in single player. Play the body animation on its own
    // instead; her mouth stays still. The script's outro then takes over as usual.
    void FixNazarTalking()
    {
        const auto coords = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        const Object nazar = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(coords.x, coords.y, coords.z, 100.0f, "ch_prop_arcade_fortune_01a"_J, FALSE, FALSE, FALSE);
        if (!ENTITY::DOES_ENTITY_EXIST(nazar))
            return;

        for (auto dict : {"ANIM_HEIST@ARCADE@FORTUNE@MALE@", "ANIM_HEIST@ARCADE@FORTUNE@FEMALE@"})
        {
            if (!ENTITY::IS_ENTITY_PLAYING_ANIM(nazar, dict, "prop_mouth_loop", 3))
                continue;

            TASK::STOP_ANIM_PLAYBACK(nazar, 1, TRUE);
            TASK::STOP_ANIM_PLAYBACK(nazar, 0, TRUE);
            ENTITY::STOP_ENTITY_ANIM(nazar, "prop_body_loop", dict, -8.0f);
            ENTITY::PLAY_ENTITY_ANIM(nazar, "prop_body_loop", dict, 8.0f, TRUE, FALSE, FALSE, 0.0f, 0);
            return;
        }
    }
}

void UpdateCabinetUpkeep()
{
    UpdatePlayerHiding();
    FixNazarTalking();
    LogRacingGame();
}

void EndCabinetUpkeep()
{
    if (!g_PlayerHidden)
        return;

    ENTITY::SET_ENTITY_VISIBLE(PLAYER::PLAYER_PED_ID(), TRUE, FALSE);
    g_PlayerHidden = false;
}

bool IsPlayerHiddenByCabinet()
{
    return g_PlayerHidden;
}
