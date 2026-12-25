#pragma once

#include <cstdint>
#include <vector>

namespace shufflefx::gui
{

/** Why the reels move (D-145). */
enum class Motion
{
    none,      ///< the machine shows the new chain at once: undo, seed load, edits
    instant,   ///< the lever with INSTANT on: a second, all reels, the spread the draft had
    lever,     ///< the lever: the long spin whose last two reels crawl to a stop
    single     ///< one reel by itself: re-rolled or just added
};

/** How one reel gets to its new face. */
struct ReelStop
{
    double milliseconds = 0.0;   ///< from the start of the spin until it stands
    int faces = 0;               ///< how many faces pass the window
    bool slow = false;           ///< one of the last two of a long spin: brakes long, glows, then pops
    double glowFrom = 0.0;       ///< when the glow starts: as the reel before it stops
};

/** The stops of a spin of `reels` reels, left to right. Pure numbers, so a test can read them. */
std::vector<ReelStop> planSpin (Motion motion, int reels);

/** How far a reel is, 0 to 1, after `t` (0 to 1) of its time. A slow stop brakes longer. */
double reelEase (double t, bool slow) noexcept;

/** The size of a face after it has stopped, `milliseconds` ago: 1, up to 1.24, back to 1. */
double popScale (double milliseconds, bool slow) noexcept;
double popLength (bool slow) noexcept;

/** The module a face of the drum shows while it passes: the same one every time for the same place, so the
    faces above and below a standing reel do not change under the user. */
int fillerFace (std::uint32_t reel, int face, int count) noexcept;

} // namespace shufflefx::gui
