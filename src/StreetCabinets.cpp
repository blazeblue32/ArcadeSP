#include "StreetCabinets.hpp"
#include "CabinetConfig.hpp"
#include "CabinetManager.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>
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
        Interior InteriorId = 0;
        Hash Room = 0;
    };

    CabinetConfig g_Config;
    bool g_ConfigLoaded = false;

    std::vector<int> g_Running;    // the entries the manager is running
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
        for (int i : g_Running)
            nearest = std::min(nearest, DistanceFromPlayer(g_Config.Cabinets[i].Position));

        return nearest;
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
        for (int i : g_Running)
            slotsUsed += g_Config.Cabinets[i].Game->Slots;

        for (int i = 0; i < static_cast<int>(g_Config.Cabinets.size()); i++)
        {
            const auto& entry = g_Config.Cabinets[i];
            const bool running = std::find(g_Running.begin(), g_Running.end(), i) != g_Running.end();
            Found found;
            if (running || g_LateArrivals.contains(i) || slotsUsed + entry.Game->Slots > MANAGER_SLOTS || Distance(entry.Position, g_Anchor) > GROUP_RADIUS || !TryFind(i, found))
                continue;

            g_LateArrivals.insert(i);
            LOGF("[%s] can be shown now.", entry.Name.c_str());
            CabinetManager::Stop("restarting with more cabinets");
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
            g_Running = candidate;
        else
            g_WaitForPlayerToLeave = true;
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

    // The arcades run the manager themselves, so ours has to be gone first.
    if (!arcadeIdle)
    {
        CabinetManager::Stop("an arcade is being used");
        ForgetVisit();
        return;
    }

    if (!CabinetManager::IsRunning())
    {
        SearchForGroup();
    }
    else if (DistanceFromRunning() > STOP_DISTANCE)
    {
        CabinetManager::Stop("the player left");
        ForgetVisit();
    }
    else if (!CabinetManager::Update())
    {
        g_WaitForPlayerToLeave = true;
    }
    else
    {
        CheckLateArrivals();
    }
}
