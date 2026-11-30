#pragma once

// The footprint of a cabinet model relative to its origin.
struct CabinetShape
{
    float Width = 0.0f;
    float Depth = 0.0f;
    float Height = 0.0f;
    float CentreX = 0.0f;
    float CentreY = 0.0f;
    float Bottom = 0.0f;
};

bool LoadCabinetModel(uint32_t model);
CabinetShape GetCabinetShape(uint32_t model);

// Where the model's origin goes so that the middle of its base is at the given position.
Vector3 CabinetOrigin(const CabinetShape& shape, const Vector3& position, float heading);
