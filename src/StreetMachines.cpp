// First test of working cabinets out in the world: one decorative machine on Del Perro Pier is
// replaced by a cabinet which the game's own arcade cabinet manager creates.
//
// Outside a property the manager's position lookup returns without writing anything, so the position
// written into its variables here is the one it creates the cabinet at. Its other uses of that lookup,
// including the "stand here to play" check, still get nothing, so playing isn't expected to work yet.

#include "StreetMachines.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>

namespace
{
    constexpr uint32_t CAB_MANAGER = "am_mp_arc_cab_manager"_J;
    constexpr int CAB_MANAGER_STACK_SIZE = 8344;

    // The manager's settings, in the order am_mp_arcade passes them. Arrays start with their size.
    constexpr int ARG_COUNT = 87;
    constexpr int ARG_INSTANCE = 0;
    constexpr int ARG_VARIANTS = 1;
    constexpr int ARG_TYPES = 44;
    constexpr int ARG_PROPERTY_TYPE = 86;
    constexpr int NUM_SLOTS = 41;
    constexpr int CAB_TYPE_QUB3D = 15;

    // The manager's static variables on Legacy 1.0.3889.0. Checked before anything is written.
    constexpr int STC_HOST_STATE = 550 + 784;
    constexpr int STC_CABS = 1336;
    constexpr int CABS_SLOT_COUNT = 43;
    constexpr int CABS_CURRENT_SLOT = 44;
    constexpr int CABS_HEADINGS = 157;
    constexpr int CABS_COORDS = 199;
    constexpr int CABS_STATE = 356;
    constexpr int CABS_TYPES = 357;
    constexpr int CABS_OBJECTS = 748;
    constexpr int CABS_SCREENS = 790;
    constexpr int CABS_PROPERTY_TYPE = 1535;

    constexpr Vector3 PIER = {-1662.0f, -1070.0f, 12.0f};
    constexpr float SEARCH_DISTANCE = 60.0f; // from PIER, when to look for the machine
    constexpr float SEARCH_RADIUS = 40.0f;   // around PIER, where to look for it
    constexpr float START_DISTANCE = 40.0f;  // from the machine
    constexpr float STOP_DISTANCE = 80.0f;
    constexpr uint32_t DUMMY_MODELS[] = {"prop_arcade_01"_J, "prop_arcade_02"_J};
    constexpr uint32_t CABINET_MODEL = "sum_prop_arcade_qub3d_01a"_J;
    constexpr float HIDE_RADIUS = 0.5f;
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr int STOP_TIMEOUT_MS = 3000;
    constexpr int SNAPSHOT_MS = 5000;

    struct
    {
        bool Found = false;
        uint32_t Model = 0;
        Vector3 DummyCoords{};
        Vector3 CabinetCoords{};
        float Heading = 0.0f;
    } g_Machine;

    struct
    {
        int ThreadId = 0;
        int StartTime = 0;
        bool LayoutChecked = false;
        bool SnapshotLogged = false;
        bool DummyHidden = false;
        int State = -1;
        Object Cabinet = 0;
        Object Screen = 0;
    } g_Manager;

    bool g_WaitForPlayerToLeave = false; // after a failure, don't retry until the player has left
    bool g_Disabled = false;             // this game build isn't the one the variables are for
    int g_NextSearchTime = 0;

    float DistanceFromPlayer(const Vector3& coords)
    {
        const auto position = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        return MISC::GET_DISTANCE_BETWEEN_COORDS(position.x, position.y, position.z, coords.x, coords.y, coords.z, TRUE);
    }

    UINT64* CurrentPropertyGlobal()
    {
        const auto& gpbd = g_ScriptData.Glb.Gpbd;
        return getGlobalPtr(gpbd.Index + 1 + gpbd.SimpleInteriorData + gpbd.CurSimpleInterior); // player 0
    }

