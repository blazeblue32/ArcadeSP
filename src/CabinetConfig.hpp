#pragma once

#include "Common.hpp"
#include <string>

// The street cabinets, as listed in ArcadeSP-cabinets.ini in the game folder.

// A game the arcade cabinet manager can run.
struct CabinetGame
{
    const char* Name;
    int Type;        // the manager's number for it
    uint32_t Model;  // used for placing and previewing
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
    std::vector<uint32_t> Replaces; // models of the old machine; empty if there is none
    Vector3 ReplacesAt{};
    uint32_t Room = 0; // interior room, only for cabinets that replace nothing
};

struct CabinetConfig
{
    bool MapIcons = true;
    KeyCombo PlaceKey;
    KeyCombo ReloadKey;
    const CabinetGame* NewMachineGame = nullptr;
    std::map<const CabinetGame*, int> Colours;
    std::vector<CabinetEntry> Cabinets;
    int Skipped = 0; // entries with mistakes in them

    int ColourOf(const CabinetGame* game) const
    {
        const auto found = Colours.find(game);
        return found != Colours.end() ? found->second : game->Colour;
    }
};

// A decorative machine the placement key recognises.
struct OldMachineModel
{
    const char* Name;
    uint32_t Model;
};

extern const std::vector<OldMachineModel> g_OldMachineModels;

// Whether an object with this model is one of this game's cabinets.
bool IsModelOfGame(const CabinetGame& game, uint32_t model);

// Reads the config file, writing the default one first if there is none.
CabinetConfig LoadCabinetConfig();

// Adds a cabinet to the end of the config file under a new name, leaving the rest of the file alone.
// replacesModel is the old machine's model name, or nullptr. Returns false if the file can't be written.
bool AppendCabinet(const CabinetConfig& config, const CabinetEntry& entry, const char* replacesModel);
