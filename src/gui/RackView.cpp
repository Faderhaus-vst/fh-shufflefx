#include "gui/RackView.h"
#include "i18n/PbI18n.h"

#include "core/OverrideRules.h"
#include "dsp/Shapes.h"
#include "gui/Paint.h"

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

constexpr float pi = juce::MathConstants<float>::pi;

// Full unit, horizontally (handoff 1): ear 18, grip 14 at -6, name 168, groove, zone, groove, keys 60, ear 18.
constexpr int earWidth = 18;
constexpr int gripX = 22;

/** How far a press on the name has to move before the unit is carried instead of opened. */
constexpr int carryThreshold = 5;
constexpr int nameX = 46;
constexpr int nameWidth = 168;
constexpr int keysWidth = 60;
constexpr int keySize = 28;
constexpr int faceWidth = 66;

// Strip.
constexpr int stripKey = 22;

// Open unit.
constexpr int openPadding = 24;
constexpr int headHeight = 50;
constexpr int contentTop = 16;
constexpr int rightWidth = 214;
constexpr int columnGap = 18;
constexpr int rowGap = 16;
constexpr int cellHeight = 34;
constexpr int textKeyHeight = 28;

juce::String stepLabel() { return pb::tr ("rack.steps"); }

juce::String removedText() { return pb::tr ("rack.removed"); }

juce::String restoreText() { return pb::tr ("rack.restore"); }

const char* textKeyLabel (RackView::Key key)
{
    switch (key)
    {
        case RackView::Key::reroll: return "RE-ROLL";
        case RackView::Key::lock:   return "LOCK";
        case RackView::Key::bypass: return "BYPASS";
        case RackView::Key::reset:  return "RESET";
        default:                    return "";
    }
}

int textKeyWidth (RackView::Key key)
{
    const auto font = theme::condensedFont (11.0f, theme::Weight::bold);
    return 9 + 13 + 5 + juce::roundToInt (std::ceil (theme::trackedWidth (font, textKeyLabel (key), 1.54f))) + 9;
}

int indexOfName (ModuleId module, const char* a, const char* b = nullptr)
{
    const auto index = model::indexOfParam (module, a);
    return index >= 0 || b == nullptr ? index : model::indexOfParam (module, b);
}

juce::Colour colourOf (ModuleId module) { return theme::moduleColour (static_cast<int> (module)); }

} // namespace

RackView::RackView()
{
    setInterceptsMouseClicks (true, false);
}

void RackView::setChain (const Recipe& playingRecipe, const Recipe& rolledRecipe, const Overrides* stored, double amountNow)
{
    playing = playingRecipe;
    rolled = rolledRecipe;
    overrides = stored;
    amount = amountNow;

    units = model::buildUnits (rolled, playing, overrides);
    faces.clear();

    for (const auto& unit : units)
    {
        FaceCache cache;
        cache.fields = model::buildFields (playing, rolled, unit.module, overrides, amount);
        cache.face = model::faceFields (cache.fields, unit.module);
        faces.push_back (std::move (cache));
    }

    steps = model::timeSteps (playing);

    // A module that left the rack (or was removed by hand) closes.
    if (openModule.has_value())
    {
        bool stillThere = false;

        for (const auto& unit : units)
            if (unit.module == *openModule && ! unit.removedByHand)
                stillThere = true;

        if (! stillThere)
            openModule.reset();
    }

    openFields.clear();

    if (openModule.has_value())
        openFields = model::buildFields (playing, rolled, *openModule, overrides, amount);

    layoutItems();
    repaint();
}

void RackView::setOpenModule (std::optional<ModuleId> module)
{
    openModule = module;
    openFields.clear();

    if (openModule.has_value())
        openFields = model::buildFields (playing, rolled, *openModule, overrides, amount);

    layoutItems();
    repaint();
}

void RackView::setClock (double secondsNow, double beats)
{
    seconds = secondsNow;
    beatsPerSecond = beats;

    if (const auto open = openItem(); open >= 0)
        repaint (items[static_cast<size_t> (open)].bounds);

    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].form == Form::full && items[i].unit >= 0 && units[static_cast<size_t> (items[i].unit)].module == ModuleId::time)
            repaint (zoneBounds (static_cast<int> (i)));
}

void RackView::setAddMenuOpen (bool open)
{
    addMenuOpen = open;
    repaint();
}

void RackView::resized()
{
    layoutItems();
}

// --- geometry ------------------------------------------------------------------------------------------

void RackView::layoutItems()
{
    items.clear();

    const auto width = getWidth();
    const auto available = getHeight() - 16;
    const auto modules = model::moduleUnitCount (units);
    const auto hasSlot = modules < model::maxRackModules;

    int openUnit = -1;

    for (int i = 0; i < static_cast<int> (units.size()); ++i)
        if (openModule.has_value() && units[static_cast<size_t> (i)].module == *openModule)
            openUnit = i;

    // Without an open unit everything is full height - unless the rack holds more than fits (a chain that
    // went past five by hand, plus removed units). Then every unit is a strip, which always fits.
    const auto count = static_cast<int> (units.size()) + (hasSlot ? 1 : 0);
    const auto fullNeed = static_cast<int> (units.size()) * unitHeight + (hasSlot ? slotHeight : 0) + (count - 1) * gap;
    const auto allStrips = openUnit < 0 && fullNeed > available;

    const auto stripOrFull = [&] (int unit)
    {
        if (units[static_cast<size_t> (unit)].removedByHand)
            return std::make_pair (Form::removed, (openUnit >= 0 || allStrips) ? stripHeight : unitHeight);

        if (openUnit >= 0 && unit == openUnit)
            return std::make_pair (Form::open, 0);

        if (openUnit >= 0 || allStrips)
            return std::make_pair (Form::strip, stripHeight);

        return std::make_pair (Form::full, unitHeight);
    };

    std::vector<std::pair<Item, int>> stack;   // item and its fixed height (0 = fills)

    for (int i = 0; i < static_cast<int> (units.size()) - 1; ++i)
    {
        const auto [form, height] = stripOrFull (i);
        stack.push_back ({ Item { form, i, {} }, height });
    }

    if (hasSlot)
        stack.push_back ({ Item { Form::slot, -1, {} }, (openUnit >= 0 || allStrips) ? stripHeight : slotHeight });

    {
        const auto glue = static_cast<int> (units.size()) - 1;

        if (glue >= 0)
        {
            const auto [form, height] = stripOrFull (glue);
            stack.push_back ({ Item { form, glue, {} }, height });
        }
    }

    auto fixed = 0;

    for (const auto& entry : stack)
        fixed += entry.second;

    const auto fill = juce::jmax (stripHeight, available - fixed - (static_cast<int> (stack.size()) - 1) * gap);

    auto y = 8;

    for (auto& entry : stack)
    {
        const auto height = entry.second == 0 ? fill : entry.second;
        entry.first.bounds = { 0, y, width, height };
        y += height + gap;
        items.push_back (entry.first);
    }
}

int RackView::openItem() const noexcept
{
    for (int i = 0; i < static_cast<int> (items.size()); ++i)
        if (items[static_cast<size_t> (i)].form == Form::open)
            return i;

    return -1;
}

int RackView::itemAt (juce::Point<int> point) const noexcept
{
    for (int i = 0; i < static_cast<int> (items.size()); ++i)
        if (items[static_cast<size_t> (i)].bounds.contains (point))
            return i;

    return -1;
}

juce::Rectangle<int> RackView::nameBounds (int item) const
{
    if (item < 0 || item >= static_cast<int> (items.size()))
        return {};

    const auto& it = items[static_cast<size_t> (item)];
    const auto b = it.bounds;

    switch (it.form)
    {
        case Form::full:  return { b.getX() + nameX, b.getY(), nameWidth, b.getHeight() };
        case Form::strip: return { b.getX() + earWidth + 6, b.getY(), b.getWidth() - earWidth - 6 - 76, b.getHeight() };
        case Form::open:  return { b.getX() + openPadding, b.getY(), 260, headHeight };
        default:          return {};
    }
}