    // Picks the decorative machine closest to the middle of the pier group.
    void FindMachine()
    {
        float best = 0.0f;
        Object machine = 0;
        uint32_t model = 0;

        for (auto candidate : DUMMY_MODELS)
        {
            const Object object = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(PIER.x, PIER.y, PIER.z, SEARCH_RADIUS, candidate, FALSE, FALSE, FALSE);
            if (!ENTITY::DOES_ENTITY_EXIST(object))
                continue;

            const auto coords = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            const float distance = MISC::GET_DISTANCE_BETWEEN_COORDS(PIER.x, PIER.y, PIER.z, coords.x, coords.y, coords.z, TRUE);
            if (!machine || distance < best)
            {
                machine = object;
                model = candidate;
                best = distance;
            }
        }

        if (!machine)
            return;

        const int requested = MISC::GET_GAME_TIMER();
        while (!STREAMING::HAS_MODEL_LOADED(CABINET_MODEL))
        {
            if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
            {
                LOG("The cabinet model did not load.");
                return;
            }
            STREAMING::REQUEST_MODEL(CABINET_MODEL);
            WAIT(0);
        }

        if (!ENTITY::DOES_ENTITY_EXIST(machine))
            return;

        g_Machine.Model = model;
        g_Machine.DummyCoords = ENTITY::GET_ENTITY_COORDS(machine, FALSE);
        g_Machine.Heading = ENTITY::GET_ENTITY_HEADING(machine);

        // The two models may not have their origin at the same height, so line up their bases.
        Vector3 dummyMin{}, dummyMax{}, cabinetMin{}, cabinetMax{};
        MISC::GET_MODEL_DIMENSIONS(model, &dummyMin, &dummyMax);
        MISC::GET_MODEL_DIMENSIONS(CABINET_MODEL, &cabinetMin, &cabinetMax);
        g_Machine.CabinetCoords = g_Machine.DummyCoords;
        g_Machine.CabinetCoords.z += dummyMin.z - cabinetMin.z;
        STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(CABINET_MODEL);
        g_Machine.Found = true;

        const auto& coords = g_Machine.DummyCoords;
        LOGF("Chose the pier machine at %.3f, %.3f, %.3f, heading %.1f, model %s.", coords.x, coords.y, coords.z, g_Machine.Heading, model == DUMMY_MODELS[0] ? "prop_arcade_01" : "prop_arcade_02");
        LOGF("Machine size: x %.2f to %.2f, y %.2f to %.2f, z %.2f to %.2f.", dummyMin.x, dummyMax.x, dummyMin.y, dummyMax.y, dummyMin.z, dummyMax.z);
        LOGF("Cabinet size: x %.2f to %.2f, y %.2f to %.2f, z %.2f to %.2f.", cabinetMin.x, cabinetMax.x, cabinetMin.y, cabinetMax.y, cabinetMin.z, cabinetMax.z);
    }

    void RestoreMachine()
    {
        if (g_Manager.Cabinet && ENTITY::DOES_ENTITY_EXIST(g_Manager.Cabinet) && ENTITY::GET_ENTITY_MODEL(g_Manager.Cabinet) == CABINET_MODEL)
        {
            LOG("The cabinet was left behind, deleting it.");
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_Manager.Cabinet, TRUE, TRUE);
            OBJECT::DELETE_OBJECT(&g_Manager.Cabinet);
        }

        if (g_Manager.DummyHidden)
        {
            const auto& coords = g_Machine.DummyCoords;
            ENTITY::REMOVE_MODEL_HIDE(coords.x, coords.y, coords.z, HIDE_RADIUS, g_Machine.Model, FALSE);
        }

