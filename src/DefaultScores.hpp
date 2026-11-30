#pragma once

#include "CabinetConfig.hpp"

// The score tables the games start with, which they fill a blank table with, by their number for each.
std::map<int, ScoreTable> DefaultScoreTables();

// The game a table number belongs to.
const char* ScoreGameName(int board);
