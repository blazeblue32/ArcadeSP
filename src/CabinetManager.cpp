#include "CabinetManager.hpp"
#include "CabinetModel.hpp"
#include "CabinetUpkeep.hpp"
#include "GameGlobals.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>
#include <algorithm>
#include <cstring>

namespace
{
    constexpr uint32_t CAB_MANAGER = "am_mp_arc_cab_manager"_J;
    constexpr const char* CAB_MANAGER_NAME = "am_mp_arc_cab_manager";
    constexpr int CAB_MANAGER_STACK_SIZE = 8344;

    // The manager's settings, in the order am_mp_arcade passes them. Arrays start with their size.
    constexpr int ARG_COUNT = 87;
    constexpr int ARG_INSTANCE = 0;
    constexpr int ARG_VARIANTS = 1;
    constexpr int ARG_TYPES = 44;
    constexpr int ARG_PROPERTY_TYPE = 86;

    // The manager's static variables on Legacy 1.0.3889.0. Checked before anything is written.
    constexpr int STC_CABS = 1336;
    constexpr int CABS_HEADINGS = 157;
    constexpr int CABS_COORDS = 199;
    constexpr int CABS_STATE = 356;
    constexpr int CABS_TYPES = 357;
    constexpr int CABS_OBJECTS = 748;
    constexpr int CABS_PROPERTY_TYPE = 1535;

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
        0x38, 0x01, 0x71, 0x0B, 0x56, 0x1F, 0x00,                 // slot >= 0, else jump to the end
        0x38, 0x01, 0x25, MANAGER_SLOTS, 0x0C, 0x56, 0x17, 0x00,  // slot < 41, else jump to the end
        0x74, 0x38, 0x01, 0x4F, Low(STC_COORDS), High(STC_COORDS), 0x34, 0x03, 0x32, // read coords[slot]
        0x74, 0x38, 0x03, 0x33,                                                      // write them out
        0x38, 0x01, 0x4F, Low(STC_HEADINGS), High(STC_HEADINGS), 0x35, 0x01,         // read headings[slot]
        0x38, 0x04, 0x30,                                                            // write it out
        0x2E, 0x06, 0x00                                                             // return
    };

    // The manager plays the lines of the fortune teller, the claw crane, the love meter and the strength test
    // only for a player down at the height of the arcade rooms: this is its "z <= -48.0" test.
    constexpr const char* VOICE_PATTERN = "2A 56 ? ? 38 09 29 00 00 40 C2 19 1F 56 ? ?";
    constexpr int VOICE_HEIGHT = 7; // where the height is within that
    constexpr float ARCADE_ROOM_HEIGHT = -48.0f;
    constexpr float ANY_HEIGHT = 10000.0f;

    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr int STOP_TIMEOUT_MS = 3000;
    constexpr int TRACK_INTERVAL_MS = 1000;
    constexpr float MADE_RADIUS = 10.0f; // everything the manager makes is this close to a cabinet
    constexpr int MAX_OBJECTS = 8192;
    constexpr int ARCADE_PROPERTY = 128; // the first arcade's number
    constexpr int STATE_IDLE = 2;        // the manager's states above this are someone using a cabinet

    // A cabinet the manager has been started with.
    struct Running
    {
        CabinetSite Site;
        int Index = 0;    // its place in the list Start was given
        Vector3 Origin{}; // where the model's origin goes
        int Slot = 0;     // its first slot
        Object Cabinet = 0;
        bool GameRunning = false;
    };

    // An object the manager has made.
    struct MadeObject
    {
        Object Handle = 0;
        uint32_t Model = 0;
    };

    std::vector<Running> g_Cabinets;
    std::vector<MadeObject> g_Made;
    bool g_Available = true;

    struct
    {
        bool Written = false;
        std::array<eArcadeSaveSlot, MANAGER_SLOTS> Ours{};
        std::array<UINT64, MANAGER_SLOTS> Before{}; // put back once the manager has gone
    } g_SlotList;

    struct
    {
        int ThreadId = 0;
        int State = -1;
        int NearSlot = -1;
        int NextTrackTime = 0;
    } g_Manager;

    struct
    {
        bool Applied = false;
        uint32_t Address = 0;
        uint8_t Original[sizeof(LOOKUP_REPLACEMENT)]{};
    } g_Patch;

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

    struct
    {
        bool Applied = false;
        uint32_t Address = 0;
    } g_VoicePatch;

    // Raises the height in the manager's voice test, so that it passes anywhere. Without it the machines
    // still work, only silently.
    void PatchVoiceHeight()
    {
        auto program = rage::scrProgram::GetProgram(CAB_MANAGER);
        const auto test = program ? program->ScanPattern(VOICE_PATTERN) : std::nullopt;
        const uint32_t address = test.value_or(0) + VOICE_HEIGHT;

        // Instructions must not cross one of the program's 16 KB code blocks.
        float height = 0.0f;
        if (test.has_value() && (address & 0x3FFF) + sizeof(height) <= 0x4000 && address + sizeof(height) <= program->m_CodeSize)
            std::memcpy(&height, program->GetCode(address), sizeof(height));

        if (height != ARCADE_ROOM_HEIGHT)
        {
            LOG("Could not find the manager's voice test. Some machines will be silent outside the arcades.");
            return;
        }

        std::memcpy(program->GetCode(address), &ANY_HEIGHT, sizeof(ANY_HEIGHT));
        g_VoicePatch = {true, address};
        LOGF("Changed the manager's voice test at 0x%X to pass at any height.", test.value());
    }

    void RestoreVoiceHeight()
    {
        if (!g_VoicePatch.Applied)
            return;

        g_VoicePatch.Applied = false;

        auto program = rage::scrProgram::GetProgram(CAB_MANAGER);
        auto code = program ? program->GetCode(g_VoicePatch.Address) : nullptr;
        if (!code || std::memcmp(code, &ANY_HEIGHT, sizeof(ANY_HEIGHT)) != 0)
        {
            LOG("The manager was unloaded, so its voice test needs no restoring.");
            return;
        }

        std::memcpy(code, &ARCADE_ROOM_HEIGHT, sizeof(ARCADE_ROOM_HEIGHT));
        LOG("Restored the manager's voice test.");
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
            if (statics[STC_CABS + offset].Int != MANAGER_SLOTS)
                return false;
        }

        return true;
    }

    void WritePositions(rage::scrValue* statics)
    {
        auto cabs = &statics[STC_CABS];
        for (const auto& cabinet : g_Cabinets)
        {
            // A two-player machine's second slot has the same position, as in the arcades.
            for (int slot = cabinet.Slot; slot < cabinet.Slot + cabinet.Site.Game->Slots; slot++)
            {
                auto coords = &cabs[CABS_COORDS + 1 + (slot * 3)];
                coords[0].Float = cabinet.Origin.x;
                coords[1].Float = cabinet.Origin.y;
                coords[2].Float = cabinet.Origin.z;
                cabs[CABS_HEADINGS + 1 + slot].Float = cabinet.Site.Heading;
            }
        }
    }

    bool IsNearCabinet(const Vector3& at)
    {
        return std::any_of(g_Cabinets.begin(), g_Cabinets.end(), [&at](const Running& cabinet) {
            const auto& position = cabinet.Site.Position;
            return MISC::GET_DISTANCE_BETWEEN_COORDS(position.x, position.y, position.z, at.x, at.y, at.z, TRUE) < MADE_RADIUS;
        });
    }

    // Remembers the objects the manager has made, so they can be removed once it stops. It doesn't remove
    // all of them itself: the racing cabinets' bikes, for one, are left behind.
    void TrackObjects()
    {
        static int objects[MAX_OBJECTS];
        const int count = worldGetAllObjects(objects, MAX_OBJECTS);
        for (int i = 0; i < count; i++)
        {
            const Object object = objects[i];
            if (!ENTITY::DOES_ENTITY_EXIST(object) || !IsNearCabinet(ENTITY::GET_ENTITY_COORDS(object, FALSE)))
                continue;

            const uint32_t model = ENTITY::GET_ENTITY_MODEL(object);
            if (std::any_of(g_Made.begin(), g_Made.end(), [&](const MadeObject& made) { return made.Handle == object && made.Model == model; }))
                continue;

            ScrHandle owner = 0;
            const char* script = ENTITY::GET_ENTITY_SCRIPT(object, &owner);
            if (!script || _stricmp(script, CAB_MANAGER_NAME) != 0)
                continue;

            g_Made.push_back({object, model});
            LOGF("The manager made object %d, model 0x%08X.", object, model);
        }
    }

    void RemoveLeftObjects()
    {
        int removed = 0;
        int stuck = 0;
        for (const auto& made : g_Made)
        {
            Object object = made.Handle;
            if (!ENTITY::DOES_ENTITY_EXIST(object) || ENTITY::GET_ENTITY_MODEL(object) != made.Model || !IsNearCabinet(ENTITY::GET_ENTITY_COORDS(object, FALSE)))
                continue;

            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(object, TRUE, TRUE);
            OBJECT::DELETE_OBJECT(&object);

            const bool gone = !ENTITY::DOES_ENTITY_EXIST(made.Handle);
            LOGF("The manager left object %d, model 0x%08X, behind: %s.", made.Handle, made.Model, gone ? "removed" : "could not remove it");
            gone ? removed++ : stuck++;
        }

        LOGF("The manager made %d object(s): %d left behind and removed, %d that could not be removed.", static_cast<int>(g_Made.size()), removed, stuck);
    }

    // The arcades write which machine is in each slot before starting the manager, so do the same, keeping
    // what was there.
    void SetSlotList()
    {
        std::vector<const CabinetGame*> games;
        std::vector<int> first;
        for (const auto& cabinet : g_Cabinets)
        {
            games.push_back(cabinet.Site.Game);
            first.push_back(cabinet.Slot);
        }

        g_SlotList.Ours = SlotList(games, first);
        for (int i = 0; i < MANAGER_SLOTS; i++)
            g_SlotList.Before[i] = GameGlobals::CabinetSaveSlot(i);

        g_SlotList.Written = true;
        GameGlobals::WriteSlotList(g_SlotList.Ours);
    }

    void RestoreSlotList()
    {
        if (!g_SlotList.Written)
            return;

        for (int i = 0; i < MANAGER_SLOTS; i++)
            GameGlobals::CabinetSaveSlot(i) = g_SlotList.Before[i];

        g_SlotList.Written = false;
        LOG("Restored the games' slot list.");
    }

    struct
    {
        bool Set = false;
        UINT64 ValueBefore = 0;
    } g_InArcade;

    // The games check that the player is inside a property with an arcade: some quit at once if not, and the
    // racing ones may be what leaves the player stuck. So say so while a cabinet is being used, and only
    // then, so that the cabinets are placed as they would be anywhere else.
    void SetInArcade(bool inArcade)
    {
        if (inArcade)
        {
            if (!g_InArcade.Set)
            {
                g_InArcade.Set = true;
                g_InArcade.ValueBefore = GameGlobals::InteriorGameValue();
                LOGF("A cabinet is in use: telling the games the player is in an arcade. The interior value was %d.", static_cast<int>(g_InArcade.ValueBefore));
            }

            GameGlobals::CurrentProperty() = ARCADE_PROPERTY;
            GameGlobals::InteriorGameValue() = -1;
            return;
        }

        GameGlobals::CurrentProperty() = -1; // outside any property
        if (!g_InArcade.Set)
            return;

        g_InArcade.Set = false;
        GameGlobals::InteriorGameValue() = g_InArcade.ValueBefore;
        LOG("No cabinet in use: the player is outside any property again.");
    }

    // Undoes everything starting the manager changed, once it has gone or if it never ran.
    void CleanUp()
    {
        EndCabinetUpkeep();
        if (g_InArcade.Set)
            SetInArcade(false);
        if (g_Manager.ThreadId)
            RemoveLeftObjects();

        RestoreSlotList();
        RestoreVoiceHeight();
        RestoreLookup();
        g_Cabinets.clear();
        g_Made.clear();
        g_Manager = {};
    }

    // Takes the cabinets whose models load, and gives each its slots.
    void PrepareCabinets(const std::vector<CabinetSite>& sites)
    {
        std::vector<Running> loaded;
        std::vector<const CabinetGame*> games;
        for (size_t index = 0; index < sites.size(); index++)
        {
            const auto& site = sites[index];
            if (!LoadCabinetModel(site.Game->Model))
            {
                LOGF("[%s]: the %s cabinet model did not load, leaving it out.", site.Name.c_str(), site.Game->Name);
                continue;
            }

            Running cabinet;
            cabinet.Site = site;
            cabinet.Index = static_cast<int>(index);
            cabinet.Origin = CabinetOrigin(GetCabinetShape(site.Game->Model), site.Position, site.Heading);
            STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(site.Game->Model);
            loaded.push_back(cabinet);
            games.push_back(site.Game);
        }

        const auto slots = LayOutSlots(games);
        for (size_t i = 0; i < loaded.size(); i++)
        {
            if (slots[i] < 0)
            {
                LOGF("[%s]: the manager has no slot left for it, leaving it out.", loaded[i].Site.Name.c_str());
                continue;
            }

            loaded[i].Slot = slots[i];
            g_Cabinets.push_back(loaded[i]);
        }
    }

    // The cabinet that has this slot, or nullptr.
    const Running* CabinetAtSlot(int slot)
    {
        for (const auto& cabinet : g_Cabinets)
        {
            if (slot >= cabinet.Slot && slot < cabinet.Slot + cabinet.Site.Game->Slots)
                return &cabinet;
        }

        return nullptr;
    }

    bool IsGameRunning(const Running& cabinet)
    {
        return SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(cabinet.Site.Game->Script) > 0;
    }

    // Whether the player is at a cabinet or playing one. This goes by the manager, not by which game scripts
    // are running: the fortune teller's runs all the time she is there.
    bool IsCabinetInUse()
    {
        if (g_Manager.State < STATE_IDLE) // not set up yet
            return false;

        return g_Manager.State > STATE_IDLE || CabinetAtSlot(static_cast<int>(GameGlobals::NearCabinetSlot()));
    }

    void LogGames()
    {
        for (auto& cabinet : g_Cabinets)
        {
            const bool running = IsGameRunning(cabinet);
            if (running == cabinet.GameRunning)
                continue;

            LOGF("[%s]: the %s game script %s.", cabinet.Site.Name.c_str(), cabinet.Site.Game->Name, running ? "started" : "ended");
            cabinet.GameRunning = running;
        }
    }

    void UpdateCabinetObjects(const rage::scrValue* cabs)
    {
        for (auto& cabinet : g_Cabinets)
        {
            const Object object = cabs[CABS_OBJECTS + 1 + cabinet.Slot].Int;
            if (object == cabinet.Cabinet)
                continue;

            cabinet.Cabinet = object;
            const auto& site = cabinet.Site;
            if (!ENTITY::DOES_ENTITY_EXIST(object))
            {
                LOGF("[%s]: cabinet object is now %d.", site.Name.c_str(), object);
                continue;
            }

            if (site.InteriorId)
                INTERIOR::FORCE_ROOM_FOR_ENTITY(object, site.InteriorId, site.Room);

            const auto coords = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            LOGF("[%s]: %s cabinet created (slot %d) at %.3f, %.3f, %.3f, heading %.1f, interior %d.", site.Name.c_str(), site.Game->Name, cabinet.Slot, coords.x, coords.y, coords.z,
                ENTITY::GET_ENTITY_HEADING(object), site.InteriorId);
            g_Manager.NextTrackTime = 0;
        }
    }

    void LogNearSlot()
    {
        const int slot = static_cast<int>(GameGlobals::NearCabinetSlot());
        if (slot == g_Manager.NearSlot)
            return;

        g_Manager.NearSlot = slot;
        if (const auto* cabinet = CabinetAtSlot(slot))
            LOGF("The manager has the player at slot %d: [%s] (%s).", slot, cabinet->Site.Name.c_str(), cabinet->Site.Game->Name);
        else
            LOGF("The manager's player slot is now %d.", slot);
    }
}

