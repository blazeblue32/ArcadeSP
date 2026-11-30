#pragma once

#include <algorithm>
#include <cmath>

// The space a model takes up: a rectangle seen from above, and a height range.
struct Footprint
{
    float X = 0.0f; // the middle of the rectangle
    float Y = 0.0f;
    float HalfWidth = 0.0f;
    float HalfDepth = 0.0f;
    float Heading = 0.0f; // radians
    float Bottom = 0.0f;
    float Top = 0.0f;
};

// Whether two things take up some of the same space, by more than a touch. Seen from above they are
// rectangles, which are apart if there is a gap between them along the direction of one of their sides.
inline bool Overlaps(const Footprint& a, const Footprint& b)
{
    constexpr float TOUCH = 0.1f; // overlapping by less than this is only touching
    constexpr float MIN_SHARED_HEIGHT = 0.2f;
    constexpr float QUARTER_TURN = 1.570796327f;

    if (std::min(a.Top, b.Top) - std::max(a.Bottom, b.Bottom) < MIN_SHARED_HEIGHT)
        return false;

    for (float angle : {a.Heading, a.Heading + QUARTER_TURN, b.Heading, b.Heading + QUARTER_TURN})
    {
        const auto reach = [angle](const Footprint& area) {
            return area.HalfWidth * std::abs(std::cos(area.Heading - angle)) + area.HalfDepth * std::abs(std::sin(area.Heading - angle));
        };

        if (std::abs((b.X - a.X) * std::cos(angle) + (b.Y - a.Y) * std::sin(angle)) > reach(a) + reach(b) - TOUCH)
            return false;
    }

    return true;
}
