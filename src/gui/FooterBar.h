#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace shufflefx::gui
{

/** The footer (handoff 1): KETTE n/5, the budget as ten segments with its numbers, and the host's sample
    rate and latency on the right. There is no language switch: the Faderhaus app chooses (D-138). */
class FooterBar final : public juce::Component
{
public:
    /** Glue is always there and is not one of the modules the chain counts (DESIGN.md 7.1). */
    void setChain (const Recipe& recipe, const Overrides& stored);
    void setHostInfo (double sampleRate, int latencySamples);

    int getModuleCount() const noexcept { return moduleCount; }
    int getBudgetSegments() const noexcept;
    bool isOverBudget() const noexcept { return budgetUsed > budgetTotal; }

    /** "48.0 kHz" and "LATENCY 252 SMP · 5.25 ms" (in German with a comma and "LATENZ"), or "NOT CONNECTED" before the host prepared us. */
    juce::String rateText() const;
    juce::String latencyText() const;

    static constexpr int budgetSegments = 10;

    void paint (juce::Graphics&) override;

private:
    int moduleCount = 0;
    std::uint32_t budgetUsed = 0, budgetTotal = 1;
    double sampleRate = 0.0;
    int latencySamples = 0;
};

} // namespace shufflefx::gui
