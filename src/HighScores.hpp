#pragma once

#include "CabinetConfig.hpp"

// The cabinet games' score tables, in the arcades and out in the world: one for each game, whichever cabinet
// is played. The games ask an online server for a table by its number, and send it every place they set.
// This stands in for the server, keeping the tables in ArcadeSP-cabinets.ini. Every game has one there: a
// missing one is put back with the game's own starting scores, so deleting one resets that game.
namespace HighScores
{
    // Adds to the config file the table of every game that has none there.
    void AddMissing();

    // The table a game is asking for, as the config file has it now.
    ScoreTable Table(int board);

    // A game setting one place in a table. Places count from 0.
    void Set(int board, int place, uint32_t name, int score);

    // Writes any tables changed since the last call to the config file.
    void Save();
}
