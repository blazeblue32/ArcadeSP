#include "StreetCabinets.hpp"
#include "CabinetConfig.hpp"
#include "CabinetManager.hpp"
#include "CabinetPlacement.hpp"
#include "Events.hpp"
#include "HighScores.hpp"
#include "Keyboard.hpp"
#include "OldMachines.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>
#include <format>
#include <set>

namespace
{
    constexpr float START_DISTANCE = 40.0f;
    constexpr float STOP_DISTANCE = 80.0f;
    constexpr float GROUP_RADIUS = 100.0f; // cabinets this close to each other share the manager
    constexpr float MATCH_RADIUS = 0.45f;  // old machines can be under 1 m apart
    constexpr float SEARCH_RADIUS = 1.5f;  // a machine's middle can be well above its origin
    constexpr float AT_CABINET_DISTANCE = 2.5f;
    constexpr int SEARCH_INTERVAL_MS = 500;
    constexpr int SETTLE_MS = 1000; // old machines load one by one, so wait until no more turn up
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

    CabinetConfig g_Config;
    bool g_ConfigLoaded = false;

    std::vector<Found> g_Running;  // what the manager was started with, in the same order
    std::vector<Blip> g_Blips;
    size_t g_ShownCount = 0;
    int g_NextHideCheck = 0;
    bool g_PlaceKeyDown = false;
    bool g_ReloadKeyDown = false;
    std::vector<int> g_Candidate;  // the group about to be started
    int g_CandidateSince = 0;
    Vector3 g_Anchor{};            // the cabinet the running group was gathered around
    std::set<int> g_LateArrivals;  // cabinets that have already caused a restart on this visit
    std::set<std::pair<int, bool>> g_NotFoundLogged; // missing old machines already logged on this visit
    bool g_WaitForPlayerToLeave = false; // after a failure, don't retry until the player has left
    int g_NextSearchTime = 0;
    int g_NextLateCheck = 0;

    float Distance(const Vector3& a, const Vector3& b)
    {
        return MISC::GET_DISTANCE_BETWEEN_COORDS(a.x, a.y, a.z, b.x, b.y, b.z, TRUE);
    }

