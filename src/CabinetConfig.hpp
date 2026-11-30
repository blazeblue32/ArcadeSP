#pragma once

#include "CabinetGames.hpp"
#include <string>

// The cabinets out in the world, as listed in ArcadeSP-cabinets.ini in the game folder.

struct KeyCombo
{
    DWORD Key = 0;
    bool Ctrl = false;
    bool Shift = false;
    bool Alt = false;
};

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
    bool MapIcons = true;
    KeyCombo PlaceKey;
    KeyCombo ReloadKey;
    std::map<const CabinetGame*, int> Colours; // map icon colours chosen in the file
    std::vector<CabinetEntry> Cabinets;
    int Spots = 0;   // entries with no game yet
    int Skipped = 0; // entries with mistakes in them

    int ColourOf(const CabinetGame* game) const
    {
        const auto found = Colours.find(game);
        return found != Colours.end() ? found->second : game->Colour;
    }
};

// Reads the config file, writing the default one first if there is none.
CabinetConfig LoadCabinetConfig();

// Adds an empty spot to the end of the config file, leaving the rest of the file alone. Sets name to the
// new section's. False if it can't be written.
bool AppendSpot(const CabinetEntry& entry, std::string& name);
