#pragma once

#include "Common.hpp"
#include <string>

// The street cabinets, as listed in ArcadeSP-cabinets.ini in the game folder.

// A game the arcade cabinet manager can run.
struct CabinetGame
{
    const char* Name;
    int Type;        // the manager's number for it
    uint32_t Model;  // used for working out where the cabinet goes
    uint32_t Script; // runs while the game is being played
    int Colour;      // default map icon colour
};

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
    std::vector<uint32_t> Hide; // possible models of a listed old machine to hide; empty if there is none
    Vector3 HideAt{};
    bool Fixed = false; // the listed machine is part of the scenery, so don't wait to find it
    uint32_t Room = 0; // interior room, for cabinets indoors
};

struct CabinetConfig
{
    bool MapIcons = true;
    KeyCombo PlaceKey;
    KeyCombo ReloadKey;
    std::map<const CabinetGame*, int> Colours;
    std::vector<CabinetEntry> Cabinets;
    int Spots = 0;   // entries with no game yet
    int Skipped = 0; // entries with mistakes in them

    int ColourOf(const CabinetGame* game) const
    {
        const auto found = Colours.find(game);
        return found != Colours.end() ? found->second : game->Colour;
    }
};

// A decorative machine, hidden when a cabinet overlaps it.
struct OldMachineModel
{
    const char* Name;
    uint32_t Model;
};

extern const std::vector<OldMachineModel> g_OldMachineModels;

// Whether an object with this model is one of this game's cabinets.
bool IsModelOfGame(const CabinetGame& game, uint32_t model);

// The game whose cabinet this model is, or nullptr.
const CabinetGame* GameOfModel(uint32_t model);

// Reads the config file, writing the default one first if there is none.
CabinetConfig LoadCabinetConfig();

// Adds an empty spot to the end of the config file, leaving the rest of the file alone. Sets name to the
// new section's. False if it can't be written.
bool AppendSpot(const CabinetEntry& entry, std::string& name);