juce::Rectangle<int> RackView::gripBounds (int item) const
{
    if (item < 0 || item >= static_cast<int> (items.size()))
        return {};

    const auto& it = items[static_cast<size_t> (item)];

    if (it.form != Form::full || it.unit < 0 || units[static_cast<size_t> (it.unit)].module == ModuleId::glue)
        return {};

    return { it.bounds.getX() + gripX, it.bounds.getCentreY() - 22, 14, 44 };
}

juce::Rectangle<int> RackView::carryBounds (int item) const
{
    if (item < 0 || item >= static_cast<int> (items.size()))
        return {};

    const auto& it = items[static_cast<size_t> (item)];

    if (it.unit < 0 || (it.form != Form::full && it.form != Form::strip))
        return {};

    const auto& unit = units[static_cast<size_t> (it.unit)];

    if (unit.module == ModuleId::glue || unit.removedByHand)
        return {};

    // The grip and the name together: the whole left block of a full unit, the whole label of a strip.
    return it.form == Form::full ? gripBounds (item).getUnion (nameBounds (item)) : nameBounds (item);
}

juce::Rectangle<int> RackView::zoneBounds (int item) const
{
    const auto b = items[static_cast<size_t> (item)].bounds;
    const auto left = b.getX() + nameX + nameWidth + 10 + 2 + 10;
    const auto right = b.getRight() - earWidth - 10 - keysWidth - 10 - 2 - 10;
    return { left, b.getY(), right - left, b.getHeight() };
}

juce::Rectangle<int> RackView::knobBounds (int item, int face) const
{
    if (item < 0 || item >= static_cast<int> (items.size()))
        return {};

    const auto& it = items[static_cast<size_t> (item)];

    if (it.form != Form::full || it.unit < 0)
        return {};

    const auto& cache = faces[static_cast<size_t> (it.unit)];

    if (face < 0 || face >= static_cast<int> (cache.face.size()))
        return {};

    const auto zone = zoneBounds (item);
    const auto isTime = units[static_cast<size_t> (it.unit)].module == ModuleId::time;
    const auto count = static_cast<int> (cache.face.size());

    // space-evenly over the zone; Time's step row is the first item when there is one.
    const auto stepWidth = 16 * 9 + 15 * 3;
    const auto itemsWidth = count * faceWidth + (isTime ? stepWidth : 0);
    const auto slots = count + (isTime ? 1 : 0);
    const auto space = static_cast<float> (zone.getWidth() - itemsWidth) / static_cast<float> (slots + 1);

    auto x = static_cast<float> (zone.getX()) + space;

    if (isTime)
        x += static_cast<float> (stepWidth) + space;

    x += static_cast<float> (face) * (static_cast<float> (faceWidth) + space);

    const auto cellY = it.bounds.getY() + (it.bounds.getHeight() - 69) / 2;
    return { juce::roundToInt (x) + 11, cellY + 12, 44, 44 };
}

juce::Rectangle<int> RackView::stepBounds (int item, int step) const
{
    if (item < 0 || item >= static_cast<int> (items.size()) || step < 0 || step >= 16)
        return {};

    const auto& it = items[static_cast<size_t> (item)];

    if (it.unit < 0 || units[static_cast<size_t> (it.unit)].module != ModuleId::time)
        return {};

    if (it.form == Form::full)
    {
        const auto zone = zoneBounds (item);
        const auto count = static_cast<int> (faces[static_cast<size_t> (it.unit)].face.size());
        const auto stepWidth = 16 * 9 + 15 * 3;
        const auto space = static_cast<float> (zone.getWidth() - count * faceWidth - stepWidth) / static_cast<float> (count + 2);
        const auto x = zone.getX() + juce::roundToInt (space) + step * 12;
        return { x, it.bounds.getCentreY() - 15, 9, 30 };
    }

    if (it.form == Form::open)
    {
        const auto panel = shapeDisplayBounds();   // Time uses the same right column
        const auto well = juce::Rectangle<int> (panel.getX(), panel.getY() + 10 + 8 + 86 + 6 + 10 + 8, rightWidth, 64);
        const auto cellWidth = (well.getWidth() - 16 - 7 * 4) / 8;
        return { well.getX() + 8 + (step % 8) * (cellWidth + 4), well.getY() + 8 + (step / 8) * 26, cellWidth, 22 };
    }

    return {};
}

juce::Rectangle<int> RackView::shapeDisplayBounds() const
{
    const auto open = openItem();

    if (open < 0)
        return {};

    const auto b = items[static_cast<size_t> (open)].bounds;
    return { b.getRight() - openPadding - rightWidth, b.getY() + headHeight + contentTop, rightWidth, b.getHeight() - headHeight - contentTop - 12 };
}

juce::Rectangle<int> RackView::sliderBounds (int field) const
{
    const auto open = openItem();

    if (open < 0 || field < 0 || field >= static_cast<int> (openFields.size()) || openFields[static_cast<size_t> (field)].blank)
        return {};

    const auto b = items[static_cast<size_t> (open)].bounds;
    const auto hasRight = openModule != ModuleId::glue;
    const auto gridRight = hasRight ? b.getRight() - openPadding - rightWidth - 20 : b.getRight() - openPadding;
    const auto gridX = b.getX() + openPadding;
    const auto cellWidth = (gridRight - gridX - 2 * columnGap) / 3;
    const auto column = field % 3, row = field / 3;

    const auto cellY = b.getY() + headHeight + contentTop + row * (cellHeight + rowGap);
    return { gridX + column * (cellWidth + columnGap), cellY + 16, cellWidth, 18 };
}

juce::Rectangle<int> RackView::shapeKeyBounds (int shape) const
{
    const auto panel = shapeDisplayBounds();

    if (panel.isEmpty() || shape < 0 || shape >= numShapes)
        return {};

    const auto top = panel.getY() + 10 + 8 + 104 + 8;
    const auto width = (rightWidth - 3 * 4) / 4;
    return { panel.getX() + (shape % 4) * (width + 4), top + (shape / 4) * 38, width, 34 };
}

juce::Rectangle<int> RackView::modeKeyBounds (int mode) const
{
    const auto panel = shapeDisplayBounds();

    if (panel.isEmpty() || mode < 0 || mode >= numTimeModes)
        return {};

    const auto top = panel.getY() + 10 + 8;
    const auto width = (rightWidth - 4) / 2;
    return { panel.getX() + (mode % 2) * (width + 4), top + (mode / 2) * 30, width, 26 };
}

juce::Rectangle<int> RackView::keyBounds (int item, Key key) const
{
    if (item < 0 || item >= static_cast<int> (items.size()))
        return {};

    const auto& it = items[static_cast<size_t> (item)];
    const auto b = it.bounds;
    const auto isGlue = it.unit >= 0 && units[static_cast<size_t> (it.unit)].module == ModuleId::glue;

    switch (it.form)
    {
        case Form::full:
        {
            const auto x = b.getRight() - earWidth - 10 - keysWidth;
            const auto y = b.getCentreY() - 30;

            switch (key)
            {
                case Key::bypass: return { x, y, keySize, keySize };
                case Key::lock:   return isGlue ? juce::Rectangle<int>() : juce::Rectangle<int> (x + 32, y, keySize, keySize);
                case Key::reroll: return { x, y + 32, keySize, keySize };
                case Key::remove: return isGlue ? juce::Rectangle<int>() : juce::Rectangle<int> (x + 32, y + 32, keySize, keySize);
                default:          return {};
            }
        }

        case Form::strip:
        {
            const auto y = b.getCentreY() - stripKey / 2;

            switch (key)
            {
                case Key::bypass: return { b.getRight() - 14 - 6 - stripKey, y, stripKey, stripKey };
                case Key::lock:   return isGlue ? juce::Rectangle<int>() : juce::Rectangle<int> (b.getRight() - 14 - 12 - 2 * stripKey, y, stripKey, stripKey);
                case Key::open:   return nameBounds (item);
                default:          return {};
            }
        }

        case Form::open:
        {
            const auto y = b.getY() + (headHeight - textKeyHeight) / 2;
            auto right = b.getRight() - openPadding;

            if (key == Key::collapse)
                return { right - 28, y, 28, 28 };

            right -= 28 + 6;

            for (const auto k : { Key::reset, Key::bypass, Key::lock, Key::reroll })
            {
                if (k == Key::lock && isGlue)
                    continue;

                const auto w = textKeyWidth (k);

                if (k == key)
                    return { right - w, y, w, textKeyHeight };

                right -= w + 6;
            }

            return {};
        }

        case Form::removed:
        {
            if (key != Key::restore)
                return {};

            const auto font = theme::condensedFont (11.0f, theme::Weight::bold);
            const auto w = 10 + 12 + 6 + juce::roundToInt (std::ceil (theme::trackedWidth (font, restoreText(), 1.54f))) + 10;
            const auto nameW = 20 + juce::roundToInt (std::ceil (theme::trackedWidth (theme::condensedFont (13.0f), info (units[static_cast<size_t> (it.unit)].module).displayName, 1.56f)));
            const auto infoW = 16 + juce::roundToInt (std::ceil (theme::trackedWidth (theme::monoFont (9.0f), removedText(), 0.9f)));
            const auto total = nameW + 12 + infoW + 12 + w;
            const auto x = b.getCentreX() - total / 2 + nameW + 12 + infoW + 12;
            return { x, b.getCentreY() - 13, w, 26 };
        }

        case Form::slot:
            return {};
    }

    return {};
}

