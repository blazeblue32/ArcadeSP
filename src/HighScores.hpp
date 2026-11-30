#pragma once

#include "CabinetConfig.hpp"

// The cabinet games' score tables, in the arcades and out in the world: one for each game, whichever cabinet
// is played. The games ask an online server for a table by its number, and send it every place they set.
// This stands in for the server. A table with nothing held is answered with blanks, which a game fills with
// its own built-in scores. Tables the player has changed are kept in ArcadeSP-cabinets.ini.
namespace HighScores
{
    // The table a game is asking for.
    ScoreTable Table(int board);

    // A game setting one place in a table. Places count from 0.
    void Set(int board, int place, uint32_t name, int score);

    // Writes any tables changed since the last call to the config file.
    void Save();

    // Forgets the tables held, so that they are read from the config file again.
    void Reload();
}
