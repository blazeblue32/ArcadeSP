#include "CabinetUpkeep.hpp"
#include "GameGlobals.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>
#include <algorithm>
#include <string>

namespace
{
    // Static variables of road_arcade, which runs the racing games. Build 3889.
    constexpr int RACING_STATE = 951;
    constexpr int RACING_VARIANT = 893;
    constexpr int RACING_REPEAT_MS = 10000; // log again this often while nothing changes
    constexpr int RACING_MAX_CHANGES = 200; // per game, in case it moves about all the time

    bool g_PlayerHidden = false;

    // What was last logged about one running copy of the racing game.
    struct RacingCopy
    {
        bool Logged = false;
        uint32_t Position = 0; // where in its script it is waiting
        int ThreadState = 0;
        int State = 0;
        int Variant = 0;
        int Changes = 0;
        int ChangedAt = 0;
        int RepeatAt = 0;
    };

    std::map<uint32_t, RacingCopy> g_RacingCopies; // by thread number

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

    // The values a new copy of the racing game was started with, and the cabinet manager's own first one, its
    // instance number, which the manager works the game's instance number out from.
    void LogRacingStart(uint32_t id, const rage::scrValue* stack, const rage::scrProgram* program, int copies)
    {
        std::string values;
        for (uint32_t i = 0; i < program->m_ArgCount && program->m_ArgCount <= program->m_StaticCount; i++)
            values += " " + std::to_string(stack[program->m_StaticCount - program->m_ArgCount + i].Int);
        LOGF("Racing game %u: started, %d running. Start values:%s.", id, copies, values.c_str());

        auto manager = rage::scrThread::GetThread("am_mp_arc_cab_manager"_J);
        auto managerProgram = manager ? rage::scrProgram::GetProgram(*manager->Context()->ProgramHash()) : nullptr;
        auto managerStack = managerProgram && managerProgram->m_ArgCount && managerProgram->m_ArgCount <= managerProgram->m_StaticCount ? manager->Stack() : nullptr;
        if (managerStack)
            LOGF("Racing game %u: the cabinet manager's instance number is %d.", id, managerStack[managerProgram->m_StaticCount - managerProgram->m_ArgCount].Int);
    }

    // Where each copy of the racing game has got to, logged to show where one stops if it leaves the player
    // stuck: where in its script it is waiting and its own progress, on each change and now and then while
    // there is none.
    void LogRacingGames()
    {
        const auto threads = rage::scrThread::GetThreads("road_arcade"_J);

        for (auto copy = g_RacingCopies.begin(); copy != g_RacingCopies.end();)
        {
            const auto running = std::any_of(threads.begin(), threads.end(), [&](rage::scrThread* thread) { return *thread->Context()->Id() == copy->first; });
            if (running)
            {
                ++copy;
                continue;
            }

            LOGF("Racing game %u: ended.", copy->first);
            copy = g_RacingCopies.erase(copy);
        }

        for (auto thread : threads)
        {
            auto program = rage::scrProgram::GetProgram(*thread->Context()->ProgramHash());
            auto stack = program && program->m_StaticCount > RACING_STATE ? thread->Stack() : nullptr;
            if (!stack)
                continue;

            const uint32_t id = *thread->Context()->Id();
            auto& copy = g_RacingCopies[id];
            if (!copy.Logged)
                LogRacingStart(id, stack, program, static_cast<int>(threads.size()));

            const uint32_t position = *thread->Context()->ProgramCounter();
            const int threadState = static_cast<int>(*thread->Context()->State());
            const int state = stack[RACING_STATE].Int;
            const int variant = stack[RACING_VARIANT].Int;
            const int now = MISC::GET_GAME_TIMER();

            if (!copy.Logged || position != copy.Position || threadState != copy.ThreadState || state != copy.State || variant != copy.Variant)
            {
                copy.Logged = true;
                copy.Position = position;
                copy.ThreadState = threadState;
                copy.State = state;
                copy.Variant = variant;
                copy.ChangedAt = now;
                if (++copy.Changes > RACING_MAX_CHANGES)
                    continue;
            }
            else if (now < copy.RepeatAt)
            {
                continue;
            }

            copy.RepeatAt = now + RACING_REPEAT_MS;
            LOGF("Racing game %u: at %u in its script, thread state %d, state %d, variant %d, unchanged for %d s.", id, position, threadState, state, variant, (now - copy.ChangedAt) / 1000);
        }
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
    LogRacingGames();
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
