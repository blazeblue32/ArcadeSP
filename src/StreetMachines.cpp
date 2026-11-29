// Replaces the decorative arcade machines out in the world with working cabinets.
//
// The cabinets are run by the game's own arcade cabinet manager, am_mp_arc_cab_manager, which ArcadeSP
// also uses inside the arcades. It is started near a group of machines with one cabinet per machine.
// The manager only knows machine positions inside properties, so while it runs out here its position
// lookup is replaced, in memory, with one that reads the positions this file writes into its variables.

#include "StreetMachines.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>
#include <algorithm>
#include <cstring>

namespace
{
    struct Game
    {
        int Type; // the manager's number for it
        uint32_t Cabinet;
        uint32_t Script;
        const char* Name;
    };

    constexpr Game QUB3D = {15, "sum_prop_arcade_qub3d_01a"_J, "puzzle"_J, "QUB3D"};
    constexpr Game SPACE_MONKEY = {0, "ch_prop_arcade_space_01a"_J, "ggsm_arcade"_J, "Space Monkey 3"};
    constexpr Game WIZARDS_RUIN = {2, "ch_prop_arcade_wizard_01a"_J, "wizard_arcade"_J, "The Wizard's Ruin"};
    constexpr Game INVADE_AND_PERSUADE = {9, "ch_prop_arcade_invade_01a"_J, "scroll_arcade_cabinet"_J, "Invade and Persuade II"};
    constexpr Game DEFENDER_OF_THE_FAITH = {6, "ch_prop_arcade_degenatron_01a"_J, "degenatron_games"_J, "Defender of the Faith"};
    constexpr Game MONKEYS_PARADISE = {7, "ch_prop_arcade_monkey_01a"_J, "degenatron_games"_J, "Monkey's Paradise"};
    constexpr Game PENETRATOR = {8, "ch_prop_arcade_penetrator_01a"_J, "degenatron_games"_J, "Penetrator"};

    constexpr uint32_t DUMMY_1 = "prop_arcade_01"_J;
    constexpr uint32_t DUMMY_2 = "prop_arcade_02"_J;

    // A decorative machine in the map, and the game its replacement always runs.
    struct Machine
    {
        Vector3 Coords; // from the map files
        float Heading;  // outdoor machines only
        uint32_t Dummy;
        bool Indoor; // placed as part of an interior, so read from the loaded machine itself
        const Game* Plays;
        const char* Place;
    };

    constexpr Machine MACHINES[] = {
        {{-1669.289f, -1054.267f, 13.094f}, 230.0f, DUMMY_1, false, &QUB3D, "Del Perro Pier 1"},
        {{-1667.477f, -1051.118f, 12.158f}, 50.0f, DUMMY_2, false, &SPACE_MONKEY, "Del Perro Pier 2"},
        {{-1687.841f, -1074.077f, 13.094f}, 230.0f, DUMMY_1, false, &WIZARDS_RUIN, "Del Perro Pier 3"},
        {{-1646.172f, -1078.022f, 13.094f}, 50.0f, DUMMY_1, false, &INVADE_AND_PERSUADE, "Del Perro Pier 4"},
        {{-2194.468f, 4288.353f, 49.105f}, 240.0f, DUMMY_1, false, &DEFENDER_OF_THE_FAITH, "North coast"},
        {{-571.272f, 287.640f, 79.112f}, 0.0f, DUMMY_1, true, &MONKEYS_PARADISE, "Tequi-la-la"},
        {{-1072.582f, -242.933f, 43.958f}, 0.0f, DUMMY_1, true, &PENETRATOR, "Lifeinvader 1"},
        {{-1073.395f, -242.510f, 43.958f}, 0.0f, DUMMY_1, true, &QUB3D, "Lifeinvader 2"}
    };
    constexpr int NUM_MACHINES = static_cast<int>(std::size(MACHINES));

    constexpr uint32_t CAB_MANAGER = "am_mp_arc_cab_manager"_J;
    constexpr int CAB_MANAGER_STACK_SIZE = 8344;

    // The manager's settings, in the order am_mp_arcade passes them. Arrays start with their size.
    constexpr int ARG_COUNT = 87;
    constexpr int ARG_INSTANCE = 0;
    constexpr int ARG_VARIANTS = 1;
    constexpr int ARG_TYPES = 44;
    constexpr int ARG_PROPERTY_TYPE = 86;
    constexpr int NUM_SLOTS = 41;

