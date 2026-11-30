#include "CabinetPlacement.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr float SPOT_DISTANCE = 1.0f;   // from the player to where the spot starts, room for an upright cabinet
    constexpr float MAX_DISTANCE = 3.0f;    // how far from the player the spot can be moved
    constexpr float SPOT_SIZE = 0.9f;
    constexpr float FRONT_LENGTH = 0.75f;   // the line showing where the cabinet's front faces
    constexpr float MOVE_SPEED = 0.5f;      // metres per second
    constexpr float TURN_SPEED = 45.0f;     // degrees per second
    constexpr float DEAD_ZONE = 0.15f;
    constexpr float PED_HEIGHT = 1.0f;      // from the floor to a standing player's coordinates
    constexpr float REPLACE_DISTANCE = 1.0f; // an old machine this close to the spot gets noted
    constexpr float SAME_SPOT = 0.45f;
    constexpr int RELEASE_MS = 500;         // keep the buttons blocked this long afterwards
    constexpr float DEGREES = 0.0174532925f;

    // Controls
    constexpr int INPUT_ATTACK = 24;
    constexpr int INPUT_AIM = 25;
    constexpr int INPUT_MOVE_LR = 30;
    constexpr int INPUT_MOVE_UD = 31;
    constexpr int INPUT_PICKUP = 38; // E
    constexpr int INPUT_COVER = 44;  // Q
    constexpr int INPUT_FRONTEND_ACCEPT = 201;
    constexpr int INPUT_FRONTEND_CANCEL = 202;
    constexpr int INPUT_FRONTEND_LB = 205;
    constexpr int INPUT_FRONTEND_RB = 206;

    // Walking, everything the spot's own buttons would otherwise do, and the cabinets' own prompt.
    constexpr int BLOCKED_CONTROLS[] = {
        21, 22, 23, INPUT_ATTACK, INPUT_AIM, INPUT_MOVE_LR, INPUT_MOVE_UD, 32, 33, 34, 35, 36, 37, INPUT_PICKUP, INPUT_COVER, 45, 47, 51, 52, 68, 69, 70, 75, 140, 141, 142, 143, 176, 177,
        INPUT_FRONTEND_ACCEPT, INPUT_FRONTEND_CANCEL, INPUT_FRONTEND_LB, INPUT_FRONTEND_RB, 257, 263, 264
    };

    struct
    {
        bool Active = false;
        int BlockUntil = 0;
        Vector3 Position{}; // the middle of the spot; its height follows the floor
        float Heading = 0.0f;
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

    float Stick(int control)
    {
        const float value = PAD::GET_DISABLED_CONTROL_NORMAL(0, control);
        return std::abs(value) < DEAD_ZONE ? 0.0f : value;
    }

    // Moves and turns the spot with this frame's input. Moving is relative to where the camera faces.
    void MoveSpot(const Vector3& player)
    {
        const float seconds = std::min(MISC::GET_FRAME_TIME(), 0.1f);
        auto& position = g_Placement.Position;

        float across = Stick(INPUT_MOVE_LR);
        float ahead = -Stick(INPUT_MOVE_UD);
        const float length = std::hypot(across, ahead);
        if (length > 1.0f)
        {
            across /= length;
            ahead /= length;
        }

        const float camera = CAM::GET_FINAL_RENDERED_CAM_ROT(2).z * DEGREES;
        position.x += (across * std::cos(camera) - ahead * std::sin(camera)) * MOVE_SPEED * seconds;
        position.y += (across * std::sin(camera) + ahead * std::cos(camera)) * MOVE_SPEED * seconds;

        const float distance = std::hypot(position.x - player.x, position.y - player.y);
        if (distance > MAX_DISTANCE)
        {
            position.x = player.x + (position.x - player.x) * MAX_DISTANCE / distance;
            position.y = player.y + (position.y - player.y) * MAX_DISTANCE / distance;
        }

        const bool keyboard = PAD::IS_USING_KEYBOARD_AND_MOUSE(2);
        const int group = keyboard ? 0 : 2;
        int turn = 0;
        if (PAD::IS_DISABLED_CONTROL_PRESSED(group, keyboard ? INPUT_COVER : INPUT_FRONTEND_LB))
            turn++;
        if (PAD::IS_DISABLED_CONTROL_PRESSED(group, keyboard ? INPUT_PICKUP : INPUT_FRONTEND_RB))
            turn--;
        g_Placement.Heading = std::fmod(g_Placement.Heading + turn * TURN_SPEED * seconds + 360.0f, 360.0f);

        const float feet = player.z - PED_HEIGHT;
        float ground = 0.0f;
        position.z = MISC::GET_GROUND_Z_FOR_3D_COORD(position.x, position.y, player.z, &ground, FALSE, FALSE) && std::abs(ground - feet) < 1.0f ? ground : feet;
    }

    // A flat disc on the floor at the spot, with a line towards the side the cabinet's front will be on.
    void DrawSpot()
    {
        const auto& position = g_Placement.Position;
        GRAPHICS::DRAW_MARKER(1, position.x, position.y, position.z, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, SPOT_SIZE, SPOT_SIZE, 0.1f, 80, 200, 255, 150, FALSE, FALSE, 2, FALSE, NULL, NULL, FALSE);

        const float heading = g_Placement.Heading * DEGREES;
        const float x = position.x + std::sin(heading) * FRONT_LENGTH;
        const float y = position.y - std::cos(heading) * FRONT_LENGTH;
        const float z = position.z + 0.15f;
        GRAPHICS::DRAW_LINE(position.x, position.y, z, x, y, z, 255, 220, 0, 255);
        GRAPHICS::DRAW_MARKER(28, x, y, z, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.05f, 0.05f, 0.05f, 255, 220, 0, 220, FALSE, FALSE, 2, FALSE, NULL, NULL, FALSE);
    }

    void ShowHelp(bool oldMachine)
    {
        const char* text;
        if (PAD::IS_USING_KEYBOARD_AND_MOUSE(2))
            text = oldMachine ? "WASD: move. Q / E: turn. Left mouse: save, noting this machine. Right mouse: cancel."
                              : "WASD: move. Q / E: turn. Left mouse: save. Right mouse: cancel.";
        else
            text = oldMachine ? "Left stick: move. LB / RB: turn. A: save, noting this machine. B: cancel."
                              : "Left stick: move. LB / RB: turn. A: save. B: cancel.";

        HUD::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
        HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(text);
        HUD::END_TEXT_COMMAND_DISPLAY_HELP(0, FALSE, FALSE, -1);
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

    // It starts in front of the player, with a cabinet's front towards them.
    const auto player = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    const auto forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(ped);
    g_Placement.Position = {player.x + forward.x * SPOT_DISTANCE, player.y + forward.y * SPOT_DISTANCE, player.z - PED_HEIGHT};
    g_Placement.Heading = ENTITY::GET_ENTITY_HEADING(ped);
    g_Placement.Active = true;
    LOGF("Choosing a spot, starting at %.3f, %.3f, heading %.1f.", g_Placement.Position.x, g_Placement.Position.y, g_Placement.Heading);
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

    MoveSpot(ENTITY::GET_ENTITY_COORDS(ped, TRUE));
    DrawSpot();

    Vector3 oldCoords{};
    const char* oldModel = FindOldMachine(config, g_Placement.Position, oldCoords);
    ShowHelp(oldModel != nullptr);

    if (!Pressed(INPUT_ATTACK, INPUT_FRONTEND_ACCEPT))
        return ePlacement::CHOOSING;

    result = {};
    result.Entry.Position = g_Placement.Position;
    result.Entry.Heading = g_Placement.Heading;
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
