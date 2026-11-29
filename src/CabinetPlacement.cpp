#include "CabinetPlacement.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr float SPOT_DISTANCE = 1.0f;   // from the player to the middle of the spot, room for an upright cabinet
    constexpr float SPOT_SIZE = 0.9f;
    constexpr float PED_HEIGHT = 1.0f;      // from the floor to a standing player's coordinates
    constexpr float REPLACE_DISTANCE = 1.0f; // an old machine this close to the spot gets noted
    constexpr float SAME_SPOT = 0.45f;
    constexpr int RELEASE_MS = 500;         // keep the buttons blocked this long afterwards
    constexpr float DEGREES = 0.0174532925f;

    // Controls
    constexpr int INPUT_ATTACK = 24;
    constexpr int INPUT_AIM = 25;
    constexpr int INPUT_FRONTEND_ACCEPT = 201;
    constexpr int INPUT_FRONTEND_CANCEL = 202;

    // Everything the accept and cancel buttons would otherwise do, plus the cabinets' own prompt.
    constexpr int BLOCKED_CONTROLS[] = {
        21, 22, 23, INPUT_ATTACK, INPUT_AIM, 36, 44, 45, 47, 51, 52, 68, 69, 70, 75, 140, 141, 142, 143, 176, 177, INPUT_FRONTEND_ACCEPT, INPUT_FRONTEND_CANCEL, 257, 263, 264
    };

    struct
    {
        bool Active = false;
        int BlockUntil = 0;
    } g_Placement;

    void BlockControls()
    {
        for (int control : BLOCKED_CONTROLS)
        {
            PAD::DISABLE_CONTROL_ACTION(0, control, TRUE);
            PAD::DISABLE_CONTROL_ACTION(2, control, TRUE);
        }

        PLAYER::DISABLE_PLAYER_FIRING(PLAYER::PLAYER_ID(), TRUE);
    }

    bool Pressed(int mouseControl, int padControl)
    {
        if (PAD::IS_USING_KEYBOARD_AND_MOUSE(2))
            return PAD::IS_DISABLED_CONTROL_JUST_PRESSED(0, mouseControl);

        return PAD::IS_DISABLED_CONTROL_JUST_PRESSED(2, padControl);
    }

    void Finish()
    {
        g_Placement.Active = false;
        g_Placement.BlockUntil = MISC::GET_GAME_TIMER() + RELEASE_MS;
    }

    // The old machine standing at the spot, unless a listed cabinet already replaces it.
    const char* FindOldMachine(const CabinetConfig& config, const Vector3& position, Vector3& coords)
    {
        const char* found = nullptr;
        float nearest = REPLACE_DISTANCE;
        for (const auto& old : g_OldMachineModels)
        {
            const Object object = OBJECT::GET_CLOSEST_OBJECT_OF_TYPE(position.x, position.y, position.z + 0.5f, 1.5f, old.Model, FALSE, FALSE, FALSE);
            if (!ENTITY::DOES_ENTITY_EXIST(object))
                continue;

            const auto at = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            const float distance = std::hypot(at.x - position.x, at.y - position.y);
            if (distance >= nearest || std::abs(at.z - position.z) > 1.5f)
                continue;

            const bool taken = std::any_of(config.Cabinets.begin(), config.Cabinets.end(), [&](const CabinetEntry& entry) {
                return !entry.Replaces.empty() && std::hypot(at.x - entry.ReplacesAt.x, at.y - entry.ReplacesAt.y) < SAME_SPOT && std::abs(at.z - entry.ReplacesAt.z) < SAME_SPOT;
            });
            if (taken)
                continue;

            found = old.Name;
            nearest = distance;
            coords = at;
        }

        return found;
    }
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
    return {max.x - min.x, max.y - min.y, (min.x + max.x) / 2.0f, (min.y + max.y) / 2.0f, min.z};
}

Vector3 CabinetOrigin(const CabinetShape& shape, const Vector3& position, float heading)
{
    const float sine = std::sin(heading * DEGREES);
    const float cosine = std::cos(heading * DEGREES);
    return {position.x - (shape.CentreX * cosine - shape.CentreY * sine), position.y - (shape.CentreX * sine + shape.CentreY * cosine), position.z - shape.Bottom};
}

void Notify(const char* message)
{
    HUD::BEGIN_TEXT_COMMAND_THEFEED_POST("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(message);
    HUD::END_TEXT_COMMAND_THEFEED_POST_TICKER(FALSE, FALSE);
}

bool StartPlacement()
{
    const auto ped = PLAYER::PLAYER_PED_ID();
    if (g_Placement.Active)
        return false;

    if (ENTITY::IS_ENTITY_DEAD(ped, FALSE) || !PED::IS_PED_ON_FOOT(ped))
    {
        Notify("ArcadeSP: stand on foot to save a cabinet spot.");
        return false;
    }

    g_Placement.Active = true;
    LOG("Choosing a spot.");
    return true;
}

bool IsPlacing()
{
    return g_Placement.Active;
}

void CancelPlacement()
{
    if (!g_Placement.Active)
        return;

    Finish();
    LOG("Spot cancelled.");
}

ePlacement UpdatePlacement(const CabinetConfig& config, PlacementResult& result)
{
    if (!g_Placement.Active)
    {
        if (MISC::GET_GAME_TIMER() < g_Placement.BlockUntil)
            BlockControls();

        return ePlacement::INACTIVE;
    }

    BlockControls();

    const auto ped = PLAYER::PLAYER_PED_ID();
    if (ENTITY::IS_ENTITY_DEAD(ped, FALSE) || !PED::IS_PED_ON_FOOT(ped) || Pressed(INPUT_AIM, INPUT_FRONTEND_CANCEL))
    {
        CancelPlacement();
        return ePlacement::CANCELLED;
    }

    // A cabinet's front faces the player, who is looking along its heading.
    const auto player = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    const float heading = ENTITY::GET_ENTITY_HEADING(ped);
    const auto forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(ped);

    Vector3 position{player.x + forward.x * SPOT_DISTANCE, player.y + forward.y * SPOT_DISTANCE, player.z - PED_HEIGHT};
    float ground = 0.0f;
    if (MISC::GET_GROUND_Z_FOR_3D_COORD(position.x, position.y, player.z, &ground, FALSE, FALSE) && std::abs(ground - position.z) < 1.0f)
        position.z = ground;

    // A flat disc on the floor at the spot.
    GRAPHICS::DRAW_MARKER(1, position.x, position.y, position.z, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, SPOT_SIZE, SPOT_SIZE, 0.1f, 80, 200, 255, 150, FALSE, FALSE, 2, FALSE, NULL, NULL, FALSE);

    Vector3 oldCoords{};
    const char* oldModel = FindOldMachine(config, position, oldCoords);

    HUD::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(oldModel ? "Left mouse / A: save, noting this machine. Right mouse / B: cancel." : "Left mouse / A: save spot. Right mouse / B: cancel.");
    HUD::END_TEXT_COMMAND_DISPLAY_HELP(0, FALSE, FALSE, -1);

    if (!Pressed(INPUT_ATTACK, INPUT_FRONTEND_ACCEPT))
        return ePlacement::CHOOSING;

    result = {};
    result.Entry.Position = position;
    result.Entry.Heading = heading;
    if (oldModel)
    {
        result.ReplacesModel = oldModel;
        result.Entry.ReplacesAt = oldCoords;
    }
    else if (INTERIOR::GET_INTERIOR_FROM_ENTITY(ped))
    {
        result.Entry.Room = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(ped);
    }

    Finish();
    return ePlacement::ACCEPTED;
}