    // The manager's static variables on Legacy 1.0.3889.0. Checked before anything is written.
    constexpr int STC_CABS = 1336;
    constexpr int CABS_HEADINGS = 157;
    constexpr int CABS_COORDS = 199;
    constexpr int CABS_STATE = 356;
    constexpr int CABS_TYPES = 357;
    constexpr int CABS_OBJECTS = 748;
    constexpr int CABS_PROPERTY_TYPE = 1535;

    // Where the player's "standing at slot N" value is, within the player's block of Gpbd. Build 3889.
    constexpr int GPBD_NEAR_SLOT = 441 + 1;

    // The start of the manager's position lookup: (property type, slot, cabinet type, out coords, out heading, flag).
    constexpr const char* LOOKUP_PATTERN = "2D 06 09 00 00 2C ? ? ? 5D ? ? ? 39 08 38 08 70 57 ? ? 2E 06 00 38 00 65 08";
    constexpr int LOOKUP_BODY = 5; // after the function's ENTER instruction

    constexpr uint8_t Low(int value) { return static_cast<uint8_t>(value & 0xFF); }
    constexpr uint8_t High(int value) { return static_cast<uint8_t>((value >> 8) & 0xFF); }
    constexpr int STC_COORDS = STC_CABS + CABS_COORDS;
    constexpr int STC_HEADINGS = STC_CABS + CABS_HEADINGS;

    // Replacement body: if 0 <= slot < 41, copy that slot's position and heading from the manager's
    // variables to the two outputs. Otherwise leave them alone, as the original does for unknown slots.
    constexpr uint8_t LOOKUP_REPLACEMENT[] = {
        0x38, 0x01, 0x71, 0x0B, 0x56, 0x1F, 0x00,             // slot >= 0, else jump to the end
        0x38, 0x01, 0x25, NUM_SLOTS, 0x0C, 0x56, 0x17, 0x00,  // slot < 41, else jump to the end
        0x74, 0x38, 0x01, 0x4F, Low(STC_COORDS), High(STC_COORDS), 0x34, 0x03, 0x32, // read coords[slot]
        0x74, 0x38, 0x03, 0x33,                                                      // write them out
        0x38, 0x01, 0x4F, Low(STC_HEADINGS), High(STC_HEADINGS), 0x35, 0x01,         // read headings[slot]
        0x38, 0x04, 0x30,                                                            // write it out
        0x2E, 0x06, 0x00                                                             // return
    };

    constexpr float START_DISTANCE = 40.0f;
    constexpr float STOP_DISTANCE = 80.0f;
    constexpr float GROUP_RADIUS = 100.0f; // machines this close to each other share one manager
    constexpr float MATCH_RADIUS = 0.45f;  // machines can be under 1 m apart
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr int STOP_TIMEOUT_MS = 3000;
    constexpr int SNAPSHOT_MS = 5000;
    constexpr int SEARCH_INTERVAL_MS = 500;

    // One cabinet of the running manager.
    struct Slot
    {
        const Machine* Info = nullptr;
        bool Located = false;
        Vector3 DummyCoords{};
        Vector3 CabinetCoords{};
        float Heading = 0.0f;
        Interior InteriorId = 0;
        Hash Room = 0;
        Object Cabinet = 0;
        bool DummyHidden = false;
        bool GameRunning = false;
    };

    std::vector<Slot> g_Slots; // the group of machines near the player, in manager slot order

    struct
    {
        int ThreadId = 0;
        int StartTime = 0;
        bool SnapshotLogged = false;
        int State = -1;
        int NearSlot = -1;
        bool PlayerHidden = false;
    } g_Manager;

    struct
    {
        bool Applied = false;
        uint32_t Address = 0;
        uint8_t Original[sizeof(LOOKUP_REPLACEMENT)]{};
    } g_Patch;

    Blip g_MachineBlips[NUM_MACHINES]{};
    bool g_WaitForPlayerToLeave = false; // after a failure, don't retry until the player has left
    bool g_Disabled = false;             // this game build isn't the one the offsets are for
    int g_NextSearchTime = 0;

    float Distance(const Vector3& a, const Vector3& b)
    {
        return MISC::GET_DISTANCE_BETWEEN_COORDS(a.x, a.y, a.z, b.x, b.y, b.z, TRUE);
    }

