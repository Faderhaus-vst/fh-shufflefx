#include "gui/FooterBar.h"
#include "i18n/PbI18n.h"

#include "core/RecipeGenerator.h"
#include "gui/ModuleModel.h"
#include "gui/Paint.h"

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

juce::String decimal (double value, int places)
{
    // A decimal comma in German, a point in English.
    const auto text = juce::String (value, places);
    return pb::i18n::current() == pb::Language::german ? text.replaceCharacter ('.', ',') : text;
}

} // namespace

void FooterBar::setChain (const Recipe& recipe, const Overrides&)
{
    moduleCount = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
        if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
            ++moduleCount;

    budgetTotal = juce::jmax (1u, RecipeGenerator::limitsFor (recipe.mode).budget);
    budgetUsed = recipe.budgetUsed;
    repaint();
}

void FooterBar::setHostInfo (double rate, int latency)
{
    sampleRate = rate;
    latencySamples = latency;
    repaint();
}

int FooterBar::getBudgetSegments() const noexcept
{
    return juce::jlimit (0, budgetSegments,
                         juce::roundToInt (static_cast<double> (budgetUsed) / static_cast<double> (budgetTotal) * budgetSegments));
}

juce::String FooterBar::rateText() const
{
    return sampleRate > 0.0 ? decimal (sampleRate / 1000.0, 1) + " kHz" : pb::tr ("footer.notConnected");
}

juce::String FooterBar::latencyText() const
{
    if (sampleRate <= 0.0)
        return {};

    return pb::tr ("footer.latency", latencySamples, decimal (1000.0 * latencySamples / sampleRate, 2));
}

void FooterBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();

    g.setColour (col::footer);
    g.fillRect (area);
    g.setColour (col::keyDownRim);
    g.fillRect (area.withHeight (1.0f));
    g.setColour (col::footerLine);
    g.fillRect (area.withY (1.0f).withHeight (1.0f));

    const auto font = theme::monoFont (theme::size::fontFooter);
    const auto tracking = 0.95f;
    g.setFont (font);

    auto x = 16.0f;

    const auto text = [&] (const juce::String& s, juce::Colour colour)
    {
        const auto w = theme::trackedWidth (font, s, tracking);
        g.setColour (colour);
        theme::drawTracked (g, s, { x, 0.0f, w + 2.0f, area.getHeight() }, tracking, juce::Justification::left);
        x += w + tracking;
    };

    text (pb::tr ("footer.chain") + " ", col::textDim);
    text (juce::String (moduleCount) + "/" + juce::String (model::maxRackModules), col::textValue);
    x += 16.0f;

    text ("BUDGET", col::textDim);
    x += 7.0f;

    const auto lit = getBudgetSegments();

    for (int k = 0; k < budgetSegments; ++k)
    {
        g.setColour (k < lit ? (isOverBudget() ? col::clip : col::amber) : col::budgetOff);
        g.fillRoundedRectangle (x + static_cast<float> (k) * 10.0f, area.getCentreY() - 3.0f, 8.0f, 6.0f, 1.0f);
    }

    x += budgetSegments * 10.0f - 2.0f + 7.0f;
    text (juce::String (budgetUsed) + "/" + juce::String (budgetTotal), col::textValue);

    // The host's side, right-aligned: rate, a dot, latency.
    auto right = area.getRight() - 16.0f;
    const auto latency = latencyText();

    if (latency.isNotEmpty())
    {
        const auto w = theme::trackedWidth (font, latency, tracking);
        g.setColour (col::textDim);
        theme::drawTracked (g, latency, { right - w, 0.0f, w + 2.0f, area.getHeight() }, tracking, juce::Justification::left);
        right -= w + 16.0f;

        g.setColour (col::lineMid);
        g.fillEllipse (right - 3.0f, area.getCentreY() - 1.5f, 3.0f, 3.0f);
        right -= 3.0f + 16.0f;
    }

    const auto rate = rateText();
    const auto w = theme::trackedWidth (font, rate, tracking);
    g.setColour (col::textDim);
    theme::drawTracked (g, rate, { right - w, 0.0f, w + 2.0f, area.getHeight() }, tracking, juce::Justification::left);
}

} // namespace shufflefx::gui
