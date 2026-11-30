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
    constexpr int RACING_REPEAT_MS = 10000; // log again this often while nothing changes
    constexpr int RACING_MAX_CHANGES = 200; // per game, in case it moves about all the time

    bool g_PlayerHidden = false;

    // What was last logged about the racing game.
    struct
    {
        bool Running = false;
        uint32_t Position = 0; // where in its script it is waiting
        int ThreadState = 0;
        int State = 0;
        int Variant = 0;
        int Changes = 0;
        int ChangedAt = 0;
        int RepeatAt = 0;
    } g_Racing;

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

    // Where the racing game has got to, logged to show where it stops if it leaves the player stuck: where in
    // its script it is waiting and its own progress, on each change and now and then while there is none.
    void LogRacingGame()
    {
        auto thread = rage::scrThread::GetThread("road_arcade"_J);
        auto program = thread ? rage::scrProgram::GetProgram(*thread->Context()->ProgramHash()) : nullptr;
        auto stack = program && program->m_StaticCount > RACING_STATE ? thread->Stack() : nullptr;
        if (!stack)
        {
            if (g_Racing.Running)
                LOG("Racing game: ended.");
            g_Racing = {};
            return;
        }

        const uint32_t position = *thread->Context()->ProgramCounter();
        const int threadState = static_cast<int>(*thread->Context()->State());
        const int state = stack[RACING_STATE].Int;
        const int variant = stack[RACING_VARIANT].Int;
        const int now = MISC::GET_GAME_TIMER();

        const bool changed = !g_Racing.Running || position != g_Racing.Position || threadState != g_Racing.ThreadState || state != g_Racing.State || variant != g_Racing.Variant;
        if (changed)
        {
            g_Racing.Running = true;
            g_Racing.Position = position;
            g_Racing.ThreadState = threadState;
            g_Racing.State = state;
            g_Racing.Variant = variant;
            g_Racing.ChangedAt = now;
            if (++g_Racing.Changes > RACING_MAX_CHANGES)
                return;
        }
        else if (now < g_Racing.RepeatAt)
        {
            return;
        }

        g_Racing.RepeatAt = now + RACING_REPEAT_MS;
        LOGF("Racing game: at %u in its script, thread state %d, state %d, variant %d, unchanged for %d s.", position, threadState, state, variant, (now - g_Racing.ChangedAt) / 1000);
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
