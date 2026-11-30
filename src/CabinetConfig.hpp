#pragma once

#include "CabinetGames.hpp"
#include <string>

// The cabinets out in the world, as listed in ArcadeSP-cabinets.ini in the game folder.

struct CabinetEntry
{
    std::string Name;
    const CabinetGame* Game = nullptr;
    Vector3 Position{}; // the middle of the cabinet's base, on the floor
    float Heading = 0.0f;
    std::vector<uint32_t> Hide; // possible models of a listed old machine at HideAt; empty if there is none
    Vector3 HideAt{};
    bool Fixed = false; // the listed machine is part of the scenery, so don't wait to find it
    uint32_t Room = 0; // interior room, for cabinets indoors
};

struct CabinetConfig
{
    std::vector<CabinetEntry> Cabinets;
    int Spots = 0;   // entries with no game yet
    int Skipped = 0; // entries with mistakes in them
};

// Reads the config file, writing the default one first if there is none.
CabinetConfig LoadCabinetConfig();
