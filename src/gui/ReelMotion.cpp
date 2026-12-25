#include "gui/ReelMotion.h"

#include <algorithm>
#include <cmath>

namespace shufflefx::gui
{

namespace
{

/** The CSS timing function: x runs evenly in time, y is the way covered. */
double cubicBezier (double x1, double y1, double x2, double y2, double x) noexcept
{
    const auto at = [] (double a, double b, double t)
    {
        const auto u = 1.0 - t;
        return 3.0 * u * u * t * a + 3.0 * u * t * t * b + t * t * t;
    };

    // Bisection: x is monotonic in t for control points inside 0..1, and twenty halvings are far below a pixel.
    double low = 0.0, high = 1.0;

    for (int i = 0; i < 24; ++i)
    {
        const auto mid = 0.5 * (low + high);
        (at (x1, x2, mid) < x ? low : high) = mid;
    }

    return at (y1, y2, 0.5 * (low + high));
}

} // namespace

std::vector<ReelStop> planSpin (Motion motion, int reels)
{
    std::vector<ReelStop> stops (static_cast<size_t> (std::max (0, reels)));

    if (motion == Motion::none)
        return stops;

    auto longSpin = 1000.0;

    for (int k = 0; k < reels; ++k)
    {
        auto& stop = stops[static_cast<size_t> (k)];

        if (motion == Motion::single)
        {
            stop = { 900.0, 15, false, 0.0 };
        }
        else if (motion == Motion::instant)
        {
            // At most a second and a half between the first and the last, however many there are.
            stop.milliseconds = 900.0 + k * std::min (380.0, 1520.0 / std::max (1, reels - 1));
            stop.faces = 5 + 10 * static_cast<int> (std::lround ((stop.milliseconds - 520.0) / 380.0));
        }
        else
        {
            const auto before = k > 0 ? longSpin : 0.0;

            stop.slow = k >= reels - 2;
            longSpin += ! stop.slow ? 380.0 : (k == reels - 1 ? 3000.0 : 2200.0);
            stop.milliseconds = longSpin;
            stop.faces = 5 + 10 * std::max (1, static_cast<int> (std::lround (longSpin / 480.0)));
            stop.glowFrom = before;
        }
    }

    return stops;
}

double reelEase (double t, bool slow) noexcept
{
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;

    return slow ? cubicBezier (0.33, 1.0, 0.6, 1.0, t) : cubicBezier (0.2, 0.75, 0.25, 1.03, t);
}

double popLength (bool slow) noexcept { return slow ? 520.0 : 260.0; }

double popScale (double milliseconds, bool slow) noexcept
{
    const auto t = milliseconds / popLength (slow);

    if (t <= 0.0 || t >= 1.0)
        return 1.0;

    // Up fast, back with a soft landing.
    const auto way = t < 0.35 ? std::sin (t / 0.35 * 1.5707963267948966)
                              : 0.5 + 0.5 * std::cos ((t - 0.35) / 0.65 * 3.141592653589793);
    return 1.0 + 0.24 * way;
}

int fillerFace (std::uint32_t reel, int face, int count) noexcept
{
    auto h = reel * 0x9E3779B1u ^ static_cast<std::uint32_t> (face) * 0x85EBCA77u;
    h = (h ^ (h >> 15)) * 0xC2B2AE3Du;
    h ^= h >> 13;
    return static_cast<int> (h % static_cast<std::uint32_t> (std::max (1, count)));
}

} // namespace shufflefx::gui