int RackView::dropIndexFor (int item, int dy) const
{
    // The movable units are the ones before the slot and Glue that are in the chain.
    std::vector<int> movable;

    for (int i = 0; i < static_cast<int> (items.size()); ++i)
    {
        const auto& it = items[static_cast<size_t> (i)];

        if (it.unit >= 0 && units[static_cast<size_t> (it.unit)].module != ModuleId::glue && ! units[static_cast<size_t> (it.unit)].removedByHand)
            movable.push_back (i);
    }

    const auto from = static_cast<int> (std::find (movable.begin(), movable.end(), item) - movable.begin());

    if (from >= static_cast<int> (movable.size()))
        return -1;

    // Where the carried unit is now, against the others: it lands behind every unit whose middle it has
    // passed. Counted rather than divided by a row height, because the rows differ - full units, strips, and
    // the open unit between them.
    const auto carried = items[static_cast<size_t> (item)].bounds.getCentreY() + dy;
    auto index = 0;

    for (const auto other : movable)
    {
        if (other == item)
            continue;

        // Reaching the middle of a unit below is enough to pass it; one above has to be passed.
        const auto middle = items[static_cast<size_t> (other)].bounds.getCentreY();

        if (other > item ? middle <= carried : middle < carried)
            ++index;
    }

    return juce::jlimit (0, static_cast<int> (movable.size()) - 1, index);
}

// --- painting ------------------------------------------------------------------------------------------

void RackView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();

    // The rack interior: a dark well with an inner shadow and a 1 px rim.
    {
        juce::ColourGradient well (col::rackTop, 0.0f, 0.0f, col::rackBottom, 0.0f, area.getBottom(), false);
        well.addColour (0.4, col::rackMid);
        g.setGradientFill (well);
        g.fillRoundedRectangle (area, theme::size::cornerSmall);
        paint::innerShadow (g, area, theme::size::cornerSmall, 0.9f, 14.0f);
        g.setColour (col::rackEdge);
        g.drawRoundedRectangle (area.reduced (0.5f), theme::size::cornerSmall, 1.0f);
    }

    paint::rail (g, { static_cast<float> (railInset), 4.0f, static_cast<float> (railWidth), area.getHeight() - 8.0f });
    paint::rail (g, { area.getWidth() - railInset - railWidth, 4.0f, static_cast<float> (railWidth), area.getHeight() - 8.0f });

    int lifted = -1;

    for (int i = 0; i < static_cast<int> (items.size()); ++i)
    {
        if (drag == Drag::grip && i == dragItem)
        {
            lifted = i;
            continue;
        }

        const auto& it = items[static_cast<size_t> (i)];

        switch (it.form)
        {
            case Form::full:    paintFull (g, it); break;
            case Form::strip:   paintStrip (g, it); break;
            case Form::open:    paintOpen (g, it); break;
            case Form::removed: paintRemoved (g, it); break;
            case Form::slot:    paintSlot (g, it); break;
        }
    }

    // The unit being dragged follows the pointer with a large shadow, and an amber line marks where it lands.
    if (lifted >= 0)
    {
        const auto dy = lastY - pressY;
        const auto target = dropIndexFor (lifted, dy);

        std::vector<int> movable;

        for (int i = 0; i < static_cast<int> (items.size()); ++i)
            if (items[static_cast<size_t> (i)].unit >= 0 && units[static_cast<size_t> (items[static_cast<size_t> (i)].unit)].module != ModuleId::glue
                && ! units[static_cast<size_t> (items[static_cast<size_t> (i)].unit)].removedByHand)
                movable.push_back (i);

        const auto from = static_cast<int> (std::find (movable.begin(), movable.end(), lifted) - movable.begin());

        if (target >= 0 && target != from)
        {
            const auto& other = items[static_cast<size_t> (movable[static_cast<size_t> (target)])].bounds;
            const auto lineY = static_cast<float> (target < from ? other.getY() - 3 : other.getBottom() + 1);
            g.setColour (col::amber.withAlpha (0.35f));
            g.fillRect (18.0f, lineY - 2.0f, area.getWidth() - 36.0f, 6.0f);
            g.setColour (col::amber);
            g.fillRect (18.0f, lineY, area.getWidth() - 36.0f, 2.0f);
        }

        auto it = items[static_cast<size_t> (lifted)];
        it.bounds = it.bounds.translated (0, dy);

        // Where it came from stays visible as an empty bay, so the rack does not jump while it is carried.
        const auto home = items[static_cast<size_t> (lifted)].bounds.toFloat().reduced (18.0f, 1.0f);
        g.setColour (col::black.withAlpha (0.35f));
        g.fillRoundedRectangle (home, theme::size::cornerSmall);
        g.setColour (col::amber.withAlpha (0.25f));
        g.drawRoundedRectangle (home.reduced (0.5f), theme::size::cornerSmall, 1.0f);

        juce::DropShadow (col::black.withAlpha (0.75f), 30, { 0, 14 }).drawForRectangle (g, it.bounds);

        if (it.form == Form::strip)
            paintStrip (g, it);
        else
            paintFull (g, it);

        g.setColour (col::amber.withAlpha (0.8f));
        g.drawRoundedRectangle (it.bounds.toFloat().reduced (18.5f, 0.5f), theme::size::cornerSmall, 1.0f);
    }
}