    float DistanceFromPlayer(const Vector3& coords)
    {
        return Distance(ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE), coords);
    }

    float DistanceFromGroup()
    {
        float nearest = 100000.0f;
        for (const auto& slot : g_Slots)
            nearest = std::min(nearest, DistanceFromPlayer(slot.Info->Coords));

        return nearest;
    }

    UINT64* PlayerGpbd(int offset)
    {
        return getGlobalPtr(g_ScriptData.Glb.Gpbd.Index + 1 + offset); // player 0
    }

    UINT64* CurrentPropertyGlobal()
    {
        return PlayerGpbd(g_ScriptData.Glb.Gpbd.SimpleInteriorData + g_ScriptData.Glb.Gpbd.CurSimpleInterior);
    }

    // Temporary: a map marker on every replaced machine, so they can be found for testing.
    void UpdateMachineBlips()
    {
        for (int i = 0; i < NUM_MACHINES; i++)
        {
            auto& blip = g_MachineBlips[i];
            if (HUD::DOES_BLIP_EXIST(blip))
                continue;

            const auto& coords = MACHINES[i].Coords;
            blip = HUD::ADD_BLIP_FOR_COORD(coords.x, coords.y, coords.z);
            HUD::SET_BLIP_SPRITE(blip, 1);
            HUD::SET_BLIP_COLOUR(blip, 2);
            HUD::SET_BLIP_SCALE(blip, 0.8f);
            HUD::SET_BLIP_AS_SHORT_RANGE(blip, FALSE);
            HUD::BEGIN_TEXT_COMMAND_SET_BLIP_NAME("STRING");
            HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(MACHINES[i].Plays->Name);
            HUD::END_TEXT_COMMAND_SET_BLIP_NAME(blip);
        }
    }

    // Chooses the machine nearest the player and the others around it.
    void SelectGroup()
    {
        const Machine* nearest = nullptr;
        float best = START_DISTANCE;
        for (const auto& machine : MACHINES)
        {
            const float distance = DistanceFromPlayer(machine.Coords);
            if (distance < best)
            {
                nearest = &machine;
                best = distance;
            }
        }

        if (!nearest)
            return;

        for (const auto& machine : MACHINES)
        {
            if (Distance(machine.Coords, nearest->Coords) > GROUP_RADIUS)
                continue;

            Slot slot;
            slot.Info = &machine;
            if (!machine.Indoor)
            {
                slot.Located = true;
                slot.DummyCoords = machine.Coords;
                slot.Heading = machine.Heading;
            }
            g_Slots.push_back(slot);
        }

        LOGF("Near %s: %d machine(s) in this group.", nearest->Place, static_cast<int>(g_Slots.size()));
    }

    // Indoor machines only exist once their interior has loaded.
    bool LocateIndoorMachines()
    {
        bool all = true;
        for (auto& slot : g_Slots)
        {
            if (slot.Located)
                continue;

            const auto& coords = slot.Info->Coords;
            const Object dummy = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(coords.x, coords.y, coords.z, MATCH_RADIUS, slot.Info->Dummy, FALSE, FALSE, FALSE);
            if (!ENTITY::DOES_ENTITY_EXIST(dummy))
            {
                all = false;
                continue;
            }

            slot.Located = true;
            slot.DummyCoords = ENTITY::GET_ENTITY_COORDS(dummy, FALSE);
            slot.Heading = ENTITY::GET_ENTITY_HEADING(dummy);
            slot.InteriorId = INTERIOR::GET_INTERIOR_FROM_ENTITY(dummy);
            slot.Room = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(dummy);
            LOGF("%s: found the indoor machine at %.3f, %.3f, %.3f, heading %.1f, interior %d, room 0x%08X.", slot.Info->Place, slot.DummyCoords.x, slot.DummyCoords.y, slot.DummyCoords.z,
                slot.Heading, slot.InteriorId, slot.Room);
        }

        return all;
    }

    bool LoadModel(uint32_t model)
    {
        const int requested = MISC::GET_GAME_TIMER();
        while (!STREAMING::HAS_MODEL_LOADED(model))
        {
            if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
                return false;

            STREAMING::REQUEST_MODEL(model);
            WAIT(0);
        }

        return true;
    }

    // The two models may not have their origin at the same height, so line up their bases.
    bool PositionCabinets()
    {
        for (auto& slot : g_Slots)
        {
            const uint32_t dummy = slot.Info->Dummy;
            const uint32_t cabinet = slot.Info->Plays->Cabinet;
            if (!LoadModel(dummy) || !LoadModel(cabinet))
            {
                LOGF("%s: a model did not load.", slot.Info->Place);
                return false;
            }

            Vector3 dummyMin{}, dummyMax{}, cabinetMin{}, cabinetMax{};
            MISC::GET_MODEL_DIMENSIONS(dummy, &dummyMin, &dummyMax);
            MISC::GET_MODEL_DIMENSIONS(cabinet, &cabinetMin, &cabinetMax);
            slot.CabinetCoords = slot.DummyCoords;
            slot.CabinetCoords.z += dummyMin.z - cabinetMin.z;
            STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(dummy);
            STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(cabinet);
        }

        return true;
    }

    bool PatchLookup()
    {
        auto program = rage::scrProgram::GetProgram(CAB_MANAGER);
        if (!program)
            return false;

        const auto function = program->ScanPattern(LOOKUP_PATTERN);
        if (!function.has_value())
            return false;

        // Instructions must not cross one of the program's 16 KB code blocks.
        const uint32_t address = function.value() + LOOKUP_BODY;
        if ((address & 0x3FFF) + sizeof(LOOKUP_REPLACEMENT) > 0x4000 || address + sizeof(LOOKUP_REPLACEMENT) > program->m_CodeSize)
            return false;

        auto code = program->GetCode(address);
        std::memcpy(g_Patch.Original, code, sizeof(LOOKUP_REPLACEMENT));
        std::memcpy(code, LOOKUP_REPLACEMENT, sizeof(LOOKUP_REPLACEMENT));
        g_Patch.Address = address;
        g_Patch.Applied = true;

        LOGF("Replaced the manager's position lookup at 0x%X.", function.value());
        return true;
    }

    // The arcades need the original lookup, so put it back whenever our manager stops.
    void RestoreLookup()
    {
        if (!g_Patch.Applied)
            return;

        g_Patch.Applied = false;

        auto program = rage::scrProgram::GetProgram(CAB_MANAGER);
        auto code = program ? program->GetCode(g_Patch.Address) : nullptr;
        if (!code || std::memcmp(code, LOOKUP_REPLACEMENT, sizeof(LOOKUP_REPLACEMENT)) != 0)
        {
            LOG("The manager was unloaded, so its position lookup needs no restoring.");
            return;
        }

        std::memcpy(code, g_Patch.Original, sizeof(LOOKUP_REPLACEMENT));
        LOG("Restored the manager's position lookup.");
    }

    // Returns the manager's variables, or nullptr if they can't be reached.
    rage::scrValue* ManagerStatics()
    {
        auto thread = rage::scrThread::GetThread(CAB_MANAGER);
        auto program = thread ? rage::scrProgram::GetProgram(*thread->Context()->ProgramHash()) : nullptr;
        if (!program || program->m_StaticCount <= STC_CABS + CABS_PROPERTY_TYPE)
            return nullptr;

        return thread->Stack();
    }

    bool LayoutMatches(const rage::scrValue* statics)
    {
        for (int offset : {0, CABS_HEADINGS, CABS_COORDS, CABS_TYPES, CABS_OBJECTS})
        {
            if (statics[STC_CABS + offset].Int != NUM_SLOTS)
                return false;
        }

        return true;
    }

    void WritePositions(rage::scrValue* statics)
    {
        auto cabs = &statics[STC_CABS];
        for (int i = 0; i < static_cast<int>(g_Slots.size()); i++)
        {
            auto coords = &cabs[CABS_COORDS + 1 + (i * 3)];
            coords[0].Float = g_Slots[i].CabinetCoords.x;
            coords[1].Float = g_Slots[i].CabinetCoords.y;
            coords[2].Float = g_Slots[i].CabinetCoords.z;
            cabs[CABS_HEADINGS + 1 + i].Float = g_Slots[i].Heading;
        }
    }

    // Removes everything this file added to the world and the game, once the manager has gone.
    void CleanUpGroup()
    {
        if (g_Manager.PlayerHidden)
            ENTITY::SET_ENTITY_VISIBLE(PLAYER::PLAYER_PED_ID(), TRUE, FALSE);

        for (auto& slot : g_Slots)
        {
            if (slot.Cabinet && ENTITY::DOES_ENTITY_EXIST(slot.Cabinet) && ENTITY::GET_ENTITY_MODEL(slot.Cabinet) == slot.Info->Plays->Cabinet)
            {
                LOGF("%s: the cabinet was left behind, deleting it.", slot.Info->Place);
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(slot.Cabinet, TRUE, TRUE);
                OBJECT::DELETE_OBJECT(&slot.Cabinet);
            }

            if (slot.DummyHidden)
                ENTITY::REMOVE_MODEL_HIDE(slot.DummyCoords.x, slot.DummyCoords.y, slot.DummyCoords.z, MATCH_RADIUS, slot.Info->Dummy, FALSE);
        }

        RestoreLookup();
        g_Slots.clear();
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
        CleanUpGroup();
    }

    void FailGroup(const char* reason)
    {
        LOG(reason);
        CleanUpGroup();
        g_WaitForPlayerToLeave = true;
    }

    void StartManager()
    {
        if (SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(CAB_MANAGER) > 0)
            return FailGroup("A cabinet manager is already running, not starting another.");

        if (!PositionCabinets())
            return FailGroup("Could not prepare the cabinets.");

        const int requested = MISC::GET_GAME_TIMER();
        while (!SCRIPT::HAS_SCRIPT_WITH_NAME_HASH_LOADED(CAB_MANAGER))
        {
            if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
                return FailGroup("The cabinet manager did not load.");

            SCRIPT::REQUEST_SCRIPT_WITH_NAME_HASH(CAB_MANAGER);
            WAIT(0);
        }

        if (!PatchLookup())
        {
            g_Disabled = true;
            SCRIPT::SET_SCRIPT_WITH_NAME_HASH_AS_NO_LONGER_NEEDED(CAB_MANAGER);
            return FailGroup("Could not find the manager's position lookup. Street machines are turned off.");
        }

        *CurrentPropertyGlobal() = -1; // outside any property
        *getGlobalPtr(g_ScriptData.Glb.AcmData) &= ~1ull;

        int64_t args[ARG_COUNT]{};
        args[ARG_INSTANCE] = 128;
        args[ARG_VARIANTS] = NUM_SLOTS;
        args[ARG_TYPES] = NUM_SLOTS;
        for (int i = 0; i < NUM_SLOTS; i++)
            args[ARG_TYPES + 1 + i] = i < static_cast<int>(g_Slots.size()) ? g_Slots[i].Info->Plays->Type : -1;
        args[ARG_PROPERTY_TYPE] = 0; // arcade

        g_Manager = {};
        g_Manager.ThreadId = BUILTIN::START_NEW_SCRIPT_WITH_NAME_HASH_AND_ARGS(CAB_MANAGER, reinterpret_cast<Any*>(&args[0]), ARG_COUNT, CAB_MANAGER_STACK_SIZE);
        g_Manager.StartTime = MISC::GET_GAME_TIMER();
        SCRIPT::SET_SCRIPT_WITH_NAME_HASH_AS_NO_LONGER_NEEDED(CAB_MANAGER);

        if (!g_Manager.ThreadId)
            return FailGroup("Could not start the cabinet manager.");

        auto statics = ManagerStatics();
        if (!statics || !LayoutMatches(statics))
        {
            g_Disabled = true;
            StopManager("its variables are not where expected, street machines are turned off");
            return;
        }

        WritePositions(statics);
        LOGF("Cabinet manager started, thread %d.", g_Manager.ThreadId);
    }

    void LogGames()
    {
        for (auto& slot : g_Slots)
        {
            const bool running = SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(slot.Info->Plays->Script) > 0;
            if (running == slot.GameRunning)
                continue;

            LOGF("%s: the %s game script %s.", slot.Info->Place, slot.Info->Plays->Name, running ? "started" : "ended");
            slot.GameRunning = running;
        }
    }

    void UpdateManager()
    {
        if (!SCRIPT::IS_THREAD_ACTIVE(g_Manager.ThreadId))
        {
            LOGF("The cabinet manager ended on its own after %d ms, last state %d.", MISC::GET_GAME_TIMER() - g_Manager.StartTime, g_Manager.State);
            CleanUpGroup();
            g_WaitForPlayerToLeave = true;
            return;
        }

        *CurrentPropertyGlobal() = -1;

        auto statics = ManagerStatics();
        if (!statics)
            return;

        WritePositions(statics);
        auto cabs = &statics[STC_CABS];

        const int state = cabs[CABS_STATE].Int;
        if (state != g_Manager.State)
        {
            LOGF("Cabinet manager state %d.", state);
            g_Manager.State = state;
        }

        for (int i = 0; i < static_cast<int>(g_Slots.size()); i++)
        {
            auto& slot = g_Slots[i];
            const Object cabinet = cabs[CABS_OBJECTS + 1 + i].Int;
            if (cabinet == slot.Cabinet)
                continue;

            slot.Cabinet = cabinet;
            if (!ENTITY::DOES_ENTITY_EXIST(cabinet))
            {
                LOGF("%s: cabinet object is now %d.", slot.Info->Place, cabinet);
                continue;
            }

            if (slot.InteriorId)
                INTERIOR::FORCE_ROOM_FOR_ENTITY(cabinet, slot.InteriorId, slot.Room);

            // Only hide the decorative machine once there is a cabinet to take its place.
            if (!slot.DummyHidden)
            {
                ENTITY::CREATE_MODEL_HIDE(slot.DummyCoords.x, slot.DummyCoords.y, slot.DummyCoords.z, MATCH_RADIUS, slot.Info->Dummy, TRUE);
                slot.DummyHidden = true;
            }

            const auto coords = ENTITY::GET_ENTITY_COORDS(cabinet, FALSE);
            LOGF("%s: %s cabinet created (slot %d) at %.3f, %.3f, %.3f, heading %.1f; old machine hidden.", slot.Info->Place, slot.Info->Plays->Name, i, coords.x, coords.y, coords.z,
                ENTITY::GET_ENTITY_HEADING(cabinet));
        }

        const int nearSlot = static_cast<int>(*PlayerGpbd(GPBD_NEAR_SLOT));
        if (nearSlot != g_Manager.NearSlot)
        {
            if (nearSlot >= 0 && nearSlot < static_cast<int>(g_Slots.size()))
                LOGF("The manager has the player at %s (%s).", g_Slots[nearSlot].Info->Place, g_Slots[nearSlot].Info->Plays->Name);
            else
                LOGF("The manager's player slot is now %d.", nearSlot);
            g_Manager.NearSlot = nearSlot;
        }

        LogGames();

        // As inside the arcades: the manager asks for the player to be hidden during some games, and the
        // way it does that doesn't work in single player.
        const bool hidePlayer = (*getGlobalPtr(g_ScriptData.Glb.AcmData) & (1 << 1)) != 0;
        if (hidePlayer || g_Manager.PlayerHidden)
            ENTITY::SET_ENTITY_VISIBLE(PLAYER::PLAYER_PED_ID(), !hidePlayer, FALSE);
        if (hidePlayer != g_Manager.PlayerHidden)
        {
            LOGF("Player %s.", hidePlayer ? "hidden" : "shown again");
            g_Manager.PlayerHidden = hidePlayer;
        }

        if (!g_Manager.SnapshotLogged && MISC::GET_GAME_TIMER() - g_Manager.StartTime >= SNAPSHOT_MS)
        {
            g_Manager.SnapshotLogged = true;
            for (const auto& slot : g_Slots)
            {
                const bool exists = ENTITY::DOES_ENTITY_EXIST(slot.Cabinet);
                LOGF("After %d ms, %s: cabinet %d, exists %d, visible %d, %.1f m from the player.", SNAPSHOT_MS, slot.Info->Place, slot.Cabinet, exists,
                    exists && ENTITY::IS_ENTITY_VISIBLE(slot.Cabinet), DistanceFromPlayer(slot.Info->Coords));
            }
        }
    }
}