    float DistanceFromPlayer(const Vector3& coords)
    {
        return Distance(ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE), coords);
    }

    float DistanceFromRunning()
    {
        float nearest = 100000.0f;
        for (const auto& found : g_Running)
            nearest = std::min(nearest, DistanceFromPlayer(g_Config.Cabinets[found.Entry].Position));

        return nearest;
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

    // Whether a listed cabinet can be shown now, and if so, in which room. One with a room needs its
    // interior to be ready. Otherwise, indoors, one with a listed old machine needs that machine to be
    // loaded, which shows the interior is, and goes in its room. Outdoors, or if the entry says the machine
    // is part of the scenery, it can be shown without: such machines can't be found as objects.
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

        if (entry.Hide.empty())
            return true;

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
        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()); i++)
        {
            Found found;
            if (Distance(g_Config.Cabinets[i].Position, g_Anchor) <= GROUP_RADIUS && TryFind(i, found))
                group.push_back(found);
        }

        return group;
    }

    CabinetSite SiteOf(const Found& found)
    {
        const auto& entry = g_Config.Cabinets[found.Entry];
        return {entry.Name, entry.Game, entry.Position, entry.Heading, found.InteriorId, found.Room};
    }

    void ForgetVisit()
    {
        g_Running.clear();
        g_Candidate.clear();
        g_LateArrivals.clear();
        g_NotFoundLogged.clear();
    }

    void StopRunning(const char* reason)
    {
        CabinetManager::Stop(reason);
        OldMachines::Restore();
    }

    // Hides the old machines whose places the cabinets now showing take: only once there is a cabinet to
    // see instead, straight away for a new one, and again from time to time as old ones load.
    void HideOldMachines()
    {
        const auto shown = CabinetManager::Shown();
        if (shown.size() == g_ShownCount && MISC::GET_GAME_TIMER() < g_NextHideCheck)
            return;
        g_ShownCount = shown.size();
        g_NextHideCheck = MISC::GET_GAME_TIMER() + LATE_CHECK_MS;

        std::vector<OldMachines::Cabinet> cabinets;
        for (const auto& cabinet : shown)
        {
            const auto& found = g_Running[cabinet.Site];
            const auto& entry = g_Config.Cabinets[found.Entry];

            // The listed machine. If it couldn't be found, this goes by the listed models at the listed spot.
            if (found.OldModel)
            {
                OldMachines::Hide(entry.Name, found.OldModel, found.OldCoords, "listed, found as an object");
            }
            else
            {
                for (uint32_t model : entry.Hide)
                    OldMachines::Hide(entry.Name, model, found.OldCoords, "listed, not found as an object");
            }

            cabinets.push_back({entry.Name, OldMachines::FootprintOf(entry.Game->Model, cabinet.Origin, entry.Heading)});
        }

        OldMachines::HideOverlapped(cabinets);
    }

    // Stops the manager to start it again with a cabinet that has become possible to show since.
    void CheckLateArrivals()
    {
        if (MISC::GET_GAME_TIMER() < g_NextLateCheck)
            return;
        g_NextLateCheck = MISC::GET_GAME_TIMER() + LATE_CHECK_MS;

        // Not while standing at a cabinet, and not from so far off that it wouldn't start again.
        const float distance = DistanceFromRunning();
        if (distance < AT_CABINET_DISTANCE || distance >= START_DISTANCE || CabinetManager::IsPlaying())
            return;

        int slotsUsed = 0;
        for (const auto& found : g_Running)
            slotsUsed += g_Config.Cabinets[found.Entry].Game->Slots;

        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()); i++)
        {
            const auto& entry = g_Config.Cabinets[i];
            const bool running = std::any_of(g_Running.begin(), g_Running.end(), [i](const Found& other) { return other.Entry == i; });
            Found found;
            if (running || g_LateArrivals.contains(i) || slotsUsed + entry.Game->Slots > MANAGER_SLOTS || Distance(entry.Position, g_Anchor) > GROUP_RADIUS || !TryFind(i, found))
                continue;

            g_LateArrivals.insert(i);
            LOGF("[%s] can be shown now.", entry.Name.c_str());
            StopRunning("restarting with more cabinets");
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
        std::vector<CabinetSite> sites;
        for (const auto& found : group)
            sites.push_back(SiteOf(found));

        LOGF("Starting a group of %d cabinet(s).", static_cast<int>(sites.size()));
        if (CabinetManager::Start(sites))
        {
            g_Running = group;
            g_ShownCount = 0;
            g_NextHideCheck = 0;
        }
        else
        {
            g_WaitForPlayerToLeave = true;
        }
    }

    // Reads the config file again and starts over.
    void Reload()
    {
        if (CabinetManager::IsPlaying())
        {
            LOG("Not reloading during a game.");
            Notify("ArcadeSP: finish your game before reloading.");
            return;
        }

        StopRunning("reloading the config");

        RemoveBlips();
        g_Config = LoadCabinetConfig();
        HighScores::AddMissing(); // a score table deleted from the file is reset
        ResendStrengthScore();    // the other games ask again, but Axe of Fury's machine doesn't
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

    // The reload key works everywhere. Spots are only saved outside the arcades.
    void UpdateKeys(bool outside)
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
        else if (place && outside && !IsPlacing())
        {
            LOG("Spot key pressed.");
            if (CabinetManager::IsPlaying())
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

void UpdateStreetCabinets(bool arcadeIdle)
{
    if (g_IsEnhanced || !CabinetManager::IsAvailable())
        return;

    if (!g_ConfigLoaded)
    {
        g_Config = LoadCabinetConfig();
        g_ConfigLoaded = true;
    }

    UpdateBlips();
    UpdateKeys(arcadeIdle);

    // The arcades run the manager themselves, so ours has to be gone first.
    if (!arcadeIdle)
    {
        CancelPlacement();
        StopRunning("an arcade is being used");
        ForgetVisit();
        return;
    }

    UpdatePlacing();

    // No cabinets appear while a spot is being chosen, so that the floor stays as it is.
    if (!CabinetManager::IsRunning())
    {
        if (!IsPlacing())
            SearchForGroup();
    }
    else if (DistanceFromRunning() > STOP_DISTANCE)
    {
        StopRunning("the player left");
        ForgetVisit();
    }
    else if (!CabinetManager::Update())
    {
        OldMachines::Restore();
        g_WaitForPlayerToLeave = true;
    }
    else
    {
        HideOldMachines();
        if (!IsPlacing())
            CheckLateArrivals();
    }
}