void RackView::paintNameBlock (juce::Graphics& g, const Item& it, juce::Rectangle<float> area, bool strip) const
{
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto colour = colourOf (unit.module);
    const auto on = ! unit.bypassed;
    const auto status = model::statusOf (unit);
    const auto name = juce::String (info (unit.module).displayName).toUpperCase();
    const auto isOpen = it.form == Form::open;

    const auto nameSize = strip ? theme::size::fontNameStrip : (isOpen ? theme::size::fontNameOpen : theme::size::fontName);
    const auto nameFont = theme::condensedFont (nameSize, theme::Weight::bold);
    const auto nameTracking = nameSize * 0.06f;
    const auto nameW = theme::trackedWidth (nameFont, name, nameTracking);
    const auto ledSize = strip ? 7.0f : 8.0f;

    const auto tagText = status == model::Status::muted ? pb::tr ("rack.muted")
                       : status == model::Status::locked ? pb::tr ("rack.locked")
                       : status == model::Status::autoLock ? juce::String ("AUTO-LOCK") : juce::String();
    const auto tagKind = status == model::Status::muted ? paint::TagKind::muted
                       : status == model::Status::locked ? paint::TagKind::locked : paint::TagKind::autoLock;

    const auto variantFont = theme::monoFont (strip ? 9.5f : (isOpen ? 11.0f : 10.0f));
    const auto variant = unit.variant.toUpperCase();

    if (strip)
    {
        auto x = area.getX();
        const auto cy = area.getCentreY();

        paint::led (g, { x + ledSize * 0.5f, cy }, ledSize, colour, on);
        x += ledSize + 9.0f;

        g.setFont (nameFont);
        g.setColour (on ? col::text : col::textDim);
        theme::drawTracked (g, name, { x, cy - 9.0f, nameW + 4.0f, 18.0f }, nameTracking, juce::Justification::left);
        x += nameW + 9.0f;

        g.setFont (variantFont);
        g.setColour (on ? colour : col::textDim);
        const auto variantW = theme::trackedWidth (variantFont, variant, 0.57f);
        theme::drawTracked (g, variant, { x, cy - 7.0f, variantW + 4.0f, 14.0f }, 0.57f, juce::Justification::left);
        x += variantW + 9.0f;

        const auto lit = juce::roundToInt (unit.wet * 12.0);

        for (int k = 0; k < 12; ++k)
            paint::segment (g, { x + static_cast<float> (k) * 6.0f, cy - 3.0f, 4.0f, 6.0f }, on ? colour : col::muted, k < lit, on);

        x += 12.0f * 6.0f + 7.0f;

        if (tagText.isNotEmpty())
            paint::tag (g, { x, cy - 7.0f, paint::tagWidth (tagText), 14.0f }, tagText, tagKind);

        // ÖFFNEN with its chevron, flush right in the name area.
        const auto openFont = theme::condensedFont (10.0f, theme::Weight::semiBold);
        const auto openText = pb::tr ("rack.open");
        const auto openW = theme::trackedWidth (openFont, openText, 1.4f);
        g.setFont (openFont);
        g.setColour (col::textDim);
        theme::drawTracked (g, openText, { area.getRight() - openW - 15.0f, cy - 7.0f, openW + 2.0f, 14.0f }, 1.4f, juce::Justification::left);
        paint::icon (g, paint::Icon::chevronDown, { area.getRight() - 11.0f, cy - 5.5f, 11.0f, 11.0f }, 11.0f, col::textDim, 2.4f);
        return;
    }

    // Row 1: LED, name, tag.
    const auto row1 = area.removeFromTop (isOpen ? 22.0f : 18.0f);
    auto x = row1.getX();
    paint::led (g, { x + ledSize * 0.5f, row1.getCentreY() }, ledSize, colour, on);
    x += ledSize + (isOpen ? 8.0f : 7.0f);

    g.setFont (nameFont);
    g.setColour (on ? col::text : col::textDim);
    theme::drawTracked (g, name, row1.withX (x).withWidth (nameW + 4.0f), nameTracking, juce::Justification::left);
    x += nameW + (isOpen ? 8.0f : 7.0f);

    if (isOpen)
    {
        g.setFont (variantFont);
        g.setColour (on ? colour : col::textDim);
        const auto variantW = theme::trackedWidth (variantFont, variant, 0.66f);
        theme::drawTracked (g, variant, row1.withX (x).withWidth (variantW + 4.0f), 0.66f, juce::Justification::left);
        x += variantW + 8.0f;
    }

    if (tagText.isNotEmpty())
        paint::tag (g, { x, row1.getCentreY() - 7.0f, paint::tagWidth (tagText), 14.0f }, tagText, tagKind);

    area.removeFromTop (6.0f);

    if (isOpen)
    {
        // "SLOT n · KLASSE X" - the position in the chain.
        int slot = 0;

        for (int i = 0; i < rolled.orderLength; ++i)
            if (static_cast<ModuleId> (rolled.order[i]) == unit.module)
                slot = i + 1;

        const auto classText = theme::upper (pb::tr (juce::String::fromUTF8 (className (info (unit.module).moduleClass))));
        const auto line = unit.module == ModuleId::glue
                              ? pb::tr ("rack.slotLast", slot)
                              : pb::tr ("rack.slotClass", slot, classText);

        g.setFont (theme::monoFont (9.0f));
        g.setColour (col::textDim);
        theme::drawTracked (g, line, area.removeFromTop (10.0f), 1.08f, juce::Justification::left);
        return;
    }

    // Row 2: variant.
    g.setFont (variantFont);
    g.setColour (on ? colour : col::textDim);
    theme::drawTracked (g, variant, area.removeFromTop (10.0f), 0.6f, juce::Justification::left);
    area.removeFromTop (6.0f);

    // Row 3: WET and twelve segments.
    const auto row3 = area.removeFromTop (8.0f);
    g.setFont (theme::monoFont (8.0f));
    g.setColour (col::textDim);
    theme::drawTracked (g, "WET", row3.withWidth (24.0f), 1.12f, juce::Justification::left);

    const auto lit = juce::roundToInt (unit.wet * 12.0);

    for (int k = 0; k < 12; ++k)
        paint::segment (g, { row3.getX() + 24.0f + static_cast<float> (k) * 8.0f, row3.getCentreY() - 2.0f, 6.0f, 4.0f },
                        on ? colour : col::muted, k < lit, on);
}

void RackView::paintKey (juce::Graphics& g, int item, Key key) const
{
    const auto bounds = keyBounds (item, key);

    if (bounds.isEmpty())
        return;

    const auto& it = items[static_cast<size_t> (item)];
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto box = bounds.toFloat();
    const auto strip = it.form == Form::strip;
    const auto hover = bounds.contains (mouse);
    const auto lockedOn = unit.locked;

    paint::KeyLook look;
    look.hover = hover;
    auto which = paint::Icon::dice;

    switch (key)
    {
        case Key::bypass:
            look.kind = unit.bypassed ? paint::KeyLook::Kind::pressed : paint::KeyLook::Kind::raised;
            look.icon = colourOf (unit.module);
            which = paint::Icon::power;
            break;
        case Key::lock:
            look.kind = ! lockedOn ? paint::KeyLook::Kind::raised
                      : unit.implicitLock ? paint::KeyLook::Kind::autoLock : paint::KeyLook::Kind::locked;
            look.icon = col::label;
            which = lockedOn ? paint::Icon::lockClosed : paint::Icon::lockOpen;
            break;
        case Key::reroll:   which = paint::Icon::diceTwo; break;
        case Key::remove:   which = paint::Icon::cross; break;
        case Key::reset:    which = paint::Icon::reset; break;
        case Key::collapse: which = paint::Icon::chevronUp; break;
        case Key::restore:
        case Key::open:     return;
    }

    if (look.kind == paint::KeyLook::Kind::raised && key != Key::bypass && key != Key::lock)
        look.icon = col::textIcon;

    // A bypass key keeps its module colour on hover; the others light up white.
    const auto ink = paint::key (g, box, look);
    const auto iconColour = (key == Key::bypass && ! unit.bypassed) ? colourOf (unit.module) : ink;

    if (it.form == Form::open && key != Key::collapse)
    {
        paint::icon (g, which, box.withWidth (22.0f).translated (6.0f, 0.0f), 13.0f, iconColour, key == Key::reroll ? 2.0f : 2.2f);
        g.setColour (iconColour);
        g.setFont (theme::condensedFont (11.0f, theme::Weight::bold));
        theme::drawTracked (g, textKeyLabel (key), box.withTrimmedLeft (27.0f), 1.54f, juce::Justification::left);
        return;
    }

    paint::icon (g, which, box, strip ? 12.0f : (key == Key::collapse ? 14.0f : 14.0f), iconColour,
                 strip ? 2.4f : (key == Key::reroll ? 2.0f : 2.2f));
}

