#pragma once

#include "CabinetConfig.hpp"

// Choosing where a new cabinet goes: a see-through copy stands in front of the player until they
// accept (left mouse, or A on a controller) or cancel (right mouse, or B).

// The footprint of a cabinet model relative to its origin, with the model loaded if it can be.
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
    CabinetEntry Entry;
    const char* ReplacesModel = nullptr; // set if the cabinet stands where an old machine is
};

bool StartPlacement(const CabinetConfig& config);

// Call every frame, whether or not a placement is in progress. result is filled in when ACCEPTED.
ePlacement UpdatePlacement(const CabinetConfig& config, PlacementResult& result);

bool IsPlacing();
void CancelPlacement();

// A message above the map.
void Notify(const char* message);
