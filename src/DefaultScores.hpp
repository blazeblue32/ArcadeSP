#pragma once

#include "CabinetConfig.hpp"

// The games' number for the Street Crimes table, whose names also carry the colour they are shown in.
constexpr int STREET_CRIMES_TABLE = 0;

// The mod's own number for Axe of Fury, which keeps a single score and no table in the games.
constexpr int AXE_OF_FURY_TABLE = 13;

// The score tables every game starts with, by the games' number for each.
std::map<int, ScoreTable> DefaultScoreTables();

// The game a table number belongs to.
const char* ScoreGameName(int board);