void RackView::paintSteps (juce::Graphics& g, const Item& it, bool big) const
{
    const auto item = static_cast<int> (&it - items.data());
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto colour = colourOf (unit.module);
    const auto playhead = unit.bypassed ? -1 : static_cast<int> (std::floor (seconds * beatsPerSecond * 4.0)) % 16;

    for (int step = 0; step < 16; ++step)
    {
        const auto box = stepBounds (item, step).toFloat();
        const auto on = steps[static_cast<size_t> (step)];
        const auto radius = big ? 3.0f : 2.0f;

        if (on)
        {
            g.setColour (colour.withAlpha (0.3f));
            g.fillRoundedRectangle (box.expanded (2.0f), radius + 2.0f);

            juce::ColourGradient fill (juce::Colours::white.withAlpha (big ? 0.47f : 0.4f), 0.0f, box.getY(), colour, 0.0f, box.getBottom(), false);
            fill.addColour (big ? 0.45 : 0.3, colour);
            g.setGradientFill (fill);
            g.fillRoundedRectangle (box, radius);
            g.setColour (col::railEdge);
            g.drawRoundedRectangle (box.reduced (0.5f), radius, 1.0f);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (big ? col::bigStepOffTop : col::stepOffTop, 0.0f, box.getY(), col::stepOffBottom, 0.0f, box.getBottom(), false));
            g.fillRoundedRectangle (box, radius);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (box.reduced (1.0f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
            // Every fourth step starts a beat and gets a lighter rim.
            g.setColour (step % 4 == 0 ? col::lineMid : col::keyDownRim);
            g.drawRoundedRectangle (box.reduced (0.5f), radius, 1.0f);
        }

        // A position a slot can start on carries a small tick under it.
        if (big && model::positionForStep (step) >= 0)
        {
            g.setColour (col::textDim);
            g.fillRect (box.getCentreX() - 1.0f, box.getBottom() + 1.5f, 2.0f, 1.5f);
        }

        if (step == playhead)
        {
            g.setColour (col::text);
            g.drawRoundedRectangle (box.expanded (big ? 1.5f : 0.5f), radius + 1.0f, big ? 2.0f : 1.0f);
        }
    }
}

void RackView::paintFull (juce::Graphics& g, const Item& it) const
{
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto& cache = faces[static_cast<size_t> (it.unit)];
    const auto isGlue = unit.module == ModuleId::glue;
    const auto on = ! unit.bypassed;

    // `it` may be a translated copy while it is dragged. The geometry functions work on the item in the
    // list, so the copy is drawn as that item, shifted by the drag.
    auto realIndex = 0;

    for (int i = 0; i < static_cast<int> (items.size()); ++i)
        if (items[static_cast<size_t> (i)].unit == it.unit)
            realIndex = i;

    const auto offset = it.bounds.getY() - items[static_cast<size_t> (realIndex)].bounds.getY();

    juce::Graphics::ScopedSaveState save (g);
    g.addTransform (juce::AffineTransform::translation (0.0f, static_cast<float> (offset)));
    const auto base = items[static_cast<size_t> (realIndex)].bounds.toFloat();

    paint::plate (g, base, paint::PlateKind::unit);

    // Ears with two screws each.
    paint::screw (g, { base.getX() + 9.0f, base.getY() + 12.5f }, 0.0f);
    paint::screw (g, { base.getX() + 9.0f, base.getBottom() - 12.5f }, pi * 0.25f);
    paint::screw (g, { base.getRight() - 9.0f, base.getY() + 12.5f }, pi * 0.5f);
    paint::screw (g, { base.getRight() - 9.0f, base.getBottom() - 12.5f }, -pi * 0.25f);

    if (! isGlue)
        paint::grip (g, gripBounds (realIndex).toFloat().getCentre());

    paintNameBlock (g, items[static_cast<size_t> (realIndex)],
                    { base.getX() + nameX, base.getY() + 16.0f, static_cast<float> (nameWidth), 48.0f }, false);

    const auto zone = zoneBounds (realIndex).toFloat();
    paint::groove (g, zone.getX() - 12.0f, base.getCentreY(), 58.0f);
    paint::groove (g, zone.getRight() + 10.0f, base.getCentreY(), 58.0f);

    // --- the knob zone (35 % and grey while muted) ---
    {
        juce::Graphics::ScopedSaveState zoneState (g);

        if (! on)
            g.beginTransparencyLayer (0.35f);

        if (unit.module == ModuleId::time)
            paintSteps (g, items[static_cast<size_t> (realIndex)], false);

        if (isGlue && cache.face.empty())
        {
            g.setColour (col::textDim);
            g.setFont (theme::monoFont (9.0f));
            theme::drawTracked (g, pb::tr ("rack.glueFace"), zone, 0.9f, juce::Justification::horizontallyCentred);
        }

        for (int f = 0; f < static_cast<int> (cache.face.size()); ++f)
        {
            const auto& field = cache.fields[static_cast<size_t> (cache.face[static_cast<size_t> (f)])];
            const auto box = knobBounds (realIndex, f).toFloat();

            g.setColour (on ? col::label : col::textDim);
            g.setFont (theme::condensedFont (theme::size::fontLabel, theme::Weight::semiBold));
            theme::drawTracked (g, field.label, box.withY (box.getY() - 12.0f).withHeight (11.0f).expanded (11.0f, 0.0f), 1.2f,
                                juce::Justification::horizontallyCentred);

            paint::KnobLook look;
            look.value = static_cast<float> (field.position);
            look.rangeFrom = static_cast<float> (field.bandFrom);
            look.rangeTo = static_cast<float> (field.bandTo);
            look.showRange = field.bandTo - field.bandFrom < 0.999;
            look.origin = static_cast<float> (field.origin);
            look.muted = ! on;
            look.manual = field.edited;
            paint::knob (g, box, look);

            g.setColour (field.edited ? col::cyan : col::textValue);
            g.setFont (theme::monoFont (theme::size::fontValue));
            g.drawText (field.reading, box.withY (box.getBottom() + 1.0f).withHeight (12.0f).expanded (11.0f, 0.0f),
                        juce::Justification::centred, false);
        }

        if (! on)
            g.endTransparencyLayer();
    }

    for (const auto key : { Key::bypass, Key::lock, Key::reroll, Key::remove })
        paintKey (g, realIndex, key);

    // Lock frames: solid for a lock that was asked for, dashed for the automatic one.
    if (unit.locked && ! unit.implicitLock)
    {
        g.setColour (col::cyan);
        g.drawRoundedRectangle (base.reduced (0.5f), theme::size::cornerPlate, 1.0f);
    }
    else if (unit.implicitLock)
    {
        paint::dashedRect (g, base.reduced (0.5f), theme::size::cornerPlate, col::cyan);
    }
}

void RackView::paintStrip (juce::Graphics& g, const Item& it) const
{
    const auto item = static_cast<int> (&it - items.data());
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto b = it.bounds.toFloat();

    paint::plate (g, b, paint::PlateKind::strip);
    paint::screw (g, { b.getX() + 9.0f, b.getCentreY() }, 0.0f, 8.0f);

    paintNameBlock (g, it, nameBounds (item).toFloat(), true);

    paintKey (g, item, Key::lock);
    paintKey (g, item, Key::bypass);

    if (unit.locked && ! unit.implicitLock)
    {
        g.setColour (col::cyan);
        g.drawRoundedRectangle (b.reduced (0.5f), theme::size::cornerPlate, 1.0f);
    }
    else if (unit.implicitLock)
    {
        paint::dashedRect (g, b.reduced (0.5f), theme::size::cornerPlate, col::cyan);
    }
}

void RackView::paintOpen (juce::Graphics& g, const Item& it) const
{
    const auto item = static_cast<int> (&it - items.data());
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto b = it.bounds.toFloat();
    const auto colour = colourOf (unit.module);
    const auto on = ! unit.bypassed;

    paint::plate (g, b, paint::PlateKind::open);

    paint::screw (g, { b.getX() + 9.5f, b.getY() + 12.5f }, 0.0f);
    paint::screw (g, { b.getX() + 9.5f, b.getBottom() - 12.5f }, pi * 0.25f);
    paint::screw (g, { b.getRight() - 9.5f, b.getY() + 12.5f }, pi * 0.5f);
    paint::screw (g, { b.getRight() - 9.5f, b.getBottom() - 12.5f }, -pi * 0.25f);

    // --- head ---
    const auto head = juce::Rectangle<float> (b.getX() + openPadding, b.getY(), b.getWidth() - 2.0f * openPadding, static_cast<float> (headHeight));
    paintNameBlock (g, it, head.withTrimmedTop (8.0f).withWidth (300.0f), false);

    for (const auto key : { Key::reroll, Key::lock, Key::bypass, Key::reset, Key::collapse })
        paintKey (g, item, key);

    g.setColour (col::grooveDark);
    g.fillRect (head.getX(), head.getBottom() - 1.0f, head.getWidth(), 1.0f);
    g.setColour (col::grooveLip);
    g.fillRect (head.getX(), head.getBottom(), head.getWidth(), 1.0f);

    // --- the parameter grid ---
    {
        juce::Graphics::ScopedSaveState gridState (g);

        if (! on)
            g.beginTransparencyLayer (0.4f);

        if (openFields.empty())
        {
            // Glue has nothing rolled (DESIGN.md 12.4): say where its control is instead.
            g.setColour (col::textDim);
            g.setFont (theme::monoFont (10.0f));
            theme::drawTracked (g, pb::tr ("rack.glueOpen"),
                                { head.getX(), head.getBottom() + 30.0f, head.getWidth(), 14.0f }, 1.0f, juce::Justification::left);
        }

        for (int i = 0; i < static_cast<int> (openFields.size()); ++i)
        {
            const auto& field = openFields[static_cast<size_t> (i)];

            if (field.blank)
                continue;

            const auto track = sliderBounds (i).toFloat();
            const auto labelRow = track.withY (track.getY() - 16.0f).withHeight (10.0f);

            g.setColour (col::label);
            g.setFont (theme::condensedFont (theme::size::fontLabel, theme::Weight::semiBold));
            theme::drawTracked (g, field.label, labelRow, 1.2f, juce::Justification::left);

            g.setColour (field.edited ? col::cyan : col::textValue);
            g.setFont (theme::monoFont (theme::size::fontValue));
            g.drawText (field.reading, labelRow.expanded (0.0f, 2.0f), juce::Justification::centredRight, false);

            paint::SliderLook look;
            look.value = static_cast<float> (field.position);
            look.origin = static_cast<float> (field.origin);
            look.bandFrom = static_cast<float> (field.bandFrom);
            look.bandTo = static_cast<float> (field.bandTo);
            look.muted = ! on;
            look.manual = field.edited;
            paint::slider (g, track, look);
        }

        if (! on)
            g.endTransparencyLayer();
    }

    if (unit.module == ModuleId::glue)
        return;

    const auto panel = shapeDisplayBounds().toFloat();
    const auto caption = [&] (const juce::String& text, float y)
    {
        g.setColour (col::textValue);
        g.setFont (theme::condensedFont (10.5f, theme::Weight::bold));
        theme::drawTracked (g, text, { panel.getX(), y, panel.getWidth(), 10.0f }, 1.89f, juce::Justification::left);
    };

    if (unit.module == ModuleId::time)
    {
        caption (pb::tr ("rack.mode"), panel.getY());

        const auto current = playing.slotCount > 0 ? static_cast<int> (playing.slots[0].mode) : -1;

        for (int m = 0; m < numTimeModes; ++m)
        {
            const auto box = modeKeyBounds (m).toFloat();
            const auto selected = m == current;

            if (selected)
            {
                g.setColour (colour.withAlpha (0.3f));
                g.fillRoundedRectangle (box.expanded (3.0f), 7.0f);
                juce::ColourGradient fill (juce::Colours::white.withAlpha (0.33f), 0.0f, box.getY(), colour, 0.0f, box.getBottom(), false);
                fill.addColour (0.35, colour);
                g.setGradientFill (fill);
                g.fillRoundedRectangle (box, theme::size::cornerSmall);
                g.setColour (col::railEdge);
                g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);
            }
            else
            {
                paint::KeyLook look;
                look.hover = box.contains (mouse.toFloat());
                paint::key (g, box, look);
            }

            g.setColour (selected ? col::textOnAmber : col::textIcon);
            g.setFont (theme::condensedFont (11.0f, theme::Weight::bold));
            theme::drawTracked (g, juce::String (timeModeLabels[m]).toUpperCase(), box, 1.32f, juce::Justification::horizontallyCentred);
        }

        const auto slotsY = panel.getY() + 10.0f + 8.0f + 86.0f + 6.0f;
        caption ("SLOTS", slotsY);
        g.setColour (col::textDim);
        g.setFont (theme::monoFont (8.0f));
        theme::drawTracked (g, stepLabel(), { panel.getX(), slotsY, panel.getWidth(), 10.0f }, 0.5f, juce::Justification::right);

        const auto well = juce::Rectangle<float> (panel.getX(), slotsY + 18.0f, panel.getWidth(), 64.0f);
        g.setColour (col::stepWell);
        g.fillRoundedRectangle (well, theme::size::cornerSmall);
        paint::innerShadow (g, well, theme::size::cornerSmall, 1.0f, 8.0f);
        g.setColour (col::lineDim);
        g.drawRoundedRectangle (well.reduced (0.5f), theme::size::cornerSmall, 1.0f);

        paintSteps (g, it, true);
        return;
    }

    // --- shape preview ---
    const auto shapeIndex = model::indexOfParam (unit.module, "Shape");

    if (shapeIndex < 0)
        return;

    const auto shape = static_cast<int> (playing.param (unit.module, shapeIndex));
    const auto rateIndex = indexOfName (unit.module, "Shape rate", "Rate");
    const auto curveIndex = indexOfName (unit.module, "Shape curve", "Curve");
    const auto dutyIndex = model::indexOfParam (unit.module, "Duty");
    const auto stepsIndex = model::indexOfParam (unit.module, "Steps");

    const auto rate = rateIndex >= 0 ? juce::jlimit (0, numRates - 1, static_cast<int> (playing.param (unit.module, rateIndex))) : 1;
    const auto curve = curveIndex >= 0 ? paramValue (playing, unit.module, curveIndex) : 1.0;
    const auto duty = dutyIndex >= 0 ? paramValue (playing, unit.module, dutyIndex) : shaperDuty;
    const auto stepCount = stepsIndex >= 0 ? static_cast<int> (playing.param (unit.module, stepsIndex)) + 3 : shaperSteps;

    caption (pb::tr ("rack.shape"), panel.getY());
    g.setColour (colour);
    g.setFont (theme::monoFont (9.5f));
    theme::drawTracked (g, model::shapeName (shape) + theme::utf8 (" · ") + pb::tr (rateLabels[rate]),
                        { panel.getX(), panel.getY(), panel.getWidth(), 10.0f }, 0.57f, juce::Justification::right);

    const auto display = juce::Rectangle<float> (panel.getX(), panel.getY() + 18.0f, panel.getWidth(), 104.0f);
    paint::displayGround (g, display, false);

    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (display.reduced (1.0f).toNearestInt());

        g.setColour (col::displayGrid);

        for (int i = 1; i < 4; ++i)
            g.fillRect (display.getX() + display.getWidth() * static_cast<float> (i) / 4.0f, display.getY(), 1.0f, display.getHeight());

        for (const auto y : { 10.0f, 52.0f, 94.0f })
            g.fillRect (display.getX(), display.getY() + y, display.getWidth(), 1.0f);

        // One bar of the shape: four quarters over the rate's cycle length.
        const auto cycles = juce::jlimit (0.25, 16.0, 4.0 / rateInQuarters (rate));
        const auto top = display.getY() + 10.0f, bottom = display.getBottom() - 10.0f;

        juce::Path trace;

        for (int i = 0; i <= 428; ++i)
        {
            const auto t = static_cast<double> (i) / 428.0;
            const auto value = shapes::evaluate (static_cast<shapes::Shape> (juce::jlimit (0, numShapes - 1, shape)),
                                                 std::fmod (t * cycles, 1.0), curve, duty, stepCount);
            const auto px = display.getX() + static_cast<float> (t) * display.getWidth();
            const auto py = bottom - static_cast<float> (value) * (bottom - top);

            if (i == 0)
                trace.startNewSubPath (px, py);
            else
                trace.lineTo (px, py);
        }

        auto filled = trace;
        filled.lineTo (display.getRight(), display.getBottom());
        filled.lineTo (display.getX(), display.getBottom());
        filled.closeSubPath();

        g.setColour (colour.withAlpha (0.14f));
        g.fillPath (filled);
        g.setColour (on ? colour : col::muted);
        g.strokePath (trace, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));

        if (on)
        {
            const auto bar = std::fmod (seconds * beatsPerSecond / 4.0, 1.0);
            g.setColour (col::text.withAlpha (0.45f));
            g.fillRect (display.getX() + static_cast<float> (bar) * display.getWidth(), display.getY(), 1.0f, display.getHeight());
        }
    }

    paint::displayGlass (g, display, false);

    for (int k = 0; k < numShapes; ++k)
    {
        const auto box = shapeKeyBounds (k).toFloat();
        const auto selected = k == shape;

        if (selected)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.fillRoundedRectangle (box.expanded (2.0f), 6.0f);
            g.setGradientFill (juce::ColourGradient (col::keyDownTop, 0.0f, box.getY(), col::keyDownBottom, 0.0f, box.getBottom(), false));
            g.fillRoundedRectangle (box, theme::size::cornerSmall);
            paint::innerShadow (g, box, theme::size::cornerSmall, 0.8f, 4.0f);
            g.setColour (colour);
            g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (box.contains (mouse.toFloat()) ? col::keyHoverTop : col::shapeKeyTop, 0.0f, box.getY(),
                                                     col::shapeKeyBottom, 0.0f, box.getBottom(), false));
            g.fillRoundedRectangle (box, theme::size::cornerSmall);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillRect (box.reduced (2.0f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
            g.setColour (col::edgeDark);
            g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);
        }

        paint::shapeTrace (g, k, juce::Rectangle<float> (30.0f, 10.0f).withCentre ({ box.getCentreX(), box.getY() + 11.0f }),
                           selected ? colour : col::label, 1.5f, 2);

        g.setColour (selected ? col::text : col::label);
        g.setFont (theme::condensedFont (9.0f, theme::Weight::semiBold));
        theme::drawTracked (g, model::shapeName (k), { box.getX(), box.getY() + 19.0f, box.getWidth(), 10.0f }, 0.8f,
                            juce::Justification::horizontallyCentred);
    }
}

