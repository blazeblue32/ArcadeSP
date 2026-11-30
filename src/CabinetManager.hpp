#pragma once

#include "CabinetGames.hpp"
#include <string>

// Runs the game's own arcade cabinet manager, am_mp_arc_cab_manager, for cabinets anywhere. The manager
// only knows machine positions inside properties, so while it runs here its position lookup is replaced,
// in memory, with one that reads the positions this writes into its variables. Stopping it removes
// everything it made.

constexpr int MANAGER_SLOTS = 41;

// A cabinet for the manager to run.
struct CabinetSite
{
    std::string Name;
    const CabinetGame* Game = nullptr;
    Vector3 Position{}; // the middle of the cabinet's base, on the floor
    float Heading = 0.0f;
    Interior InteriorId = 0; // for cabinets indoors
    Hash Room = 0;
};

namespace CabinetManager
{
    // False, with the reason in the log, if it couldn't be started. Cabinets that don't fit are left out.
    bool Start(const std::vector<CabinetSite>& sites);

    // Call every frame while running. False once the manager has ended by itself, which also cleans up.
    bool Update();

    // Asks the manager to quit, then cleans up. Does nothing if it isn't running.
    void Stop(const char* reason);

    bool IsRunning();

    // Whether a game is being played.
    bool IsPlaying();

    // False once the game's manager has been found not to be the one this was written for.
    bool IsAvailable();
}
