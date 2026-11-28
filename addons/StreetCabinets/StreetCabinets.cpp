// Street Cabinets: a test add-on that starts an arcade game from the machines out in the world.
// It needs ArcadeSP, whose single-player replacements let the arcade game scripts run.
//
// First test: stand at a street machine and press the context key (E) to play QUB3D.
// F9 logs the machines nearby. F10 force-quits the game.

#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include "enums.h"
#include "main.h"
#include "natives.h"

namespace
{
    constexpr const char* GAME_SCRIPT = "puzzle"; // QUB3D
    constexpr int GAME_ID = 274;                  // the arcade's id for it on build 3889
    constexpr int GAME_STACK_SIZE = 8344;
    constexpr int GAME_ARG_COUNT = 21;
    constexpr const char* MACHINE_MODELS[] = {"prop_arcade_01", "prop_arcade_02"};
    constexpr float PLAY_DISTANCE = 2.0f;
    constexpr int INPUT_CONTEXT = 51;
    constexpr ULONGLONG LOAD_TIMEOUT_MS = 10000;

    std::ofstream g_Log;

    void Log(const char* format, ...)
    {
        char message[512];
        va_list args;
        va_start(args, format);
        vsnprintf(message, sizeof(message), format, args);
        va_end(args);

        SYSTEMTIME time;
        GetLocalTime(&time);
        char prefix[16];
        snprintf(prefix, sizeof(prefix), "[%02d:%02d:%02d] ", time.wHour, time.wMinute, time.wSecond);
        g_Log << prefix << message << std::endl;
    }

    bool WasPressed(int key)
    {
        return (GetAsyncKeyState(key) & 1) != 0;
    }

    Object FindMachine(float radius, const char** model = nullptr)
    {
        const auto position = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        for (auto name : MACHINE_MODELS)
        {
            const Object object = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(position.x, position.y, position.z, radius, MISC::GET_HASH_KEY(name), FALSE, FALSE, FALSE);
            if (ENTITY::DOES_ENTITY_EXIST(object))
            {
                if (model)
                    *model = name;
                return object;
            }
        }

        return 0;
    }

    void LogMachinesNearby()
    {
        const auto position = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        Log("F9: player at %.2f, %.2f, %.2f.", position.x, position.y, position.z);
        for (auto name : MACHINE_MODELS)
        {
            const Object object = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(position.x, position.y, position.z, 10.0f, MISC::GET_HASH_KEY(name), FALSE, FALSE, FALSE);
            if (!ENTITY::DOES_ENTITY_EXIST(object))
            {
                Log("F9: no %s found within 10 m.", name);
                continue;
            }

            const auto coords = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            Log("F9: %s (object %d) at %.2f, %.2f, %.2f, heading %.1f.", name, object, coords.x, coords.y, coords.z, ENTITY::GET_ENTITY_HEADING(object));
        }
    }

    void ShowHelp(const char* text)
    {
        HUD::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
        HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(text);
        HUD::END_TEXT_COMMAND_DISPLAY_HELP(0, FALSE, TRUE, -1);
    }

    int RunningGames()
    {
        return SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(MISC::GET_HASH_KEY(GAME_SCRIPT));
    }

    void PlayGame()
    {
        if (!SCRIPT::DOES_SCRIPT_EXIST(GAME_SCRIPT))
        {
            Log("Script %s does not exist.", GAME_SCRIPT);
            return;
        }

        const auto requested = GetTickCount64();
        while (!SCRIPT::HAS_SCRIPT_LOADED(GAME_SCRIPT))
        {
            if (GetTickCount64() - requested >= LOAD_TIMEOUT_MS)
            {
                Log("Script %s did not load.", GAME_SCRIPT);
                return;
            }
            SCRIPT::REQUEST_SCRIPT(GAME_SCRIPT);
            WAIT(0);
        }

        // The settings the arcade passes to this game. Each is one 8 byte script value.
        int64_t args[GAME_ARG_COUNT]{};
        args[0] = GAME_ID;
        args[1] = args[2] = args[9] = args[16] = args[20] = -1;
        args[19] = 0; // variant, only used inside a property

        const int thread = BUILTIN::START_NEW_SCRIPT_WITH_ARGS(GAME_SCRIPT, reinterpret_cast<Any*>(args), GAME_ARG_COUNT, GAME_STACK_SIZE);
        SCRIPT::SET_SCRIPT_AS_NO_LONGER_NEEDED(GAME_SCRIPT);
        if (thread == 0)
        {
            Log("Could not start %s (no free script stack of that size?).", GAME_SCRIPT);
            return;
        }

        Log("Started %s, thread %d.", GAME_SCRIPT, thread);
        const auto started = GetTickCount64();
        ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(), TRUE);

        bool forced = false;
        WAIT(0);
        while (RunningGames() > 0)
        {
            if (WasPressed(VK_F10))
            {
                MISC::TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME(GAME_SCRIPT);
                CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
                HUD::DISPLAY_RADAR(TRUE);
                HUD::DISPLAY_HUD(TRUE);
                forced = true;
                break;
            }
            WAIT(0);
        }

        ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(), FALSE);
        PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), TRUE, 0);
        Log("%s %s after %llu ms.", GAME_SCRIPT, forced ? "was force-quit" : "ended", GetTickCount64() - started);
    }

    void ScriptMain()
    {
        g_Log.open("StreetCabinets.log", std::ios::out | std::ios::trunc);
        Log("Street Cabinets test loaded.");

        if (!GetModuleHandleA("ArcadeSP.asi"))
        {
            Log("ArcadeSP.asi is not loaded. This add-on needs it.");
            return;
        }

        Object lastMachine = 0;
        while (true)
        {
            if (WasPressed(VK_F9))
                LogMachinesNearby();

            const Ped player = PLAYER::PLAYER_PED_ID();
            const char* model = nullptr;
            const Object machine = FindMachine(PLAY_DISTANCE, &model);
            if (machine && PED::IS_PED_ON_FOOT(player) && !ENTITY::IS_ENTITY_DEAD(player, FALSE) && RunningGames() == 0)
            {
                if (machine != lastMachine)
                    Log("At a street machine: %s (object %d).", model, machine);
                lastMachine = machine;

                ShowHelp("Press ~INPUT_CONTEXT~ to play QUB3D.");
                if (PAD::IS_CONTROL_JUST_PRESSED(0, INPUT_CONTEXT))
                {
                    HUD::CLEAR_HELP(TRUE);
                    PlayGame();
                }
            }

            WAIT(0);
        }
    }
}

BOOL APIENTRY DllMain(HMODULE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
        scriptRegister(instance, ScriptMain);
    else if (reason == DLL_PROCESS_DETACH)
        scriptUnregister(instance);

    return TRUE;
}
