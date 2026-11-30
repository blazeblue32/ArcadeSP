#include "CabinetModel.hpp"
#include <natives.h>
#include <cmath>

namespace
{
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr float DEGREES = 0.0174532925f;
}

bool LoadCabinetModel(uint32_t model)
{
    if (!STREAMING::IS_MODEL_IN_CDIMAGE(model))
        return false;

    const int requested = MISC::GET_GAME_TIMER();
    while (!STREAMING::HAS_MODEL_LOADED(model))
    {
        if (MISC::GET_GAME_TIMER() - requested >= LOAD_TIMEOUT_MS)
            return false;

        STREAMING::REQUEST_MODEL(model);
        WAIT(0);
    }

    return true;
}

CabinetShape GetCabinetShape(uint32_t model)
{
    Vector3 min{}, max{};
    MISC::GET_MODEL_DIMENSIONS(model, &min, &max);
    return {max.x - min.x, max.y - min.y, max.z - min.z, (min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f, min.z};
}

Vector3 CabinetOrigin(const CabinetShape& shape, const Vector3& position, float heading)
{
    const float sine = std::sin(heading * DEGREES);
    const float cosine = std::cos(heading * DEGREES);
    return {position.x - (shape.CentreX * cosine - shape.CentreY * sine), position.y - (shape.CentreX * sine + shape.CentreY * cosine), position.z - shape.Bottom};
}