namespace CabinetManager
{
    bool Start(const std::vector<CabinetSite>& sites)
    {
        if (!g_Available || g_Manager.ThreadId)
            return false;

        if (SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(CAB_MANAGER) > 0)
        {
            LOG("A cabinet manager is already running, not starting another.");
            return false;
        }

        PrepareCabinets(sites);
        if (g_Cabinets.empty())
        {
            LOG("None of the cabinets could be prepared.");
            return false;
        }

        const int requested = MISC::GET_GAME_TIMER();
        while (!SCRIPT::HAS_SCRIPT_WITH_NAME_HASH_LOADED(CAB_MANAGER))
        {
            if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
            {
                LOG("The cabinet manager did not load.");
                CleanUp();
                return false;
            }

            SCRIPT::REQUEST_SCRIPT_WITH_NAME_HASH(CAB_MANAGER);
            WAIT(0);
        }

        if (!PatchLookup())
        {
            LOG("Could not find the manager's position lookup. Cabinets outside the arcades are turned off.");
            g_Available = false;
            SCRIPT::SET_SCRIPT_WITH_NAME_HASH_AS_NO_LONGER_NEEDED(CAB_MANAGER);
            CleanUp();
            return false;
        }

        PatchVoiceHeight();
        GameGlobals::CurrentProperty() = -1; // outside any property
        SetSlotList();

        // The games come from the settings below, so make sure the manager isn't asked to re-read them.
        if (GameGlobals::CabManagerFlags() & GameGlobals::ACM_REFRESH)
            LOG("Clearing a cabinet refresh request left over from before.");
        GameGlobals::CabManagerFlags() &= ~(GameGlobals::ACM_QUIT | GameGlobals::ACM_REFRESH);

        int64_t args[ARG_COUNT]{};
        // The instance number the arcades' manager runs under. The games' own are worked out from it, so use the
        // same one out here.
        args[ARG_INSTANCE] = 0;
        args[ARG_VARIANTS] = MANAGER_SLOTS;
        args[ARG_TYPES] = MANAGER_SLOTS;
        for (int i = 0; i < MANAGER_SLOTS; i++)
            args[ARG_TYPES + 1 + i] = -1; // empty
        for (const auto& cabinet : g_Cabinets)
            args[ARG_TYPES + 1 + cabinet.Slot] = cabinet.Site.Game->Type;
        args[ARG_PROPERTY_TYPE] = 0; // arcade

        g_Manager = {};
        g_Manager.ThreadId = BUILTIN::START_NEW_SCRIPT_WITH_NAME_HASH_AND_ARGS(CAB_MANAGER, reinterpret_cast<Any*>(&args[0]), ARG_COUNT, CAB_MANAGER_STACK_SIZE);
        SCRIPT::SET_SCRIPT_WITH_NAME_HASH_AS_NO_LONGER_NEEDED(CAB_MANAGER);

        if (!g_Manager.ThreadId)
        {
            LOG("Could not start the cabinet manager.");
            CleanUp();
            return false;
        }

        auto statics = ManagerStatics();
        if (!statics || !LayoutMatches(statics))
        {
            g_Available = false;
            Stop("its variables are not where expected, cabinets outside the arcades are turned off");
            return false;
        }

        WritePositions(statics);
        LOGF("Cabinet manager started, thread %d, with %d cabinet(s).", g_Manager.ThreadId, static_cast<int>(g_Cabinets.size()));
        for (const auto& cabinet : g_Cabinets)
        {
            LOGF("Slot %d: [%s], %s, listed as %d%s.", cabinet.Slot, cabinet.Site.Name.c_str(), cabinet.Site.Game->Name, static_cast<int>(g_SlotList.Ours[cabinet.Slot]),
                cabinet.Site.Game->Slots > 1 ? ", with the next slot as its second" : "");
        }

        return true;
    }

