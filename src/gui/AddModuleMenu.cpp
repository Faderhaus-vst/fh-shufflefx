#include "gui/AddModuleMenu.h"
#include "i18n/PbI18n.h"

#include "gui/Paint.h"

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

constexpr int padding = 14;
constexpr int itemHeight = 42;
constexpr int itemGap = 6;

} // namespace

AddModuleMenu::AddModuleMenu()
{
    setInterceptsMouseClicks (true, false);
}

void AddModuleMenu::setUnits (const std::vector<model::Unit>& newUnits)
{
    units = newUnits;
    repaint();
}

juce::Rectangle<int> AddModuleMenu::panelBounds() const noexcept
{
    const auto rows = (numEffectModules + 1) / 2;
    const auto height = padding + 26 + 12 + rows * itemHeight + (rows - 1) * itemGap + 12 + 1 + 10 + 10 + padding;
    return { 390, 96, width, height };
}

juce::Rectangle<int> AddModuleMenu::closeBounds() const noexcept
{
    const auto p = panelBounds();
    return { p.getRight() - padding - 26, p.getY() + padding, 26, 26 };
}

juce::Rectangle<int> AddModuleMenu::itemBounds (int index) const noexcept
{
    const auto p = panelBounds();
    const auto columnWidth = (width - 2 * padding - itemGap) / 2;
    const auto top = p.getY() + padding + 26 + 12;
    return { p.getX() + padding + (index % 2) * (columnWidth + itemGap), top + (index / 2) * (itemHeight + itemGap), columnWidth, itemHeight };
}

bool AddModuleMenu::isAvailable (ModuleId module) const noexcept
{
    return module != ModuleId::glue && ! model::inRack (units, module)
        && model::moduleUnitCount (units) < model::maxRackModules;
}

void AddModuleMenu::paint (juce::Graphics& g)
{
    g.fillAll (col::veil);

    const auto panel = panelBounds().toFloat();
    juce::DropShadow (col::black.withAlpha (0.7f), 40, { 0, 18 }).drawForRectangle (g, panel.toNearestInt());
    g.setColour (col::menu);
    g.fillRoundedRectangle (panel, theme::size::cornerMedium);
    g.setColour (col::menuLip);
    g.fillRect (panel.reduced (6.0f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
    g.setColour (col::line);
    g.drawRoundedRectangle (panel.reduced (0.5f), theme::size::cornerMedium, 1.0f);

    // Head.
    const auto head = juce::Rectangle<float> (panel.getX() + padding, panel.getY() + padding, panel.getWidth() - 2.0f * padding, 26.0f);
    const auto titleFont = theme::condensedFont (15.0f, theme::Weight::extraBold);
    const auto title = pb::tr ("add.title");
    const auto titleW = theme::trackedWidth (titleFont, title, 2.4f);

    g.setColour (col::text);
    g.setFont (titleFont);
    theme::drawTracked (g, title, head, 2.4f, juce::Justification::left);

    const auto count = model::moduleUnitCount (units);
    g.setColour (col::label);
    g.setFont (theme::monoFont (9.0f));
    theme::drawTracked (g, count >= model::maxRackModules ? pb::tr ("add.full")
                                                         : pb::tr ("add.slotOf", count + 1, model::maxRackModules),
                        head.withTrimmedLeft (titleW + 10.0f), 1.08f, juce::Justification::left);

    {
        const auto box = closeBounds().toFloat();
        g.setColour (box.contains (mouse.toFloat()) ? col::keyTop : col::menuItem);
        g.fillRoundedRectangle (box, theme::size::cornerSmall);
        g.setColour (col::line);
        g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);
        paint::icon (g, paint::Icon::cross, box, 12.0f, col::light, 2.4f);
    }

    // The eleven modules.
    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto box = itemBounds (i).toFloat();
        const auto available = isAvailable (module);
        const auto inChain = model::inRack (units, module);

        juce::Graphics::ScopedSaveState save (g);

        if (! available)
            g.beginTransparencyLayer (0.5f);

        g.setColour (available ? (box.contains (mouse.toFloat()) ? col::keyTop : col::menuItem) : col::menuItemOff);
        g.fillRoundedRectangle (box, theme::size::cornerSmall);
        g.setColour (available ? col::line : col::menuItem);
        g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);

        g.setColour (theme::moduleColour (i));
        g.fillRoundedRectangle (box.getX() + 10.0f, box.getCentreY() - 5.0f, 10.0f, 10.0f, 2.0f);

        const auto text = box.withTrimmedLeft (29.0f).withTrimmedRight (inChain ? 56.0f : 10.0f);
        g.setColour (col::text);
        g.setFont (theme::condensedFont (13.0f, theme::Weight::bold));
        theme::drawTracked (g, juce::String (info (module).displayName).toUpperCase(), text.withY (box.getY() + 9.0f).withHeight (13.0f), 1.04f,
                            juce::Justification::left);

        g.setColour (col::label);
        g.setFont (theme::sansFont (10.5f));
        g.drawText (model::moduleDescription (module), text.withY (box.getY() + 24.0f).withHeight (12.0f), juce::Justification::centredLeft, true);

        if (inChain)
            paint::tag (g, { box.getRight() - 52.0f, box.getCentreY() - 6.5f, 44.0f, 13.0f }, pb::tr ("add.inChain"), paint::TagKind::plain);

        if (! available)
            g.endTransparencyLayer();
    }

    const auto foot = juce::Rectangle<float> (panel.getX() + padding, itemBounds (numEffectModules - 1).getBottom() + 12.0f,
                                              panel.getWidth() - 2.0f * padding, 1.0f);
    g.setColour (col::lineDim);
    g.fillRect (foot);
    g.setColour (col::label);
    g.setFont (theme::monoFont (9.0f));
    theme::drawTracked (g, pb::tr ("add.hint"), foot.withY (foot.getY() + 10.0f).withHeight (10.0f),
                        0.9f, juce::Justification::left);
}

void AddModuleMenu::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.getPosition();
    repaint (panelBounds());
}

void AddModuleMenu::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.getPosition();

    if (! panelBounds().contains (at) || closeBounds().contains (at))
    {
        if (onDismiss != nullptr)
            onDismiss();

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
