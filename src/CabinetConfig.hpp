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

// A place in one of the games' score tables.
struct ScoreEntry
{
    uint32_t Name = 0; // three letters or digits, six bits each, the first in the lowest
    int Score = 0;     // 0 for a blank place
};

constexpr int SCORE_PLACES = 10;
using ScoreTable = std::array<ScoreEntry, SCORE_PLACES>;

// A place as the config file writes it, such as "ABC 5000". A name can carry a number too, as in "ABC:2 50":
// Street Crimes keeps the colour it shows the name in there. A number of 0 is only written if asked for.
std::string ScoreText(const ScoreEntry& entry, bool writeZero = false);

// Reads a place written like that. False, leaving the entry alone, if it isn't understood.
bool ParseScoreText(const std::string& text, ScoreEntry& entry);

// Adds the score tables in the config file, by the games' number for each. False if there is a config file
// but it can't be read.
bool ReadScoreTables(std::map<int, ScoreTable>& tables);

// Puts tables in the config file, each where it is now or else at the end, leaving the rest of the file as it
// is. Writes the default config file first if there is none. False if it can't be written.
bool WriteScoreTables(const std::map<int, ScoreTable>& tables);

// Reads the config file, writing the default one first if there is none.
CabinetConfig LoadCabinetConfig();

// Adds an empty spot to the end of the config file, leaving the rest of the file alone. Sets name to the
// new section's. False if it can't be written.
bool AppendSpot(const CabinetEntry& entry, std::string& name);