    bool Update()
    {
        if (!g_Manager.ThreadId)
            return false;

        if (!SCRIPT::IS_THREAD_ACTIVE(g_Manager.ThreadId))
        {
            LOGF("The cabinet manager ended on its own, last state %d.", g_Manager.State);
            CleanUp();
            return false;
        }

        SetInArcade(IsCabinetInUse());
        GameGlobals::WriteSlotList(g_SlotList.Ours);

        auto statics = ManagerStatics();
        if (!statics)
            return true;

        WritePositions(statics);
        const auto* cabs = &statics[STC_CABS];

        const int state = cabs[CABS_STATE].Int;
        if (state != g_Manager.State)
        {
            LOGF("Cabinet manager state %d.", state);
            g_Manager.State = state;
        }

        UpdateCabinetObjects(cabs);
        LogNearSlot();
        LogGames();
        UpdateCabinetUpkeep();

        if (MISC::GET_GAME_TIMER() >= g_Manager.NextTrackTime)
        {
            g_Manager.NextTrackTime = MISC::GET_GAME_TIMER() + TRACK_INTERVAL_MS;
            TrackObjects();
        }

        return true;
    }

    void Stop(const char* reason)
    {
        if (!g_Manager.ThreadId)
            return;

        LOGF("Stopping the cabinet manager: %s.", reason);
        TrackObjects(); // while they are still marked as the manager's

        // The same request to quit that the arcade uses.
        GameGlobals::CabManagerFlags() |= GameGlobals::ACM_QUIT;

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

        GameGlobals::CabManagerFlags() &= ~GameGlobals::ACM_QUIT;
        CleanUp();
    }

    bool IsRunning()
    {
        return g_Manager.ThreadId != 0;
    }

    std::vector<ShownCabinet> Shown()
    {
        std::vector<ShownCabinet> shown;
        for (const auto& cabinet : g_Cabinets)
        {
            if (cabinet.Cabinet && ENTITY::DOES_ENTITY_EXIST(cabinet.Cabinet))
                shown.push_back({cabinet.Index, cabinet.Origin});
        }

        return shown;
    }

    bool IsPlaying()
    {
        return IsRunning() && (g_Manager.State > STATE_IDLE || IsPlayerHiddenByCabinet());
    }

    bool IsAvailable()
    {
        return g_Available;
    }
}
