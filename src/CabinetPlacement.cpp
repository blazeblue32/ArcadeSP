#include "CabinetPlacement.hpp"
#include <natives.h>
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int LOAD_TIMEOUT_MS = 10000;
    constexpr float GAP = 0.6f;             // between the player and the front of the cabinet
    constexpr float PED_HEIGHT = 1.0f;      // from the floor to a standing player's coordinates
    constexpr float REPLACE_DISTANCE = 1.0f; // an old machine this close to the middle gets replaced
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
        const CabinetGame* Game = nullptr;
        CabinetShape Shape;
        Object Preview = 0;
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

    void DeletePreview()
    {
        if (g_Placement.Preview && ENTITY::DOES_ENTITY_EXIST(g_Placement.Preview))
        {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_Placement.Preview, TRUE, TRUE);
            OBJECT::DELETE_OBJECT(&g_Placement.Preview);
        }

        g_Placement.Preview = 0;
    }

    void Finish()
    {
        DeletePreview();
        g_Placement.Active = false;
        g_Placement.BlockUntil = MISC::GET_GAME_TIMER() + RELEASE_MS;
    }

    // The old machine standing where the new cabinet would go, unless a listed cabinet already replaces it.
    const char* FindOldMachine(const CabinetConfig& config, const Vector3& position, Vector3& coords, Object& machine)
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
            machine = object;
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

bool StartPlacement(const CabinetConfig& config)
{
    const auto ped = PLAYER::PLAYER_PED_ID();
    if (g_Placement.Active)
        return false;

    if (ENTITY::IS_ENTITY_DEAD(ped, FALSE) || !PED::IS_PED_ON_FOOT(ped))
    {
        Notify("ArcadeSP: stand on foot to place a cabinet.");
        return false;
    }

    const auto game = config.NewMachineGame;
    if (!LoadCabinetModel(game->Model))
    {
        LOGF("Placement: the %s cabinet model did not load.", game->Name);
        Notify("ArcadeSP: the cabinet model did not load.");
        return false;
    }

    g_Placement.Game = game;
    g_Placement.Shape = GetCabinetShape(game->Model);
    g_Placement.Preview = 0;
    g_Placement.Active = true;
    LOGF("Placement started with %s.", game->Name);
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

    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_Placement.Game->Model);
    Finish();
    LOG("Placement cancelled.");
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

    // The cabinet's front faces the player, who is looking along its heading.
    const auto player = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    const float heading = ENTITY::GET_ENTITY_HEADING(ped);
    const auto forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(ped);
    const float distance = GAP + g_Placement.Shape.Depth / 2.0f;

    Vector3 position{player.x + forward.x * distance, player.y + forward.y * distance, player.z - PED_HEIGHT};
    float ground = 0.0f;
    if (MISC::GET_GROUND_Z_FOR_3D_COORD(position.x, position.y, player.z, &ground, FALSE, FALSE) && std::abs(ground - position.z) < 1.0f)
        position.z = ground;

    const auto origin = CabinetOrigin(g_Placement.Shape, position, heading);
    const Interior interior = INTERIOR::GET_INTERIOR_FROM_ENTITY(ped);
    const Hash room = INTERIOR::GET_ROOM_KEY_FROM_ENTITY(ped);

    if (!g_Placement.Preview || !ENTITY::DOES_ENTITY_EXIST(g_Placement.Preview))
    {
        g_Placement.Preview = OBJECT::CREATE_OBJECT_NO_OFFSET(g_Placement.Game->Model, origin.x, origin.y, origin.z, FALSE, FALSE, FALSE, 0);
        if (ENTITY::DOES_ENTITY_EXIST(g_Placement.Preview))
        {
            ENTITY::SET_ENTITY_COLLISION(g_Placement.Preview, FALSE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(g_Placement.Preview, TRUE);
            ENTITY::SET_ENTITY_ALPHA(g_Placement.Preview, 150, FALSE);
        }
    }

    if (ENTITY::DOES_ENTITY_EXIST(g_Placement.Preview))
    {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_Placement.Preview, origin.x, origin.y, origin.z, FALSE, FALSE, FALSE);
        ENTITY::SET_ENTITY_HEADING(g_Placement.Preview, heading);
        if (interior)
            INTERIOR::FORCE_ROOM_FOR_ENTITY(g_Placement.Preview, interior, room);
    }

    // A flat disc on the floor under the cabinet.
    const float size = std::max(g_Placement.Shape.Width, g_Placement.Shape.Depth) + 0.2f;
    GRAPHICS::DRAW_MARKER(1, position.x, position.y, position.z, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, size, size, 0.1f, 80, 200, 255, 150, FALSE, FALSE, 2, FALSE, NULL, NULL, FALSE);

    Vector3 oldCoords{};
    Object oldMachine = 0;
    const char* oldModel = FindOldMachine(config, position, oldCoords, oldMachine);

    HUD::BEGIN_TEXT_COMMAND_DISPLAY_HELP("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(oldModel ? "Left mouse / A: replace this machine. Right mouse / B: cancel." : "Left mouse / A: place. Right mouse / B: cancel.");
    HUD::END_TEXT_COMMAND_DISPLAY_HELP(0, FALSE, FALSE, -1);

    if (!Pressed(INPUT_ATTACK, INPUT_FRONTEND_ACCEPT))
        return ePlacement::CHOOSING;

    result = {};
    result.Entry.Game = g_Placement.Game;
    result.Entry.Position = position;
    result.Entry.Heading = heading;
    if (oldModel)
    {
        result.ReplacesModel = oldModel;
        result.Entry.ReplacesAt = oldCoords;
    }
    else if (interior)
    {
        result.Entry.Room = room;
    }

    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(g_Placement.Game->Model);
    Finish();
    return ePlacement::ACCEPTED;
}