void RackView::paintRemoved (juce::Graphics& g, const Item& it) const
{
    const auto item = static_cast<int> (&it - items.data());
    const auto& unit = units[static_cast<size_t> (it.unit)];
    const auto b = it.bounds.toFloat();

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (b.toNearestInt());

        // The vent panel: vertical slits, 5 light and 3 dark.
        for (auto x = b.getX(); x < b.getRight(); x += 8.0f)
        {
            g.setColour (col::ventLight);
            g.fillRect (x, b.getY(), 5.0f, b.getHeight());
            g.setColour (col::ventDark);
            g.fillRect (x + 5.0f, b.getY(), 3.0f, b.getHeight());
        }

        g.setColour (col::ventEdge);
        g.fillRect (b.withHeight (1.0f));
        g.setColour (col::plateBottom);
        g.drawRoundedRectangle (b.reduced (0.5f), theme::size::cornerPlate, 1.0f);
    }

    const auto restore = keyBounds (item, Key::restore).toFloat();
    const auto name = juce::String (info (unit.module).displayName).toUpperCase();

    const auto nameFont = theme::condensedFont (13.0f, theme::Weight::bold);
    const auto nameW = 20.0f + std::ceil (theme::trackedWidth (nameFont, name, 1.56f));
    const auto infoFont = theme::monoFont (9.0f);
    const auto infoW = 16.0f + std::ceil (theme::trackedWidth (infoFont, removedText(), 0.9f));

    const auto infoBox = juce::Rectangle<float> (restore.getX() - 12.0f - infoW, b.getCentreY() - 9.0f, infoW, 18.0f);
    const auto nameBox = juce::Rectangle<float> (infoBox.getX() - 12.0f - nameW, b.getCentreY() - 11.0f, nameW, 22.0f);

    g.setColour (col::ventDark);
    g.fillRoundedRectangle (nameBox, 3.0f);
    g.fillRoundedRectangle (infoBox, 3.0f);

    g.setColour (col::label);
    g.setFont (nameFont);
    theme::drawTracked (g, name, nameBox, 1.56f, juce::Justification::horizontallyCentred);
    g.fillRect (nameBox.getX() + 10.0f, nameBox.getCentreY(), nameBox.getWidth() - 20.0f, 1.0f);   // struck through

    g.setFont (infoFont);
    theme::drawTracked (g, removedText(), infoBox, 0.9f, juce::Justification::horizontallyCentred);

    g.setColour (restore.contains (mouse.toFloat()) ? col::menuItem : col::removedText);
    g.fillRoundedRectangle (restore, theme::size::cornerSmall);
    g.setColour (col::line);
    g.drawRoundedRectangle (restore.reduced (0.5f), theme::size::cornerSmall, 1.0f);
    paint::icon (g, paint::Icon::undo, restore.withWidth (22.0f).translated (6.0f, 0.0f), 12.0f, col::textValue, 2.4f);
    g.setColour (col::textValue);
    g.setFont (theme::condensedFont (11.0f, theme::Weight::bold));
    theme::drawTracked (g, restoreText(), restore.withTrimmedLeft (28.0f), 1.54f, juce::Justification::left);
}

