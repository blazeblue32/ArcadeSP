#pragma once

#include "CabinetConfig.hpp"

// Saving a spot for a new cabinet: a disc marks the floor, starting in front of the player, who holds
// still while moving it (WASD, or the left stick) and turning it (Q and E, or LB and RB), until they
// accept (left mouse, or A on a controller) or cancel (right mouse, or B). A line from the disc shows
// where the cabinet's front will face.

enum class ePlacement
{
    INACTIVE,
    CHOOSING,
    ACCEPTED,
    CANCELLED
};

bool StartPlacement();

// Call every frame, whether or not a placement is in progress. result, an entry with no game, is filled
// in when ACCEPTED.
ePlacement UpdatePlacement(CabinetEntry& result);

bool IsPlacing();
void CancelPlacement();

// A message above the map.
void Notify(const char* message);