void UpdateStreetMachines(bool arcadeIdle)
{
    if (g_IsEnhanced || g_Disabled)
        return;

    UpdateMachineBlips();

    if (!arcadeIdle)
    {
        if (g_Manager.ThreadId)
            StopManager("an arcade is being used");
        g_Slots.clear();
        return;
    }

    if (g_Manager.ThreadId)
    {
        if (DistanceFromGroup() > STOP_DISTANCE)
            StopManager("the player left");
        else
            UpdateManager();
        return;
    }

    if (MISC::GET_GAME_TIMER() < g_NextSearchTime)
        return;
    g_NextSearchTime = MISC::GET_GAME_TIMER() + SEARCH_INTERVAL_MS;

    if (g_WaitForPlayerToLeave)
    {
        for (const auto& machine : MACHINES)
        {
            if (DistanceFromPlayer(machine.Coords) <= STOP_DISTANCE)
                return;
        }
        g_WaitForPlayerToLeave = false;
    }

    if (!g_Slots.empty() && DistanceFromGroup() > STOP_DISTANCE)
        g_Slots.clear();

    if (g_Slots.empty())
        SelectGroup();

    if (!g_Slots.empty() && DistanceFromGroup() < START_DISTANCE && LocateIndoorMachines())
        StartManager();
}