void RackView::paintSlot (juce::Graphics& g, const Item& it) const
{
    const auto b = it.bounds.toFloat().reduced (18.0f, 0.0f);
    const auto hot = addMenuOpen || b.contains (mouse.toFloat());

    g.setColour (col::segOff);
    g.fillRoundedRectangle (b, theme::size::cornerPlate);
    paint::dashedRect (g, b.reduced (0.5f), theme::size::cornerPlate, addMenuOpen ? col::amber : col::lineMid);

    const auto title = pb::tr ("add.title");
    const auto hint = pb::tr ("add.slotFree", model::moduleUnitCount (units) + 1);
    const auto titleFont = theme::condensedFont (12.0f, theme::Weight::bold);
    const auto hintFont = theme::monoFont (9.0f);
    const auto titleW = theme::trackedWidth (titleFont, title, 1.92f);
    const auto hintW = theme::trackedWidth (hintFont, hint, 0.9f);
    const auto total = 14.0f + 9.0f + titleW + 9.0f + hintW;
    auto x = b.getCentreX() - total * 0.5f;

    const auto ink = addMenuOpen ? col::amber : (hot ? col::text : col::light);
    paint::icon (g, paint::Icon::plus, { x, b.getCentreY() - 7.0f, 14.0f, 14.0f }, 14.0f, ink, 2.4f);
    x += 23.0f;

    g.setColour (ink);
    g.setFont (titleFont);
    theme::drawTracked (g, title, { x, b.getY(), titleW + 4.0f, b.getHeight() }, 1.92f, juce::Justification::left);
    x += titleW + 9.0f;

    g.setColour (col::textDim);
    g.setFont (hintFont);
    theme::drawTracked (g, hint, { x, b.getY(), hintW + 4.0f, b.getHeight() }, 0.9f, juce::Justification::left);
}

// --- mouse ---------------------------------------------------------------------------------------------

void RackView::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.getPosition();

    // The hand that carries, over everything a unit can be carried by.
    const auto over = itemAt (mouse);
    setMouseCursor (over >= 0 && carryBounds (over).contains (mouse) ? juce::MouseCursor::DraggingHandCursor
                                                                       : juce::MouseCursor::NormalCursor);
    repaint();
}

void RackView::mouseExit (const juce::MouseEvent&)
{
    mouse = { -1, -1 };
    repaint();
}

