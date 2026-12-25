#pragma once

#include "core/Recipe.h"

#include <array>
#include <cstdint>
#include <functional>

/** Near-duplicate rejection for SHUFFLE (D-141).

    A seed always means the same sound; what this decides is only **which seed comes next**. The walk from
    `seed::nextForShuffle` is unpredictable, and unpredictable includes "almost what you just heard": two
    recipes with the same three modules of the same types are a different seed and the same idea. So the
    processor tries a few candidates along the walk and takes the first whose fingerprint is far enough from
    the last few results.

    Deterministic: the candidates are the same walk, the fingerprints are pure functions of the recipes, and
    the history is the instance's own list of what it played. */
namespace shufflefx::variety
{

/** A recipe reduced to what the ear recognises first: which modules, of which type, and which colour
    effects. Up to 24 tokens, sorted, no duplicates. */
struct Fingerprint
{
    std::array<std::uint16_t, 24> tokens {};
    int count = 0;

    bool operator== (const Fingerprint&) const = default;
};

Fingerprint of (const Recipe& recipe) noexcept;

/** 0 = the same idea, 1 = nothing in common (Jaccard distance on the tokens). */
double distance (const Fingerprint& a, const Fingerprint& b) noexcept;

/** How far a candidate must be from each of the last results to count as new. */
inline constexpr double minimumDistance = 0.5;

/** How many past results are compared, and how many candidates are tried before the most distant one is
    taken anyway. */
inline constexpr int historyLength = 8;
inline constexpr int maxCandidates = 16;

/** The last results of this instance, newest last. */
class History
{
public:
    void add (const Fingerprint& f) noexcept;
    void clear() noexcept { size = 0; }

    /** Smallest distance from `f` to any entry, or 1 when empty. */
    double nearest (const Fingerprint& f) const noexcept;

    int getSize() const noexcept { return size; }

    bool operator== (const History&) const = default;

private:
    std::array<Fingerprint, historyLength> entries {};
    int size = 0, next = 0;
};

/** The next seed for SHUFFLE: walks on from `current` along `seed::nextForShuffle` and takes the first
    candidate whose fingerprint is at least `minimumDistance` from every entry of `history`, or the most
    distant of `maxCandidates`. Adds the chosen fingerprint to the history (seeding it with `current` when
    it is empty). `fingerprintFor` turns a candidate seed into the fingerprint of what it would play. */
std::uint32_t pickNext (std::uint32_t current, History& history,
                        const std::function<Fingerprint (std::uint32_t)>& fingerprintFor);

} // namespace shufflefx::variety