        g_Manager = {};
    }

    void StopManager(const char* reason)
    {
        LOGF("Stopping the cabinet manager: %s.", reason);

        // The same request to quit that the arcade uses.
        *getGlobalPtr(g_ScriptData.Glb.AcmData) |= 1;

        const int requested = MISC::GET_GAME_TIMER();
        while (SCRIPT::IS_THREAD_ACTIVE(g_Manager.ThreadId) && MISC::GET_GAME_TIMER() - requested < STOP_TIMEOUT_MS)
            WAIT(0);

        if (SCRIPT::IS_THREAD_ACTIVE(g_Manager.ThreadId))
        {
            LOG("The cabinet manager did not quit, terminating it.");
            SCRIPT::TERMINATE_THREAD(g_Manager.ThreadId);
        }
        else
        {
            LOGF("The cabinet manager quit after %d ms.", MISC::GET_GAME_TIMER() - requested);
        }

        *getGlobalPtr(g_ScriptData.Glb.AcmData) &= ~1ull;
        RestoreMachine();
    }

    void StartManager()
    {
        if (SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(CAB_MANAGER) > 0)
        {
            LOG("A cabinet manager is already running, not starting another.");
            g_WaitForPlayerToLeave = true;
            return;
        }

        const int requested = MISC::GET_GAME_TIMER();
        while (!SCRIPT::HAS_SCRIPT_WITH_NAME_HASH_LOADED(CAB_MANAGER))
        {
            if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
            {
                LOG("The cabinet manager did not load.");
                g_WaitForPlayerToLeave = true;
                return;
            }
            SCRIPT::REQUEST_SCRIPT_WITH_NAME_HASH(CAB_MANAGER);
            WAIT(0);
        }

        LOGF("Starting the cabinet manager. Current property was %d.", static_cast<int>(*CurrentPropertyGlobal()));
        *CurrentPropertyGlobal() = -1; // outside any property
        *getGlobalPtr(g_ScriptData.Glb.AcmData) &= ~1ull;

        int64_t args[ARG_COUNT]{};
        args[ARG_INSTANCE] = 128;
        args[ARG_VARIANTS] = NUM_SLOTS;
        args[ARG_TYPES] = NUM_SLOTS;
        for (int i = 0; i < NUM_SLOTS; i++)
            args[ARG_TYPES + 1 + i] = -1;
        args[ARG_TYPES + 1] = CAB_TYPE_QUB3D;
        args[ARG_PROPERTY_TYPE] = 0; // arcade

        g_Manager = {};
        g_Manager.ThreadId = BUILTIN::START_NEW_SCRIPT_WITH_NAME_HASH_AND_ARGS(CAB_MANAGER, reinterpret_cast<Any*>(&args[0]), ARG_COUNT, CAB_MANAGER_STACK_SIZE);
        g_Manager.StartTime = MISC::GET_GAME_TIMER();
        SCRIPT::SET_SCRIPT_WITH_NAME_HASH_AS_NO_LONGER_NEEDED(CAB_MANAGER);

        if (!g_Manager.ThreadId)
        {
            LOG("Could not start the cabinet manager.");
            g_WaitForPlayerToLeave = true;
            return;
        }

        LOGF("Cabinet manager started, thread %d.", g_Manager.ThreadId);
    }

    void UpdateManager()
    {
        if (!SCRIPT::IS_THREAD_ACTIVE(g_Manager.ThreadId))
        {
            LOGF("The cabinet manager ended on its own after %d ms, last state %d.", MISC::GET_GAME_TIMER() - g_Manager.StartTime, g_Manager.State);
            RestoreMachine();
            g_WaitForPlayerToLeave = true;
            return;
        }

        *CurrentPropertyGlobal() = -1;

        auto thread = rage::scrThread::GetThread(CAB_MANAGER);
        auto program = thread ? rage::scrProgram::GetProgram(*thread->Context()->ProgramHash()) : nullptr;
        auto stack = thread ? thread->Stack() : nullptr;
        if (!program || !stack)
            return;

        if (!g_Manager.LayoutChecked)
        {
            const bool fits = program->m_StaticCount > STC_CABS + CABS_PROPERTY_TYPE;
            if (!fits || stack[STC_CABS].Int != NUM_SLOTS || stack[STC_CABS + CABS_HEADINGS].Int != NUM_SLOTS || stack[STC_CABS + CABS_COORDS].Int != NUM_SLOTS ||
                stack[STC_CABS + CABS_TYPES].Int != NUM_SLOTS || stack[STC_CABS + CABS_OBJECTS].Int != NUM_SLOTS)
            {
                LOGF("The cabinet manager's variables are not where expected (%u statics). Street machines are turned off.", program->m_StaticCount);
                g_Disabled = true;
                StopManager("unexpected variables");
                return;
            }

            g_Manager.LayoutChecked = true;
            LOG("The cabinet manager's variables are where expected.");
        }

        auto cabs = &stack[STC_CABS];
        cabs[CABS_COORDS + 1].Float = g_Machine.CabinetCoords.x;
        cabs[CABS_COORDS + 2].Float = g_Machine.CabinetCoords.y;
        cabs[CABS_COORDS + 3].Float = g_Machine.CabinetCoords.z;
        cabs[CABS_HEADINGS + 1].Float = g_Machine.Heading;

        const int state = cabs[CABS_STATE].Int;
        if (state != g_Manager.State)
        {
            LOGF("Cabinet manager state %d.", state);
            g_Manager.State = state;
        }

        const Object cabinet = cabs[CABS_OBJECTS + 1].Int;
        if (cabinet != g_Manager.Cabinet)
        {
            g_Manager.Cabinet = cabinet;
            if (ENTITY::DOES_ENTITY_EXIST(cabinet))
            {
                const auto coords = ENTITY::GET_ENTITY_COORDS(cabinet, FALSE);
                LOGF("Cabinet created (object %d) at %.3f, %.3f, %.3f, heading %.1f.", cabinet, coords.x, coords.y, coords.z, ENTITY::GET_ENTITY_HEADING(cabinet));
            }
            else
            {
                LOGF("Cabinet object is now %d.", cabinet);
            }
        }

        const Object screen = cabs[CABS_SCREENS + 2].Int;
        if (screen != g_Manager.Screen)
        {
            LOGF("Cabinet screen object is now %d.", screen);
            g_Manager.Screen = screen;
        }

        // Only hide the decorative machine once there is a cabinet to take its place.
        if (!g_Manager.DummyHidden && ENTITY::DOES_ENTITY_EXIST(cabinet))
        {
            const auto& coords = g_Machine.DummyCoords;
            ENTITY::CREATE_MODEL_HIDE(coords.x, coords.y, coords.z, HIDE_RADIUS, g_Machine.Model, TRUE);
            g_Manager.DummyHidden = true;
            LOG("Hid the decorative machine.");
        }

        if (!g_Manager.SnapshotLogged && MISC::GET_GAME_TIMER() - g_Manager.StartTime >= SNAPSHOT_MS)
        {
            g_Manager.SnapshotLogged = true;
            LOGF("After %d ms: state %d, host state %d, %d slots, current slot %d, property type %d, slot 0 type %d, object %d.", SNAPSHOT_MS, state, stack[STC_HOST_STATE].Int,
                cabs[CABS_SLOT_COUNT].Int, cabs[CABS_CURRENT_SLOT].Int, cabs[CABS_PROPERTY_TYPE].Int, cabs[CABS_TYPES + 1].Int, cabinet);
        }
    }
}

void UpdateStreetMachines(bool arcadeIdle)
{
    if (g_IsEnhanced || g_Disabled)
        return;

    if (!arcadeIdle)
    {
        if (g_Manager.ThreadId)
            StopManager("an arcade is being used");
        return;
    }

    if (!g_Machine.Found)
    {
        if (MISC::GET_GAME_TIMER() >= g_NextSearchTime && DistanceFromPlayer(PIER) < SEARCH_DISTANCE)
        {
            g_NextSearchTime = MISC::GET_GAME_TIMER() + 1000;
            FindMachine();
        }
        return;
    }

    const float distance = DistanceFromPlayer(g_Machine.DummyCoords);

    if (g_Manager.ThreadId)
    {
        if (distance > STOP_DISTANCE)
            StopManager("the player left");
        else
            UpdateManager();
        return;
    }

    if (distance > STOP_DISTANCE)
        g_WaitForPlayerToLeave = false;
    else if (distance < START_DISTANCE && !g_WaitForPlayerToLeave)
        StartManager();
}