void RackView::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.getPosition();
    const auto item = itemAt (at);

    drag = Drag::none;

    if (item < 0)
        return;

    const auto& it = items[static_cast<size_t> (item)];

    if (it.form == Form::slot)
    {
        if (it.bounds.reduced (18, 0).contains (at) && onAddRequested != nullptr)
            onAddRequested();

        return;
    }

    const auto module = units[static_cast<size_t> (it.unit)].module;

    const auto call = [module] (const std::function<void (ModuleId)>& action)
    {
        if (action != nullptr)
            action (module);
    };

    for (const auto key : { Key::bypass, Key::lock, Key::reroll, Key::remove, Key::reset, Key::collapse, Key::restore })
    {
        if (! keyBounds (item, key).contains (at))
            continue;

        switch (key)
        {
            case Key::bypass:   call (onToggleBypass); return;
            case Key::lock:     call (onToggleLock); return;
            case Key::reroll:   call (onReroll); return;
            case Key::remove:   call (onRemove); return;
            case Key::reset:    call (onReset); return;
            case Key::restore:  call (onRestore); return;
            case Key::collapse:
                setOpenModule (std::nullopt);

                if (onOpenChanged != nullptr)
                    onOpenChanged (std::nullopt);
                return;
            case Key::open:     return;
        }
    }

    if (gripBounds (item).contains (at))
    {
        drag = Drag::grip;
        dragItem = item;
        pressY = lastY = event.y;
        carryFromName = false;
        return;
    }

    // The name carries the unit when it is moved and opens it when it is not (D-137). Which of the two it
    // was is known only when the mouse moves or comes up.
    if (it.form != Form::open && carryBounds (item).contains (at))
    {
        drag = Drag::pending;
        dragItem = item;
        pressY = lastY = event.y;
        carryFromName = true;
        return;
    }

    // The name opens the unit; in the open unit it closes it again.
    if (nameBounds (item).contains (at) && (it.form == Form::full || it.form == Form::strip || it.form == Form::open))
    {
        const auto next = it.form == Form::open ? std::optional<ModuleId>() : std::optional<ModuleId> (module);
        setOpenModule (next);

        if (onOpenChanged != nullptr)
            onOpenChanged (next);

        return;
    }

    if (it.form == Form::full)
    {
        const auto& cache = faces[static_cast<size_t> (it.unit)];

        for (int f = 0; f < static_cast<int> (cache.face.size()); ++f)
            if (knobBounds (item, f).expanded (11, 12).contains (at))
            {
                drag = Drag::knob;
                dragItem = item;
                dragField = cache.face[static_cast<size_t> (f)];
                dragValue = cache.fields[static_cast<size_t> (dragField)].position;
                lastY = event.y;
                return;
            }
    }

    if (module == ModuleId::time && onParamChanged != nullptr)
        for (int step = 0; step < 16; ++step)
            if (stepBounds (item, step).expanded (1, 2).contains (at))
            {
                const auto position = model::positionForStep (step);

                if (position >= 0 && playing.slotCount > 0)
                {
                    onParamChanged (module, slotKey (0, "position"), position);

                    if (onEditFinished != nullptr)
                        onEditFinished();
                }

                return;
            }

    if (it.form != Form::open || onParamChanged == nullptr)
        return;

    for (int m = 0; m < numTimeModes && module == ModuleId::time; ++m)
        if (modeKeyBounds (m).contains (at))
        {
            onParamChanged (module, slotKey (0, "mode"), m);

            if (onEditFinished != nullptr)
                onEditFinished();

            return;
        }

    for (int k = 0; k < numShapes && module != ModuleId::time && module != ModuleId::glue; ++k)
        if (shapeKeyBounds (k).contains (at))
        {
            onParamChanged (module, "Shape", k);

            if (onEditFinished != nullptr)
                onEditFinished();

            return;
        }

    // A slider: the click jumps to the place, then the drag follows (handoff 6). The 18 px control takes the
    // label row above it as well, so a click on the name lands too.
    for (int i = 0; i < static_cast<int> (openFields.size()); ++i)
    {
        const auto track = sliderBounds (i);

        // Six pixels either side as well, so both ends of the range are a click away (the value clamps).
        if (track.isEmpty() || ! track.withTop (track.getY() - 16).expanded (6, 0).contains (at))
            continue;

        drag = Drag::slider;
        dragItem = item;
        dragField = i;

        const auto& field = openFields[static_cast<size_t> (i)];
        onParamChanged (module, field.key, model::valueAt (field, static_cast<double> (at.x - track.getX()) / juce::jmax (1, track.getWidth())));
        return;
    }
}

void RackView::mouseDrag (const juce::MouseEvent& event)
{
    if (drag == Drag::none || dragItem < 0 || dragItem >= static_cast<int> (items.size()))
        return;

    const auto& it = items[static_cast<size_t> (dragItem)];

    // A few pixels decide between a click and a carry.
    if (drag == Drag::pending)
    {
        if (std::abs (event.y - pressY) < carryThreshold)
            return;

        drag = Drag::grip;
    }

    if (drag == Drag::grip)
    {
        lastY = event.y;
        repaint();
        return;
    }

    const auto module = units[static_cast<size_t> (it.unit)].module;

    if (drag == Drag::knob)
    {
        const auto& field = faces[static_cast<size_t> (it.unit)].fields[static_cast<size_t> (dragField)];
        const auto travel = knobTravel * (event.mods.isShiftDown() ? 5.0 : 1.0);

        dragValue = juce::jlimit (0.0, 1.0, dragValue - static_cast<double> (event.y - lastY) / travel);
        lastY = event.y;

        if (onParamChanged != nullptr)
            onParamChanged (module, field.key, model::valueAt (field, dragValue));

        return;
    }

    if (drag == Drag::slider && dragField < static_cast<int> (openFields.size()))
    {
        const auto track = sliderBounds (dragField);
        const auto& field = openFields[static_cast<size_t> (dragField)];

        if (onParamChanged != nullptr)
            onParamChanged (module, field.key, model::valueAt (field, static_cast<double> (event.x - track.getX()) / juce::jmax (1, track.getWidth())));
    }
}

void RackView::mouseUp (const juce::MouseEvent& event)
{
    const auto was = drag;
    const auto item = dragItem;
    drag = Drag::none;
    dragItem = -1;

    // Pressed on the name and never moved: that was a click, and a click opens the unit.
    if (was == Drag::pending && item >= 0 && item < static_cast<int> (items.size()) && items[static_cast<size_t> (item)].unit >= 0)
    {
        const auto module = units[static_cast<size_t> (items[static_cast<size_t> (item)].unit)].module;

        if (nameBounds (item).contains (event.getPosition()))
        {
            setOpenModule (module);

            if (onOpenChanged != nullptr)
                onOpenChanged (module);
        }

        return;
    }

    if (was == Drag::grip && item >= 0)
    {
        repaint();

        std::vector<int> movable;

        for (int i = 0; i < static_cast<int> (items.size()); ++i)
            if (items[static_cast<size_t> (i)].unit >= 0 && units[static_cast<size_t> (items[static_cast<size_t> (i)].unit)].module != ModuleId::glue
                && ! units[static_cast<size_t> (items[static_cast<size_t> (i)].unit)].removedByHand)
                movable.push_back (i);

        const auto from = static_cast<int> (std::find (movable.begin(), movable.end(), item) - movable.begin());
        const auto to = dropIndexFor (item, event.y - pressY);

        if (to == from && carryFromName && nameBounds (item).contains (event.getPosition()))
        {
            // Moved a little and came back: a click after all.
            const auto module = units[static_cast<size_t> (items[static_cast<size_t> (item)].unit)].module;
            setOpenModule (module);

            if (onOpenChanged != nullptr)
                onOpenChanged (module);

            return;
        }

        if (to < 0 || to == from || onReorder == nullptr)
            return;

        // The rack reports an insertion point in the chain as it stands. Moving down lands *after* the unit
        // it was dropped on, which is one further than its index (overrides::reorder takes the moved unit
        // out first).
        const auto module = units[static_cast<size_t> (items[static_cast<size_t> (item)].unit)].module;
        const auto target = units[static_cast<size_t> (items[static_cast<size_t> (movable[static_cast<size_t> (to)])].unit)].module;

        int chainIndex = -1;

        for (int i = 0; i < rolled.orderLength; ++i)
            if (static_cast<ModuleId> (rolled.order[i]) == target)
                chainIndex = i;

        if (chainIndex >= 0)
            onReorder (module, to > from ? chainIndex + 1 : chainIndex);

        return;
    }

    if ((was == Drag::knob || was == Drag::slider) && onEditFinished != nullptr)
        onEditFinished();
}

void RackView::mouseDoubleClick (const juce::MouseEvent& event)
{
    // Back to what the seed says, for this one value.
    const auto at = event.getPosition();
    const auto item = itemAt (at);

    if (item < 0 || onParamReset == nullptr)
        return;

    const auto& it = items[static_cast<size_t> (item)];

    if (it.unit < 0)
        return;

    const auto module = units[static_cast<size_t> (it.unit)].module;

    if (it.form == Form::full)
    {
        const auto& cache = faces[static_cast<size_t> (it.unit)];

        for (int f = 0; f < static_cast<int> (cache.face.size()); ++f)
            if (knobBounds (item, f).contains (at))
            {
                onParamReset (module, cache.fields[static_cast<size_t> (cache.face[static_cast<size_t> (f)])].key);
                return;
            }
    }

    if (it.form == Form::open)
        for (int i = 0; i < static_cast<int> (openFields.size()); ++i)
            if (sliderBounds (i).contains (at))
            {
                onParamReset (module, openFields[static_cast<size_t> (i)].key);
                return;
            }
}

} // namespace shufflefx::gui
