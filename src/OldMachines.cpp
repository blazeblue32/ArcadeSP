#include "OldMachines.hpp"
#include "CabinetModel.hpp"
#include <natives.h>

namespace
{
    constexpr float MATCH_RADIUS = 0.45f; // old machines can be under 1 m apart
    constexpr int MAX_OBJECTS = 8192;
    constexpr float DEGREES = 0.0174532925f;

    struct OldMachineModel
    {
        const char* Name;
        uint32_t Model;
    };

    const OldMachineModel g_Models[] = {
        {"prop_arcade_01", "prop_arcade_01"_J},
        {"prop_arcade_02", "prop_arcade_02"_J},
        {"vw_prop_vw_arcade_01a", "vw_prop_vw_arcade_01a"_J},
        {"vw_prop_vw_arcade_02a", "vw_prop_vw_arcade_02a"_J},
        {"vw_prop_vw_arcade_02b", "vw_prop_vw_arcade_02b"_J},
        {"vw_prop_vw_arcade_02c", "vw_prop_vw_arcade_02c"_J},
        {"vw_prop_vw_arcade_02d", "vw_prop_vw_arcade_02d"_J},
        {"vw_prop_vw_arcade_03a", "vw_prop_vw_arcade_03a"_J},
        {"vw_prop_vw_arcade_03b", "vw_prop_vw_arcade_03b"_J},
        {"vw_prop_vw_arcade_03c", "vw_prop_vw_arcade_03c"_J},
        {"vw_prop_vw_arcade_03d", "vw_prop_vw_arcade_03d"_J}
    };

    // An old machine that has been hidden.
    struct Hidden
    {
        uint32_t Model = 0;
        Vector3 At{};
        float Radius = 0.0f;
    };

    std::vector<Hidden> g_Hidden;

    const OldMachineModel* Find(uint32_t model)
    {
        for (const auto& old : g_Models)
        {
            if (old.Model == model)
                return &old;
        }

        return nullptr;
    }

    // How far a model hide has to reach from a machine's origin. It may go by the model's middle, which
    // for the large machine is well above its origin.
    float HideRadius(uint32_t model)
    {
        Vector3 min{}, max{};
        MISC::GET_MODEL_DIMENSIONS(model, &min, &max);
        return std::max(MATCH_RADIUS, std::abs(min.z + max.z) / 2.0f + 0.25f);
    }

    bool IsHidden(uint32_t model, const Vector3& at)
    {
        return std::any_of(g_Hidden.begin(), g_Hidden.end(), [&](const Hidden& hidden) {
            return hidden.Model == model && MISC::GET_DISTANCE_BETWEEN_COORDS(hidden.At.x, hidden.At.y, hidden.At.z, at.x, at.y, at.z, TRUE) < MATCH_RADIUS;
        });
    }
}

namespace OldMachines
{
    Footprint FootprintOf(uint32_t model, const Vector3& origin, float heading)
    {
        const auto shape = GetCabinetShape(model);
        const float angle = heading * DEGREES;
        const float sine = std::sin(angle);
        const float cosine = std::cos(angle);

        Footprint area;
        area.X = origin.x + shape.CentreX * cosine - shape.CentreY * sine;
        area.Y = origin.y + shape.CentreX * sine + shape.CentreY * cosine;
        area.HalfWidth = shape.Width / 2.0f;
        area.HalfDepth = shape.Depth / 2.0f;
        area.Heading = angle;
        area.Bottom = origin.z + shape.Bottom;
        area.Top = area.Bottom + shape.Height;
        return area;
    }

    void Hide(const std::string& cabinet, uint32_t model, const Vector3& at, const char* why)
    {
        if (IsHidden(model, at))
            return;

        const Hidden hidden{model, at, HideRadius(model)};
        ENTITY::CREATE_MODEL_HIDE(at.x, at.y, at.z, hidden.Radius, model, TRUE);
        g_Hidden.push_back(hidden);

        const auto* known = Find(model);
        LOGF("[%s]: hiding %s within %.2f m of %.3f, %.3f, %.3f (%s).", cabinet.c_str(), known ? known->Name : "a listed model", hidden.Radius, at.x, at.y, at.z, why);
    }

    void HideOverlapped(const std::vector<Cabinet>& cabinets)
    {
        if (cabinets.empty())
            return;

        static int objects[MAX_OBJECTS];
        const int count = worldGetAllObjects(objects, MAX_OBJECTS);
        for (int i = 0; i < count; i++)
        {
            const Object object = objects[i];
            if (!ENTITY::DOES_ENTITY_EXIST(object))
                continue;

            const uint32_t model = ENTITY::GET_ENTITY_MODEL(object);
            if (!Find(model))
                continue;

            const auto at = ENTITY::GET_ENTITY_COORDS(object, FALSE);
            const auto area = FootprintOf(model, at, ENTITY::GET_ENTITY_HEADING(object));
            for (const auto& cabinet : cabinets)
            {
                if (Overlaps(cabinet.Area, area))
                    Hide(cabinet.Name, model, at, "under the cabinet");
            }
        }
    }

    void Restore()
    {
        if (g_Hidden.empty())
            return;

        for (const auto& hidden : g_Hidden)
            ENTITY::REMOVE_MODEL_HIDE(hidden.At.x, hidden.At.y, hidden.At.z, hidden.Radius, hidden.Model, FALSE);

        LOGF("Restored %d hidden machine(s).", static_cast<int>(g_Hidden.size()));
        g_Hidden.clear();
    }
}
