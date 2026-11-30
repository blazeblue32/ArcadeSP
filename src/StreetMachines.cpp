// Working arcade cabinets out in the world, as listed in ArcadeSP-cabinets.ini.
//
// The cabinets are run by the game's own arcade cabinet manager, am_mp_arc_cab_manager, which ArcadeSP
// also uses inside the arcades. It is started near a group of listed cabinets with one slot for each.
// The manager only knows machine positions inside properties, so while it runs out here its position
// lookup is replaced, in memory, with one that reads the positions this file writes into its variables.

#include "StreetMachines.hpp"
#include "CabinetConfig.hpp"
#include "CabinetPlacement.hpp"
#include "Keyboard.hpp"
#include "ScriptData.hpp"
#include "rage/scrProgram.hpp"
#include "rage/scrThread.hpp"
#include "rage/scrValue.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <set>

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

    // Bits of the manager's shared flags.
    constexpr uint64_t ACM_QUIT = 1 << 0;
    constexpr uint64_t ACM_HIDE_PLAYER = 1 << 1;
    constexpr uint64_t ACM_REFRESH = 1 << 3; // re-reads each slot's game from the online save data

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
    constexpr float GROUP_RADIUS = 100.0f; // cabinets this close to each other share one manager
    constexpr float MATCH_RADIUS = 0.45f;  // old machines can be under 1 m apart
    constexpr float TOUCH = 0.1f;          // machines overlapping by less than this are only touching
    constexpr float MIN_SHARED_HEIGHT = 0.2f;
    constexpr int MAX_OBJECTS = 8192;
    constexpr float NEARBY_RADIUS = 4.0f;  // cabinets and script objects this close to a listed one are logged
    constexpr int MAX_LOGGED_OBJECTS = 40;
    constexpr float DEGREES = 0.0174532925f;
    constexpr float QUARTER_TURN = 1.570796327f;
    constexpr float SEARCH_RADIUS = 1.5f;  // a machine's middle can be well above its origin
    constexpr float AT_CABINET_DISTANCE = 2.5f;
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr int STOP_TIMEOUT_MS = 3000;
    constexpr int SNAPSHOT_MS = 5000;
    constexpr int SEARCH_INTERVAL_MS = 500;
    constexpr int SETTLE_MS = 1000;       // old machines load one by one, so wait until no more turn up
    constexpr int LATE_CHECK_MS = 2000;

    // A listed cabinet that can be shown now.
    struct Found
    {
        int Entry = -1;
        uint32_t OldModel = 0; // the listed old machine; 0 if there is none, or it can't be found as an object
        Vector3 OldCoords{};
        Interior InteriorId = 0;
        Hash Room = 0;
    };

    // The space a model takes up: a rectangle seen from above, and a height range.
    struct Footprint
    {
        float X = 0.0f;
        float Y = 0.0f;
        float HalfWidth = 0.0f;
        float HalfDepth = 0.0f;
        float Heading = 0.0f; // radians
        float Bottom = 0.0f;
        float Top = 0.0f;
    };

    // An old machine that has been hidden.
    struct HiddenMachine
    {
        uint32_t Model = 0;
        Vector3 At{};
        float Radius = 0.0f;
    };

    // One cabinet of the running manager.
    struct Slot
    {
        Found Where;
        Vector3 CabinetCoords{};
        Footprint Area;
        Object Cabinet = 0;
        std::vector<HiddenMachine> Hidden;
        bool GameRunning = false;
    };

    CabinetConfig g_Config;
    bool g_ConfigLoaded = false;

    std::vector<Slot> g_Slots; // the group of cabinets near the player, in manager slot order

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

    std::vector<Blip> g_Blips;
    std::vector<int> g_Candidate;  // the group about to be started
    int g_CandidateSince = 0;
    Vector3 g_Anchor{};            // the cabinet the running group was gathered around
    std::set<int> g_LateArrivals;  // cabinets that have already caused a restart on this visit
    std::set<std::pair<int, bool>> g_NotFoundLogged; // missing old machines already logged on this visit
    bool g_WaitForPlayerToLeave = false; // after a failure, don't retry until the player has left
    bool g_Disabled = false;             // this game build isn't the one the offsets are for
    int g_NextSearchTime = 0;
    int g_NextLateCheck = 0;
    int g_NextOverlapCheck = 0;
    bool g_PlaceKeyDown = false;
    bool g_ReloadKeyDown = false;

    const CabinetEntry& EntryOf(const Slot& slot)
    {
        return g_Config.Cabinets[slot.Where.Entry];
    }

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
            nearest = std::min(nearest, DistanceFromPlayer(EntryOf(slot).Position));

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

    // A map icon on every listed cabinet, coloured by game.
    void UpdateBlips()
    {
        if (!g_Config.MapIcons)
            return;

        g_Blips.resize(g_Config.Cabinets.size());
        for (size_t i = 0; i < g_Config.Cabinets.size(); i++)
        {
            auto& blip = g_Blips[i];
            if (HUD::DOES_BLIP_EXIST(blip))
                continue;

            const auto& entry = g_Config.Cabinets[i];
            blip = HUD::ADD_BLIP_FOR_COORD(entry.Position.x, entry.Position.y, entry.Position.z);
            HUD::SET_BLIP_SPRITE(blip, 1);
            HUD::SET_BLIP_COLOUR(blip, g_Config.ColourOf(entry.Game));
            HUD::SET_BLIP_SCALE(blip, 0.8f);
            HUD::SET_BLIP_AS_SHORT_RANGE(blip, FALSE);
            HUD::BEGIN_TEXT_COMMAND_SET_BLIP_NAME("STRING");
            HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(entry.Game->Name);
            HUD::END_TEXT_COMMAND_SET_BLIP_NAME(blip);
        }
    }

    void RemoveBlips()
    {
        for (auto& blip : g_Blips)
        {
            if (HUD::DOES_BLIP_EXIST(blip))
                HUD::REMOVE_BLIP(&blip);
        }

        g_Blips.clear();
    }

    // Logs, once per visit for each outcome, what happens to a cabinet whose old machine isn't found.
    void LogNotFound(int index, Interior interior, bool shown)
    {
        if (g_NotFoundLogged.insert({index, shown}).second)
            LOGF("[%s]: old machine not found as an object, the game reports interior %d there: %s.", g_Config.Cabinets[index].Name.c_str(), interior,
                shown ? "showing the cabinet" : "not showing the cabinet until it is found");
    }

    // Whether a listed cabinet can be shown now. One with a room needs its interior to be ready. Otherwise,
    // indoors, one with a machine listed to hide needs that machine to be loaded, which shows the interior
    // is. Outdoors, or if the entry says the machine is part of the scenery, it can be shown without: such
    // machines can't be found as objects.
    bool TryFind(int index, Found& found)
    {
        const auto& entry = g_Config.Cabinets[index];
        found = {};
        found.Entry = index;

        if (!entry.Hide.empty())
            found.OldCoords = entry.HideAt;

        if (entry.Room)
        {
            const Interior interior = INTERIOR::GET_INTERIOR_AT_COORDS(entry.Position.x, entry.Position.y, entry.Position.z + 0.5f);
            if (!interior || !INTERIOR::IS_INTERIOR_READY(interior))
                return false;

            found.InteriorId = interior;
            found.Room = entry.Room;
            return true;
        }

        if (!entry.Hide.empty())
        {
            const auto& at = entry.HideAt;
            for (uint32_t model : entry.Hide)
            {
                const Object old = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(at.x, at.y, at.z, SEARCH_RADIUS, model, FALSE, FALSE, FALSE);
                if (!ENTITY::DOES_ENTITY_EXIST(old))
                    continue;

                const auto coords = ENTITY::GET_ENTITY_COORDS(old, FALSE);
                if (std::hypot(coords.x - at.x, coords.y - at.y) >= MATCH_RADIUS || std::abs(coords.z - at.z) >= MATCH_RADIUS)
                    continue;

                found.OldModel = model;
                found.OldCoords = coords;
                found.InteriorId = INTERIOR::GET_INTERIOR_FROM_ENTITY(old);
                found.Room = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(old);
                return true;
            }

            const Interior interior = INTERIOR::GET_INTERIOR_AT_COORDS(at.x, at.y, at.z + 0.5f);
            const bool shown = entry.Fixed || !interior;
            LogNotFound(index, interior, shown);
            return shown;
        }

        return true;
    }

    // The cabinets that can be shown around the one nearest the player.
    std::vector<Found> FindGroup()
    {
        std::vector<std::pair<float, int>> nearby;
        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()); i++)
        {
            const float distance = DistanceFromPlayer(g_Config.Cabinets[i].Position);
            if (distance < START_DISTANCE)
                nearby.push_back({distance, i});
        }

        std::sort(nearby.begin(), nearby.end());

        Found anchor;
        const auto first = std::find_if(nearby.begin(), nearby.end(), [&](const auto& candidate) { return TryFind(candidate.second, anchor); });
        if (first == nearby.end())
            return {};

        g_Anchor = g_Config.Cabinets[first->second].Position;

        // In file order, which decides the colours of Street Crimes cabinets.
        std::vector<Found> group;
        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()) && static_cast<int>(group.size()) < NUM_SLOTS; i++)
        {
            Found found;
            if (Distance(g_Config.Cabinets[i].Position, g_Anchor) <= GROUP_RADIUS && TryFind(i, found))
                group.push_back(found);
        }

        return group;
    }

    Footprint FootprintOf(uint32_t model, const Vector3& origin, float heading)
    {
        const auto shape = GetCabinetShape(model);
        const float angle = heading * DEGREES;
        const float sine = std::sin(angle);
        const float cosine = std::cos(angle);

        Footprint area;
        area.X = origin.x + shape.CentreX * cosine - shape.CentreY * sine;
        area.Y = origin.y + shape.CentreX * sine + shape.CentreY * cosine;
        area.HalfWidth = shape.Width / 2.0f;
        area.HalfDepth = shape.Depth / 2.0f;
        area.Heading = angle;
        area.Bottom = origin.z + shape.Bottom;
        area.Top = area.Bottom + shape.Height;
        return area;
    }

    // Whether two things take up some of the same space, by more than a touch. Seen from above they are
    // rectangles, which are apart if there is a gap between them along the direction of one of their sides.
    bool Overlaps(const Footprint& a, const Footprint& b)
    {
        if (std::min(a.Top, b.Top) - std::max(a.Bottom, b.Bottom) < MIN_SHARED_HEIGHT)
            return false;

        for (float angle : {a.Heading, a.Heading + QUARTER_TURN, b.Heading, b.Heading + QUARTER_TURN})
        {
            const auto reach = [angle](const Footprint& area) {
                return area.HalfWidth * std::abs(std::cos(area.Heading - angle)) + area.HalfDepth * std::abs(std::sin(area.Heading - angle));
            };

            if (std::abs((b.X - a.X) * std::cos(angle) + (b.Y - a.Y) * std::sin(angle)) > reach(a) + reach(b) - TOUCH)
                return false;
        }

        return true;
    }

    // Works out where each model's origin goes. A cabinet whose model won't load is left out.
    void PrepareCabinets()
    {
        for (auto slot = g_Slots.begin(); slot != g_Slots.end();)
        {
            const auto& entry = EntryOf(*slot);
            if (!LoadCabinetModel(entry.Game->Model))
            {
                LOGF("[%s]: the %s cabinet model did not load, leaving it out.", entry.Name.c_str(), entry.Game->Name);
                slot = g_Slots.erase(slot);
                continue;
            }

            slot->CabinetCoords = CabinetOrigin(GetCabinetShape(entry.Game->Model), entry.Position, entry.Heading);
            slot->Area = FootprintOf(entry.Game->Model, slot->CabinetCoords, entry.Heading);
            STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(entry.Game->Model);
            ++slot;
        }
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
            cabs[CABS_HEADINGS + 1 + i].Float = EntryOf(g_Slots[i]).Heading;
        }
    }

    // How far a model hide has to reach from a machine's origin. It may go by the model's middle, which
    // for the large machine is well above its origin.
    float HideRadius(uint32_t model)
    {
        Vector3 min{}, max{};
        MISC::GET_MODEL_DIMENSIONS(model, &min, &max);
        return std::max(MATCH_RADIUS, std::abs(min.z + max.z) / 2.0f + 0.25f);
    }

    const char* OldMachineName(uint32_t model)
    {
        for (const auto& old : g_OldMachineModels)
        {
            if (old.Model == model)
                return old.Name;
        }

        return "a listed model";
    }

    // Whether a machine of this model standing here is already hidden for one of the cabinets.
    bool IsHidden(uint32_t model, const Vector3& at)
    {
        return std::any_of(g_Slots.begin(), g_Slots.end(), [&](const Slot& slot) {
            return std::any_of(slot.Hidden.begin(), slot.Hidden.end(), [&](const HiddenMachine& hidden) {
                return hidden.Model == model && Distance(hidden.At, at) < MATCH_RADIUS;
            });
        });
    }

    void HideMachine(Slot& slot, uint32_t model, const Vector3& at, const char* why)
    {
        const HiddenMachine hidden{model, at, HideRadius(model)};
        ENTITY::CREATE_MODEL_HIDE(at.x, at.y, at.z, hidden.Radius, model, TRUE);
        slot.Hidden.push_back(hidden);
        LOGF("[%s]: hiding %s within %.2f m of %.3f, %.3f, %.3f (%s).", EntryOf(slot).Name.c_str(), OldMachineName(model), hidden.Radius, at.x, at.y, at.z, why);
    }

    // The machine listed to be hidden. If it couldn't be found, this goes by the listed models at the
    // listed spot.
    void HideListedMachine(Slot& slot)
    {
        const auto& entry = EntryOf(slot);
        if (entry.Hide.empty())
            return;

        if (slot.Where.OldModel)
        {
            if (!IsHidden(slot.Where.OldModel, slot.Where.OldCoords))
                HideMachine(slot, slot.Where.OldModel, slot.Where.OldCoords, "listed, found as an object");
            return;
        }

        for (uint32_t model : entry.Hide)
        {
            if (!IsHidden(model, slot.Where.OldCoords))
                HideMachine(slot, model, slot.Where.OldCoords, "listed, not found as an object");
        }
    }

    // Hides the old machines that stand where a cabinet now is. They load one by one, so this is repeated.
    void HideOverlappingMachines()
    {
        static int objects[MAX_OBJECTS];
        const int count = worldGetAllObjects(objects, MAX_OBJECTS);
        for (int i = 0; i < count; i++)
        {
            const Object object = objects[i];
            if (!ENTITY::DOES_ENTITY_EXIST(object))
                continue;

            const uint32_t model = ENTITY::GET_ENTITY_MODEL(object);
            if (std::none_of(g_OldMachineModels.begin(), g_OldMachineModels.end(), [model](const OldMachineModel& old) { return old.Model == model; }))
                continue;

            const auto at = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            const auto area = FootprintOf(model, at, ENTITY::GET_ENTITY_HEADING(object));
            for (auto& slot : g_Slots)
            {
                // Only once there is a cabinet to take its place.
                if (!ENTITY::DOES_ENTITY_EXIST(slot.Cabinet) || !Overlaps(slot.Area, area) || IsHidden(model, at))
                    continue;

                HideMachine(slot, model, at, "under the cabinet");
            }
        }
    }

    void RestoreHidden(Slot& slot)
    {
        if (slot.Hidden.empty())
            return;

        for (const auto& hidden : slot.Hidden)
            ENTITY::REMOVE_MODEL_HIDE(hidden.At.x, hidden.At.y, hidden.At.z, hidden.Radius, hidden.Model, FALSE);

        LOGF("[%s]: restored %d hidden machine(s).", EntryOf(slot).Name.c_str(), static_cast<int>(slot.Hidden.size()));
        slot.Hidden.clear();
    }

    // Logs the cabinets and script-created objects around the group's cabinets, whoever made them, to show
    // what is really there.
    void LogNearbyObjects(const char* when)
    {
        static int objects[MAX_OBJECTS];
        const int count = worldGetAllObjects(objects, MAX_OBJECTS);
        int logged = 0;
        for (int i = 0; i < count && logged < MAX_LOGGED_OBJECTS; i++)
        {
            const Object object = objects[i];
            if (!ENTITY::DOES_ENTITY_EXIST(object))
                continue;

            const auto at = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            const auto listed = std::find_if(g_Slots.begin(), g_Slots.end(), [&](const Slot& slot) { return Distance(EntryOf(slot).Position, at) < NEARBY_RADIUS; });
            if (listed == g_Slots.end())
                continue;

            const uint32_t model = ENTITY::GET_ENTITY_MODEL(object);
            const CabinetGame* game = GameOfModel(model);
            if (!game && !ENTITY::IS_ENTITY_A_MISSION_ENTITY(object))
                continue;

            const auto owner = std::find_if(g_Slots.begin(), g_Slots.end(), [object](const Slot& slot) { return slot.Cabinet == object; });
            const auto slotText = owner == g_Slots.end() ? std::string("not in a slot") : std::format("slot {}", owner - g_Slots.begin());
            ScrHandle id = 0;
            const char* script = ENTITY::GET_ENTITY_SCRIPT(object, &id);
            LOGF("Near [%s], %s: object %d (%s), %s model 0x%08X at %.3f, %.3f, %.3f, heading %.1f, visible %d, script %s.", EntryOf(*listed).Name.c_str(), when, object,
                slotText.c_str(), game ? game->Name : "other", model, at.x, at.y, at.z, ENTITY::GET_ENTITY_HEADING(object), ENTITY::IS_ENTITY_VISIBLE(object), script ? script : "none");
            logged++;
        }

        LOGF("Listed %d object(s) near the cabinets, %s.", logged, when);
    }

    // Removes everything this file added to the world and the game, once the manager has gone.
    void CleanUpGroup()
    {
        if (g_Manager.PlayerHidden)
            ENTITY::SET_ENTITY_VISIBLE(PLAYER::PLAYER_PED_ID(), TRUE, FALSE);

        for (auto& slot : g_Slots)
        {
            const auto& entry = EntryOf(slot);
            if (slot.Cabinet && ENTITY::DOES_ENTITY_EXIST(slot.Cabinet) && IsModelOfGame(*entry.Game, ENTITY::GET_ENTITY_MODEL(slot.Cabinet)))
            {
                LOGF("[%s]: the cabinet was left behind, deleting it.", entry.Name.c_str());
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(slot.Cabinet, TRUE, TRUE);
                OBJECT::DELETE_OBJECT(&slot.Cabinet);
            }

            RestoreHidden(slot);
        }

        if (g_Manager.ThreadId)
            LogNearbyObjects("after the manager stopped");

        RestoreLookup();
        g_Slots.clear();
        g_Manager = {};
    }

    void StopManager(const char* reason)
    {
        LOGF("Stopping the cabinet manager: %s.", reason);

        // The same request to quit that the arcade uses.
        *getGlobalPtr(g_ScriptData.Glb.AcmData) |= ACM_QUIT;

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

        *getGlobalPtr(g_ScriptData.Glb.AcmData) &= ~ACM_QUIT;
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

        PrepareCabinets();
        if (g_Slots.empty())
            return FailGroup("None of the cabinets could be prepared.");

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

        // The games come from the settings below, so make sure the manager isn't asked to re-read them.
        if (*getGlobalPtr(g_ScriptData.Glb.AcmData) & ACM_REFRESH)
            LOG("Clearing a cabinet refresh request left over from before.");
        *getGlobalPtr(g_ScriptData.Glb.AcmData) &= ~(ACM_QUIT | ACM_REFRESH);

        int64_t args[ARG_COUNT]{};
        args[ARG_INSTANCE] = 128;
        args[ARG_VARIANTS] = NUM_SLOTS;
        args[ARG_TYPES] = NUM_SLOTS;
        for (int i = 0; i < NUM_SLOTS; i++)
            args[ARG_TYPES + 1 + i] = i < static_cast<int>(g_Slots.size()) ? EntryOf(g_Slots[i]).Game->Type : -1;
        args[ARG_PROPERTY_TYPE] = 0; // arcade

        LogNearbyObjects("before the manager starts");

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
        for (int i = 0; i < static_cast<int>(g_Slots.size()); i++)
        {
            const auto& entry = EntryOf(g_Slots[i]);
            LOGF("Slot %d: [%s], %s.", i, entry.Name.c_str(), entry.Game->Name);
        }
    }

    // The claw crane doesn't ask for the player to be hidden, but needs it while its camera is in use.
    bool IsClawCameraActive()
    {
        auto thread = rage::scrThread::GetThread("am_mp_arcade_claw_crane"_J);
        auto stack = thread ? thread->Stack() : nullptr;
        return stack && CAM::DOES_CAM_EXIST(stack[g_ScriptData.Stc.ArcClawCrane.ClawCraneData + g_ScriptData.Stc.ArcClawCrane.ClawCraneCamera].Int);
    }

    bool IsGameRunning(const Slot& slot)
    {
        return SCRIPT::GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH(EntryOf(slot).Game->Script) > 0;
    }

    bool IsPlaying()
    {
        return g_Manager.ThreadId && (g_Manager.PlayerHidden || std::any_of(g_Slots.begin(), g_Slots.end(), IsGameRunning));
    }

    void LogGames()
    {
        for (auto& slot : g_Slots)
        {
            const bool running = IsGameRunning(slot);
            if (running == slot.GameRunning)
                continue;

            LOGF("[%s]: the %s game script %s.", EntryOf(slot).Name.c_str(), EntryOf(slot).Game->Name, running ? "started" : "ended");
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
            const auto& entry = EntryOf(slot);
            if (!ENTITY::DOES_ENTITY_EXIST(cabinet))
            {
                LOGF("[%s]: cabinet object is now %d.", entry.Name.c_str(), cabinet);
                continue;
            }

            if (slot.Where.InteriorId)
                INTERIOR::FORCE_ROOM_FOR_ENTITY(cabinet, slot.Where.InteriorId, slot.Where.Room);

            // Only hide old machines once there is a cabinet to take their place.
            HideListedMachine(slot);
            g_NextOverlapCheck = 0;

            const auto coords = ENTITY::GET_ENTITY_COORDS(cabinet, FALSE);
            LOGF("[%s]: %s cabinet created (slot %d) at %.3f, %.3f, %.3f, heading %.1f, interior %d.", entry.Name.c_str(), entry.Game->Name, i, coords.x, coords.y, coords.z,
                ENTITY::GET_ENTITY_HEADING(cabinet), slot.Where.InteriorId);
        }

        if (MISC::GET_GAME_TIMER() >= g_NextOverlapCheck)
        {
            g_NextOverlapCheck = MISC::GET_GAME_TIMER() + LATE_CHECK_MS;
            HideOverlappingMachines();
        }

        const int nearSlot = static_cast<int>(*PlayerGpbd(GPBD_NEAR_SLOT));
        if (nearSlot != g_Manager.NearSlot)
        {
            if (nearSlot >= 0 && nearSlot < static_cast<int>(g_Slots.size()))
                LOGF("The manager has the player at [%s] (%s).", EntryOf(g_Slots[nearSlot]).Name.c_str(), EntryOf(g_Slots[nearSlot]).Game->Name);
            else
                LOGF("The manager's player slot is now %d.", nearSlot);
            g_Manager.NearSlot = nearSlot;
        }

        LogGames();

        // As inside the arcades: the manager asks for the player to be hidden during some games, and the
        // way it does that doesn't work in single player.
        const bool hidePlayer = (*getGlobalPtr(g_ScriptData.Glb.AcmData) & ACM_HIDE_PLAYER) != 0 || IsClawCameraActive();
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
                LOGF("After %d ms, [%s]: cabinet %d, exists %d, visible %d, %.1f m from the player.", SNAPSHOT_MS, EntryOf(slot).Name.c_str(), slot.Cabinet, exists,
                    exists && ENTITY::IS_ENTITY_VISIBLE(slot.Cabinet), DistanceFromPlayer(EntryOf(slot).Position));
            }
            LogNearbyObjects("with the manager running");
        }
    }

    void ForgetVisit()
    {
        g_Candidate.clear();
        g_LateArrivals.clear();
        g_NotFoundLogged.clear();
    }

    // The manager can't gain cabinets while running, so start again if another old machine turns up,
    // for example when an interior loads.
    void CheckLateArrivals()
    {
        if (MISC::GET_GAME_TIMER() < g_NextLateCheck)
            return;
        g_NextLateCheck = MISC::GET_GAME_TIMER() + LATE_CHECK_MS;

        // Not while standing at a cabinet, and not from so far off that it wouldn't start again.
        const float distance = DistanceFromGroup();
        if (distance < AT_CABINET_DISTANCE || distance >= START_DISTANCE || IsPlaying() || static_cast<int>(g_Slots.size()) >= NUM_SLOTS)
            return;

        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()); i++)
        {
            const bool shown = std::any_of(g_Slots.begin(), g_Slots.end(), [i](const Slot& slot) { return slot.Where.Entry == i; });
            Found found;
            if (shown || g_LateArrivals.contains(i) || Distance(g_Config.Cabinets[i].Position, g_Anchor) > GROUP_RADIUS || !TryFind(i, found))
                continue;

            g_LateArrivals.insert(i);
            LOGF("[%s] can be shown now.", g_Config.Cabinets[i].Name.c_str());
            StopManager("restarting with more cabinets");
            return;
        }
    }

    void SearchForGroup()
    {
        if (MISC::GET_GAME_TIMER() < g_NextSearchTime)
            return;
        g_NextSearchTime = MISC::GET_GAME_TIMER() + SEARCH_INTERVAL_MS;

        if (g_WaitForPlayerToLeave)
        {
            for (const auto& entry : g_Config.Cabinets)
            {
                if (DistanceFromPlayer(entry.Position) <= STOP_DISTANCE)
                    return;
            }
            g_WaitForPlayerToLeave = false;
        }

        const auto group = FindGroup();
        std::vector<int> candidate;
        for (const auto& found : group)
            candidate.push_back(found.Entry);

        if (candidate != g_Candidate)
        {
            g_Candidate = candidate;
            g_CandidateSince = MISC::GET_GAME_TIMER();
            return;
        }

        if (candidate.empty() || MISC::GET_GAME_TIMER() - g_CandidateSince < SETTLE_MS)
            return;

        g_Candidate.clear();
        for (const auto& found : group)
        {
            Slot slot;
            slot.Where = found;
            g_Slots.push_back(slot);
        }

        LOGF("Starting a group of %d cabinet(s).", static_cast<int>(g_Slots.size()));
        StartManager();
    }

    // Reads the config file again and starts over.
    void Reload()
    {
        if (IsPlaying())
        {
            LOG("Not reloading during a game.");
            Notify("ArcadeSP: finish your game before reloading.");
            return;
        }

        if (g_Manager.ThreadId)
            StopManager("reloading the config");

        RemoveBlips();
        g_Config = LoadCabinetConfig();
        ForgetVisit();
        g_WaitForPlayerToLeave = false;
        g_NextSearchTime = 0;

        auto message = std::format("ArcadeSP: {} cabinets loaded.", g_Config.Cabinets.size());
        if (g_Config.Spots)
            message += std::format(" {} empty spots.", g_Config.Spots);
        if (g_Config.Skipped)
            message += std::format(" {} left out, see ArcadeSP.log.", g_Config.Skipped);
        Notify(message.c_str());
    }

    // True once each time the key is pressed with exactly its modifiers held.
    bool KeyPressed(const KeyCombo& combo, bool& wasDown)
    {
        const bool down = IsKeyDown(combo.Key) && IsKeyDown(VK_CONTROL) == combo.Ctrl && IsKeyDown(VK_SHIFT) == combo.Shift && IsKeyDown(VK_MENU) == combo.Alt;
        const bool pressed = down && !wasDown;
        wasDown = down;
        return pressed;
    }

    void UpdateKeys()
    {
        const bool place = KeyPressed(g_Config.PlaceKey, g_PlaceKeyDown);
        const bool reload = KeyPressed(g_Config.ReloadKey, g_ReloadKeyDown);
        if (HUD::IS_PAUSE_MENU_ACTIVE())
            return;

        if (reload)
        {
            LOG("Reload key pressed.");
            CancelPlacement();
            Reload();
        }
        else if (place && !IsPlacing())
        {
            LOG("Spot key pressed.");
            if (IsPlaying())
                Notify("ArcadeSP: finish your game before saving a spot.");
            else
                StartPlacement();
        }
    }

    void UpdatePlacing()
    {
        CabinetEntry placed;
        if (UpdatePlacement(placed) != ePlacement::ACCEPTED)
            return;

        std::string name;
        if (AppendSpot(placed, name))
            Notify(std::format("ArcadeSP: saved [{}] to ArcadeSP-cabinets.ini.", name).c_str());
        else
            Notify("ArcadeSP: could not save the spot, see ArcadeSP.log.");
    }
}

void UpdateStreetMachines(bool arcadeIdle)
{
    if (g_IsEnhanced || g_Disabled)
        return;

    if (!g_ConfigLoaded)
    {
        g_Config = LoadCabinetConfig();
        g_ConfigLoaded = true;
    }

    UpdateBlips();

    if (!arcadeIdle)
    {
        CancelPlacement();
        if (g_Manager.ThreadId)
            StopManager("an arcade is being used");
        g_Slots.clear();
        ForgetVisit();
        return;
    }

    UpdateKeys();
    UpdatePlacing();

    if (g_Manager.ThreadId)
    {
        if (DistanceFromGroup() > STOP_DISTANCE)
        {
            StopManager("the player left");
            ForgetVisit();
        }
        else
        {
            UpdateManager();
            if (g_Manager.ThreadId && !IsPlacing())
                CheckLateArrivals();
        }
        return;
    }

    if (!IsPlacing())
        SearchForGroup();
}
