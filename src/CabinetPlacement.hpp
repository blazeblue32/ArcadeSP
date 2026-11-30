#pragma once

#include "CabinetConfig.hpp"

// Saving a spot for a new cabinet: a disc marks the floor, starting in front of the player, who holds
// still while moving it (WASD, or the left stick) and turning it (Q and E, or LB and RB), until they
// accept (left mouse, or A on a controller) or cancel (right mouse, or B). A line from the disc shows
// where the cabinet's front will face.

// The footprint of a cabinet model relative to its origin.
struct CabinetShape
{
    float Width = 0.0f;
    float Depth = 0.0f;
    float CentreX = 0.0f;
    float CentreY = 0.0f;
    float Bottom = 0.0f;
};

bool LoadCabinetModel(uint32_t model);
CabinetShape GetCabinetShape(uint32_t model);

// Where the model's origin goes so that the middle of its base is at the given position.
Vector3 CabinetOrigin(const CabinetShape& shape, const Vector3& position, float heading);

enum class ePlacement
{
    INACTIVE,
    CHOOSING,
    ACCEPTED,
    CANCELLED
};

struct PlacementResult
{
    CabinetEntry Entry; // with no game
    const char* ReplacesModel = nullptr; // set if the spot is where an old machine is
};

bool StartPlacement();

// Call every frame, whether or not a placement is in progress. result is filled in when ACCEPTED.
ePlacement UpdatePlacement(const CabinetConfig& config, PlacementResult& result);

bool IsPlacing();
void CancelPlacement();

// A message above the map.
void Notify(const char* message);
