#include "gui/AddModuleMenu.h"

#include "gui/Paint.h"
#include "i18n/PbI18n.h"

namespace shufflefx::gui
{

namespace col = theme::colour;
namespace size = theme::size;

namespace
{

constexpr int columns = 5;
constexpr float cardGap = 8.0f, cardHeight = 138.0f;
constexpr float symbolSize = 74.0f;

} // namespace

AddModuleMenu::AddModuleMenu (MachineArt& pictures) : art (pictures)
{
    setSize (size::windowWidth, size::windowHeight);
}

void AddModuleMenu::setUnits (const std::vector<model::Unit>& newUnits)
{
    units = newUnits;
    repaint();
}

juce::Rectangle<float> AddModuleMenu::panelBounds() const noexcept { return { 34.0f, 130.0f, 1236.0f, 522.0f }; }

juce::Rectangle<float> AddModuleMenu::closeBounds() const noexcept
{
    const auto p = panelBounds();
    return { p.getRight() - 26.0f - 112.0f, p.getY() + 21.0f, 112.0f, 30.0f };
}

juce::Rectangle<float> AddModuleMenu::randomBounds() const noexcept { return closeBounds().translated (-122.0f, 0.0f); }

juce::Rectangle<float> AddModuleMenu::itemBounds (int index) const noexcept
{
    const auto inner = panelBounds().reduced (26.0f, 0.0f);
    const auto width = (inner.getWidth() - cardGap * static_cast<float> (columns - 1)) / static_cast<float> (columns);
    return { inner.getX() + static_cast<float> (index % columns) * (width + cardGap),
             inner.getY() + 66.0f + static_cast<float> (index / columns) * (cardHeight + cardGap), width, cardHeight };
}

bool AddModuleMenu::isAvailable (ModuleId module) const noexcept
{
    return module != ModuleId::glue && ! model::inRack (units, module) && model::moduleUnitCount (units) < model::maxRackModules;
}

bool AddModuleMenu::hitTest (int x, int y)
{
    juce::ignoreUnused (x);
    return y >= 126 && y < 660;
}

void AddModuleMenu::paint (juce::Graphics& g)
{
    art.setScale (g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto panel = panelBounds();
    paint::paper (g, panel);

    paint::text (g, pb::tr ("add.title", model::moduleUnitCount (units) + 1), { panel.getX() + 26.0f, panel.getY() + 20.0f, 700.0f, 32.0f },
                 theme::condensedFont (size::fontTitle, theme::Weight::extraBold), col::ink, 1.0f, juce::Justification::centredLeft);

    for (const auto& [area, label] : { std::pair<juce::Rectangle<float>, juce::String> { randomBounds(), pb::tr ("add.random") }, { closeBounds(), pb::tr ("panel.close") } })
    {
        art.draw (g, Sprite::wide, area.getPosition());

        if (area.contains (mouse))
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (area.reduced (3.0f), size::cornerKey - 2.0f);
        }

        paint::text (g, label, area.reduced (6.0f, 0.0f), theme::condensedFont (size::fontKey), col::text, 0.8f);
    }

    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto card = itemBounds (i);
        const auto available = isAvailable (module);
        const auto alpha = available ? 1.0f : 0.4f;

        g.setColour (col::cardFoot.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (card.translated (0.0f, 2.0f), size::cornerCard);
        g.setColour ((available && card.contains (mouse) ? col::cardHover : col::card).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (card, size::cornerCard);
        g.setColour (col::cardEdge.withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (card.reduced (0.5f), size::cornerCard, 1.0f);

        art.drawSymbol (g, module, { card.getCentreX() - symbolSize * 0.5f, card.getY() + 12.0f }, symbolSize, alpha);
        paint::text (g, juce::String (info (module).displayName).toUpperCase(), { card.getX() + 6.0f, card.getY() + 90.0f, card.getWidth() - 12.0f, 20.0f },
                     theme::condensedFont (size::fontCard, theme::Weight::extraBold), col::ink.withMultipliedAlpha (alpha), 0.8f);
        paint::text (g, available ? model::moduleDescription (module) : pb::tr ("add.inChain"),
                     { card.getX() + 6.0f, card.getY() + 111.0f, card.getWidth() - 12.0f, 16.0f },
                     theme::condensedFont (size::fontKey, theme::Weight::semiBold), col::inkSoft.withMultipliedAlpha (juce::jmax (alpha, 0.7f)));
    }
}

void AddModuleMenu::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.position;
    repaint (panelBounds().getSmallestIntegerContainer());
}

void AddModuleMenu::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.position;

    if (! panelBounds().contains (at) || closeBounds().contains (at))
    {
        if (onDismiss != nullptr)
            onDismiss();

        return;
    }

    if (randomBounds().contains (at))
    {
        if (onRandom != nullptr)
            onRandom();

        return;
    }

    for (int i = 0; i < numEffectModules; ++i)
        if (itemBounds (i).contains (at))
        {
            if (isAvailable (static_cast<ModuleId> (i)) && onAdd != nullptr)
                onAdd (static_cast<ModuleId> (i));

            return;
        }
}

} // namespace shufflefx::gui
