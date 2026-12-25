// The slot machine (DESIGN.md 12, D-145): geometry, states, the spin, and what a press reports.
//
// Each component is checked through the same geometry its mouse handling uses. The picture is checked by eye
// (`ShuffleFX_screenshots`); what is checked here is what a picture cannot show reliably - that nothing
// overlaps with one reel or eight, that a spin turns what it should and stops when it should, and that a press
// lands on exactly one thing.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "gui/AddModuleMenu.h"
#include "gui/ModuleModel.h"
#include "gui/ModulePanel.h"
#include "gui/ReelMotion.h"
#include "gui/SeedMenu.h"
#include "gui/SlotMachine.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <set>

using namespace shufflefx;
using namespace shufflefx::gui;
using Part = SlotMachine::Part;
using Hit = SlotMachine::Hit;

namespace
{

juce::MouseEvent eventAt (juce::Component& target, juce::Point<float> point)
{
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), point, juce::ModifierKeys(),
                             1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, juce::Time(), point, juce::Time(), 1, false);
}

void pressAt (juce::Component& target, juce::Point<float> point)
{
    target.mouseDown (eventAt (target, point));
    target.mouseUp (eventAt (target, point));
}

void pressAt (juce::Component& target, juce::Point<int> point) { pressAt (target, point.toFloat()); }

void dragFrom (juce::Component& target, juce::Point<float> from, std::initializer_list<juce::Point<float>> ways)
{
    target.mouseDown (eventAt (target, from));
    auto last = from;

    for (const auto way : ways)
        target.mouseDrag (eventAt (target, last = from + way));

    target.mouseUp (eventAt (target, last));
}

/** A machine that holds the chain of a seed, the way the processor builds it. */
struct Rig
{
    explicit Rig (std::uint32_t seed = initialSeedValue) : seedValue (seed), rolled (RecipeGenerator::generate (seed))
    {
        machine.onAdd = [this] { ++addRequests; };
        machine.onSpin = [this] (Motion m) { spins.push_back (m); };
        machine.onInstantToggled = [this] (bool on) { toggles.push_back (on); machine.setInstant (on); };
        refresh();
    }

    /** A machine with exactly `count` reels. */
    static std::uint32_t seedWith (int count)
    {
        auto value = 0x5EED0000u;

        while (RecipeGenerator::reelCountOf (value) != count)
            value = seed::nextForShuffle (value);

        return value;
    }

    void refresh (Motion motion = Motion::none, ModuleId moved = ModuleId::glue)
    {
        rolled = RecipeGenerator::generate (seedValue, overrides::locksFor (stored, rolled));
        overrides::applyOrder (rolled, stored);
        // As the processor does it: every lock carries its values and its place (D-135, D-137).
        overrides::holdLocks (stored, rolled, overrides::applyTo (rolled, stored));
        machine.setChain (overrides::applyTo (rolled, stored), rolled, &stored, 1.0, motion, moved);
    }

    ModuleId notOnMachine() const
    {
        for (int i = 0; i < numEffectModules; ++i)
            if (! model::inRack (machine.getUnits(), static_cast<ModuleId> (i)))
                return static_cast<ModuleId> (i);

        return ModuleId::glue;
    }

    void press (Hit hit)
    {
        REQUIRE (! machine.boundsOf (hit).isEmpty());
        pressAt (machine, machine.boundsOf (hit).getCentre());
    }

    void run (double milliseconds)
    {
        for (const auto end = clock + milliseconds; clock < end; clock += 10.0)
            machine.advance (clock);
    }

    std::uint32_t seedValue;
    Recipe rolled;
    Overrides stored;
    MachineArt art;
    SlotMachine machine { art };
    std::vector<Motion> spins;
    std::vector<bool> toggles;
    int addRequests = 0;
    double clock = 1.0;
};

template <typename Number>
void checkNoOverlap (const std::vector<juce::Rectangle<Number>>& boxes)
{
    for (size_t i = 0; i < boxes.size(); ++i)
        for (size_t j = i + 1; j < boxes.size(); ++j)
        {
            INFO ("box " << i << " " << boxes[i].toString() << " and box " << j << " " << boxes[j].toString());
            CHECK (! boxes[i].intersects (boxes[j]));
        }
}

} // namespace

TEST_CASE ("The faces are the ones that ship", "[machine][theme]")
{
    // D-23, D-133: compiled in, so the picture does not depend on what the machine happens to have.
    CHECK (theme::condensedFont (12.0f).getTypefaceName().startsWith ("Barlow"));
    CHECK (theme::monoFont (12.0f).getTypefaceName() == "JetBrains Mono");
    CHECK (theme::digitFont (12.0f).getTypefaceName().startsWith ("DSEG14"));

    // Three weights of the condensed face, and they are three different cuts.
    const auto semi = theme::condensedFont (12.0f, theme::Weight::semiBold).getTypefaceStyle();
    const auto bold = theme::condensedFont (12.0f, theme::Weight::bold).getTypefaceStyle();
    const auto extra = theme::condensedFont (12.0f, theme::Weight::extraBold).getTypefaceStyle();
    CHECK (semi != bold);
    CHECK (bold != extra);
}

TEST_CASE ("One reel per module, and nothing overlaps with one or with eight", "[machine][layout]")
{
    for (int reels = 1; reels <= model::maxRackModules; ++reels)
    {
        Rig rig (Rig::seedWith (reels));
        INFO (reels << " reels");
        REQUIRE (rig.machine.getReelCount() == reels);

        // The pictures of the cabinet have their windows centred on the same line for every number of reels.
        const auto row = SlotMachine::rowFor (reels);
        CHECK (std::abs (row.left + 0.5f * (static_cast<float> (reels) * row.pitch + 106.0f) - 652.0f) < 1.5f);

        std::vector<juce::Rectangle<float>> boxes { rig.machine.glueBounds() };

        for (const auto& part : rig.machine.getParts())
        {
            const auto box = rig.machine.boundsOf (part);
            INFO ("part " << static_cast<int> (part.part) << " reel " << part.reel << " index " << part.index);
            REQUIRE (! box.isEmpty());
            CHECK (rig.machine.getLocalBounds().toFloat().contains (box));
            CHECK (rig.machine.hitAt (box.getCentre()) == part);
            boxes.push_back (box);
        }

        checkNoOverlap (boxes);

        // Every reel has its keys and knobs under its own window, and Glue stands behind the last one.
        for (int i = 0; i < reels; ++i)
        {
            const auto strip = rig.machine.stripBounds (i).expanded (1.0f);

            for (const auto part : { Part::hold, Part::bypass, Part::reroll, Part::remove })
                CHECK (strip.contains (rig.machine.boundsOf ({ part, i })));

            CHECK (rig.machine.windowBounds (i).getRight() <= rig.machine.glueBounds().getX());
        }
    }
}

TEST_CASE ("The plus is there up to seven reels, whatever was taken out", "[machine][restore]")
{
    Rig rig (Rig::seedWith (3));

    while (! rig.machine.isFull())
    {
        CHECK (rig.machine.isEnabled ({ Part::add }));
        const auto before = rig.addRequests;
        rig.press ({ Part::add });
        CHECK (rig.addRequests == before + 1);

        const auto count = rig.machine.getReelCount();
        const auto module = rig.notOnMachine();
        overrides::add (rig.stored, rig.rolled, module);
        rig.refresh (Motion::single, module);

        // The new reel is the last one before Glue, turns alone, and is not on hold.
        REQUIRE (rig.machine.getReelCount() == count + 1);
        CHECK (rig.machine.getModule (count) == module);

        for (int i = 0; i <= count; ++i)
            CHECK (rig.machine.isSpinning (i) == (i == count));

        for (const auto& unit : rig.machine.getUnits())
            CHECK (! unit.locked);

        rig.run (20000.0);
    }

    CHECK (rig.machine.getReelCount() == 8);
    CHECK (! rig.machine.isEnabled ({ Part::add }));
    const auto before = rig.addRequests;
    rig.press ({ Part::add });
    CHECK (rig.addRequests == before);

    // Two out: the plus is back, and RESTORE under it brings the later one first.
    const auto first = rig.machine.getModule (0), second = rig.machine.getModule (1);
    overrides::remove (rig.stored, second);
    rig.refresh();
    overrides::remove (rig.stored, first);
    rig.refresh();

    CHECK (rig.machine.getReelCount() == 6);
    CHECK (rig.machine.isEnabled ({ Part::add }));
    CHECK (rig.machine.getRestorable() == first);

    ModuleId restored = ModuleId::glue;
    rig.machine.onRestore = [&restored] (ModuleId m) { restored = m; };
    rig.press ({ Part::restore });
    CHECK (restored == first);

    overrides::add (rig.stored, rig.rolled, first);
    rig.refresh();
    CHECK (rig.machine.getRestorable() == second);

    for (const auto& unit : rig.machine.getUnits())
        CHECK (! unit.locked);
}

TEST_CASE ("The last reel cannot be taken out", "[machine]")
{
    Rig rig (Rig::seedWith (1));
    auto removed = 0;
    rig.machine.onRemove = [&removed] (ModuleId) { ++removed; };

    CHECK (! rig.machine.isEnabled ({ Part::remove, 0 }));
    rig.press ({ Part::remove, 0 });
    CHECK (removed == 0);
}

TEST_CASE ("Every key reports its own module, once", "[machine]")
{
    Rig rig;
    std::vector<std::pair<Part, ModuleId>> told;
    const auto into = [&told] (Part part) { return [&told, part] (ModuleId m) { told.push_back ({ part, m }); }; };

    rig.machine.onOpen = into (Part::reel);
    rig.machine.onToggleHold = into (Part::hold);
    rig.machine.onToggleBypass = into (Part::bypass);
    rig.machine.onReroll = into (Part::reroll);
    rig.machine.onRemove = into (Part::remove);

    for (int i = 0; i < rig.machine.getReelCount(); ++i)
        for (const auto part : { Part::reel, Part::hold, Part::bypass, Part::reroll, Part::remove })
        {
            told.clear();
            rig.press ({ part, i });
            REQUIRE (told.size() == 1);
            CHECK (told[0] == std::pair (part, rig.machine.getModule (i)));
        }

    told.clear();
    rig.press ({ Part::glueBypass });
    REQUIRE (told.size() == 1);
    CHECK (told[0] == std::pair (Part::bypass, ModuleId::glue));

    // Undo and redo only when there is something, RELEASE ALL only when something is held.
    auto undone = 0, released = 0;
    rig.machine.onUndo = [&undone] { ++undone; };
    rig.machine.onReleaseAll = [&released] { ++released; };

    rig.press ({ Part::undo });
    rig.press ({ Part::releaseAll });
    CHECK (undone == 0);
    CHECK (released == 0);

    rig.machine.setUndoState (true, false);
    overrides::toggleLock (rig.stored, rig.rolled, rig.rolled, rig.machine.getModule (0));
    rig.refresh();
    rig.press ({ Part::undo });
    rig.press ({ Part::releaseAll });
    CHECK (undone == 1);
    CHECK (released == 1);

    std::vector<Mode> modes;
    rig.machine.onModeChosen = [&modes] (Mode m) { modes.push_back (m); };

    for (int m = 0; m < 4; ++m)
        rig.press ({ Part::mode, -1, m });

    CHECK (modes == std::vector<Mode> { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos });

    // A key left before letting go does not count.
    told.clear();
    dragFrom (rig.machine, rig.machine.boundsOf ({ Part::remove, 0 }).getCentre(), { { 0.0f, 80.0f } });
    CHECK (told.empty());
}

TEST_CASE ("The long spin keeps the last two reels back, the short one is over in seconds", "[machine][spin]")
{
    for (int reels = 1; reels <= 8; ++reels)
    {
        INFO (reels << " reels");
        const auto lever = planSpin (Motion::lever, reels);
        const auto instant = planSpin (Motion::instant, reels);
        REQUIRE (static_cast<int> (lever.size()) == reels);

        for (int i = 0; i < reels; ++i)
        {
            const auto& stop = lever[static_cast<size_t> (i)];
            CHECK (stop.slow == (i >= reels - 2));
            CHECK (! instant[static_cast<size_t> (i)].slow);
            CHECK (stop.faces > 0);

            if (i > 0)
            {
                const auto wait = stop.milliseconds - lever[static_cast<size_t> (i) - 1].milliseconds;
                CHECK (wait >= (stop.slow ? 2000.0 : 300.0));
                CHECK (instant[static_cast<size_t> (i)].milliseconds > instant[static_cast<size_t> (i) - 1].milliseconds);
            }
        }

        CHECK (instant.back().milliseconds <= 2500.0);
        CHECK (lever.back().milliseconds > 1.5 * instant.back().milliseconds);
    }

    // It never runs back far enough to see another face, and ends exactly on its own.
    for (const auto slow : { false, true })
    {
        CHECK (juce::exactlyEqual (reelEase (0.0, slow), 0.0));
        CHECK (juce::exactlyEqual (reelEase (1.0, slow), 1.0));
        CHECK (reelEase (0.5, slow) > 0.5);
    }

    CHECK (popScale (popLength (true) * 0.35, true) > 1.2);
    CHECK (juce::exactlyEqual (popScale (popLength (true), true), 1.0));
}

TEST_CASE ("A spin turns the free reels one after the other and leaves the held ones", "[machine][spin]")
{
    Rig rig;
    const auto count = rig.machine.getReelCount();
    REQUIRE (count == 5);

    const auto held = rig.machine.getModule (1);
    overrides::toggleLock (rig.stored, rig.rolled, rig.rolled, held);
    rig.refresh();
    rig.run (50.0);

    const auto start = rig.clock;
    rig.refresh (Motion::lever);
    CHECK (rig.machine.isSpinning());
    CHECK (! rig.machine.isSpinning (1));

    // Nothing on a turning reel gives away what it will be, and nothing on it can be pressed.
    for (const auto& part : rig.machine.getParts())
        if (part.reel >= 0)
            CHECK (part.reel == 1);

    CHECK (! rig.machine.isEnabled ({ Part::add }));

    const auto stops = planSpin (Motion::lever, count - 1);
    std::vector<double> stopped (static_cast<size_t> (count), 0.0);

    while (rig.machine.isSpinning() && rig.clock < start + 20000.0)
    {
        rig.run (10.0);

        for (int i = 0; i < count; ++i)
            if (! rig.machine.isSpinning (i) && stopped[static_cast<size_t> (i)] <= 0.0)
                stopped[static_cast<size_t> (i)] = rig.clock - start;
    }

    auto plan = stops.begin();

    for (int i = 0; i < count; ++i)
        if (i != 1)
        {
            INFO ("reel " << i);
            CHECK (std::abs (stopped[static_cast<size_t> (i)] - plan->milliseconds) < 40.0);
            ++plan;
        }

    CHECK (rig.machine.getModule (1) == held);
}

TEST_CASE ("INSTANT is a switch: it starts and ends no spin, the lever does", "[machine][spin][lever]")
{
    Rig rig;
    rig.run (50.0);

    rig.press ({ Part::instant });
    rig.run (1500.0);
    CHECK (rig.toggles == std::vector<bool> { true });
    CHECK (rig.spins.empty());

    // On: short, by a click on the lever and by hand.
    rig.press ({ Part::lever });
    rig.run (1500.0);
    CHECK (rig.spins == std::vector<Motion> { Motion::instant });

    const auto grip = rig.machine.boundsOf ({ Part::lever }).getCentre().withY (170.0f);
    dragFrom (rig.machine, grip, { { 0.0f, 120.0f }, { 0.0f, 260.0f } });
    rig.run (1500.0);
    CHECK (rig.spins == std::vector<Motion> { Motion::instant, Motion::instant });

    // While the reels turn it switches, and the spin runs on.
    rig.refresh (Motion::lever);
    rig.run (300.0);
    rig.press ({ Part::instant });
    CHECK (rig.toggles == std::vector<bool> { true, false });
    CHECK (rig.machine.isSpinning());
    CHECK (rig.spins.size() == 2);
    rig.run (20000.0);

    // Off again: long.
    rig.press ({ Part::lever });
    rig.run (1500.0);
    CHECK (rig.spins.back() == Motion::lever);
    CHECK (rig.spins.size() == 3);
}

TEST_CASE ("The lever spins once per pull: a click at once, a hand at the bottom", "[machine][lever]")
{
    Rig rig;
    rig.run (50.0);

    // A click spins on the spot. The lever then goes down and up, and spins nothing on the way.
    rig.press ({ Part::lever });
    CHECK (rig.spins == std::vector<Motion> { Motion::lever });
    rig.run (200.0);
    CHECK (rig.machine.getLeverFrame() > 0);
    rig.run (1300.0);
    CHECK (rig.spins.size() == 1);
    CHECK (rig.machine.getLeverFrame() == 0);

    // By hand, taking its time: not before it is all the way down, and only once.
    const auto grip = rig.machine.boundsOf ({ Part::lever }).getCentre().withY (170.0f);
    const auto pull = [&] (std::initializer_list<float> ways, double pause)
    {
        rig.machine.mouseDown (eventAt (rig.machine, grip));
        auto last = grip;

        for (const auto way : ways)
        {
            rig.run (pause);
            rig.machine.mouseDrag (eventAt (rig.machine, last = grip.translated (0.0f, way)));
        }

        rig.machine.mouseUp (eventAt (rig.machine, last));
    };

    pull ({ 30.0f, 60.0f }, 200.0);
    CHECK (rig.spins.size() == 1);
    rig.run (1500.0);
    CHECK (rig.spins.size() == 1);
    CHECK (rig.machine.getLeverFrame() == 0);

    pull ({ 120.0f, 260.0f, 230.0f, 260.0f }, 200.0);
    rig.run (1500.0);
    CHECK (rig.spins.size() == 2);

    // A quick press that slipped is a click; a quick one that got to the bottom has spun already.
    pull ({ 30.0f, 60.0f }, 50.0);
    CHECK (rig.spins.size() == 3);
    rig.run (1500.0);
    CHECK (rig.spins.size() == 3);

    pull ({ 120.0f, 260.0f }, 50.0);
    CHECK (rig.spins.size() == 4);
    rig.run (1500.0);
    CHECK (rig.spins.size() == 4);

    // While the reels turn it spins them anew, both ways.
    rig.refresh (Motion::lever);
    rig.run (300.0);
    REQUIRE (rig.machine.isSpinning());
    rig.press ({ Part::lever });
    CHECK (rig.spins.size() == 5);
    pull ({ 120.0f, 260.0f }, 200.0);
    CHECK (rig.spins.size() == 6);
}

TEST_CASE ("The reels turn before anybody knows what comes, for as long as it takes", "[machine][spin]")
{
    Rig rig;
    rig.run (50.0);
    const auto held = rig.machine.getModule (1);
    overrides::toggleLock (rig.stored, rig.rolled, rig.rolled, held);
    rig.refresh();

    rig.machine.spinBlind();
    CHECK (rig.machine.isBlind());

    for (int i = 0; i < rig.machine.getReelCount(); ++i)
        CHECK (rig.machine.isSpinning (i) == (i != 1));

    // Longer than any spin, through a refresh and another click.
    rig.run (15000.0);
    rig.refresh();
    rig.machine.spinBlind();
    rig.run (15000.0);
    CHECK (rig.machine.isBlind());
    CHECK (rig.machine.isSpinning());

    // The chain arrives: from there it is a spin like any other.
    rig.refresh (Motion::instant);
    CHECK (! rig.machine.isBlind());
    CHECK (rig.machine.isSpinning());
    rig.run (3000.0);
    CHECK (! rig.machine.isSpinning());

    // Or it never does.
    rig.machine.spinBlind();
    rig.run (200.0);
    rig.machine.standStill();
    CHECK (! rig.machine.isBlind());
    CHECK (! rig.machine.isSpinning());
}

TEST_CASE ("Quick clicks on the lever: a new chain each, and the drums end on the last one", "[machine][spin][lever]")
{
    Rig rig;
    rig.run (50.0);
    std::set<std::uint32_t> seeds { rig.seedValue };

    rig.machine.onSpin = [&] (Motion motion)
    {
        do rig.seedValue = seed::nextForShuffle (rig.seedValue);
        while (RecipeGenerator::reelCountOf (rig.seedValue) != 5);

        seeds.insert (rig.seedValue);
        rig.refresh (motion);
    };

    const auto window = [&rig]
    {
        // Twice: the second picture at the same moment has no blur in it.
        juce::Image image (juce::Image::ARGB, rig.machine.getWidth(), rig.machine.getHeight(), true, juce::SoftwareImageType());

        for (int i = 0; i < 2; ++i)
        {
            juce::Graphics g (image);
            rig.machine.paint (g);
        }

        std::vector<juce::uint32> pixels;
        const auto area = rig.machine.windowBounds (0).toNearestInt().reduced (30);

        for (int y = area.getY(); y < area.getBottom(); y += 5)
            for (int x = area.getX(); x < area.getRight(); x += 5)
                pixels.push_back (image.getPixelAt (x, y).getARGB());

        return pixels;
    };

    rig.press ({ Part::lever });

    // Cut off right after the start, on the way, and shortly before it stands: the drum does not jump.
    for (const auto wait : { 30.0, 300.0, 1200.0 })
    {
        INFO ("after " << wait);
        rig.run (wait);
        REQUIRE (rig.machine.isSpinning (0));
        const auto before = window();
        rig.press ({ Part::lever });
        const bool same = window() == before;
        CHECK (same);
    }

    CHECK (seeds.size() == 5);
    rig.run (20000.0);
    CHECK (! rig.machine.isSpinning());
    REQUIRE (rig.machine.getReelCount() == 5);

    // The drums show what the units say: the same picture as a machine that never turned.
    const auto spun = window();
    Rig still (rig.seedValue);
    still.run (50.0);

    for (int i = 0; i < 5; ++i)
        CHECK (rig.machine.getModule (i) == still.machine.getModule (i));

    rig.refresh();
    const bool stands = window() == spun;
    CHECK (stands);
}

TEST_CASE ("A knob drag reports values and one finished edit", "[machine]")
{
    Rig rig;
    std::vector<double> values;
    auto finished = 0;
    rig.machine.onParamChanged = [&values] (ModuleId, const juce::String&, double v) { values.push_back (v); };
    rig.machine.onEditFinished = [&finished] { ++finished; };

    dragFrom (rig.machine, rig.machine.boundsOf ({ Part::knob, 0, 1 }).getCentre(), { { 0.0f, -20.0f }, { 0.0f, -40.0f } });
    CHECK (values.size() == 2);
    CHECK (finished == 1);

    // A click without a drag changes nothing and is no step for undo.
    rig.press ({ Part::knob, 0, 1 });
    CHECK (values.size() == 2);
    CHECK (finished == 1);
}

TEST_CASE ("A master knob drags vertically and reports one gesture", "[machine][master]")
{
    Rig rig;
    rig.machine.setControl (SlotMachine::Control::amount, 0.5, 0.0, "50 %");

    std::vector<double> values;
    auto starts = 0, ends = 0;
    rig.machine.onValueChange = [&values] (SlotMachine::Control, double v) { values.push_back (v); };
    rig.machine.onGestureStart = [&starts] (SlotMachine::Control) { ++starts; };
    rig.machine.onGestureEnd = [&ends] (SlotMachine::Control) { ++ends; };

    // Sideways does nothing, up is more: 14 of 140.
    dragFrom (rig.machine, rig.machine.boundsOf ({ Part::master, -1, static_cast<int> (SlotMachine::Control::amount) }).getCentre(),
              { { 40.0f, 0.0f }, { 40.0f, -14.0f } });

    REQUIRE (values.size() == 2);
    CHECK (std::abs (values[0] - 0.5) < 1.0e-6);
    CHECK (std::abs (values[1] - 0.6) < 1.0e-6);
    CHECK (starts == 1);
    CHECK (ends == 1);
}

TEST_CASE ("A reel carried sideways lands where it was dropped, and an unsteady click opens it", "[machine][carry]")
{
    Rig rig;
    const auto first = rig.machine.getModule (0), second = rig.machine.getModule (1), third = rig.machine.getModule (2);

    ModuleId moved = ModuleId::glue, opened = ModuleId::glue;
    auto toIndex = -1;
    rig.machine.onReorder = [&] (ModuleId m, int index) { moved = m; toIndex = index; };
    rig.machine.onOpen = [&opened] (ModuleId m) { opened = m; };

    const auto pitch = SlotMachine::rowFor (rig.machine.getReelCount()).pitch;
    const auto from = rig.machine.windowBounds (0).getCentre();

    dragFrom (rig.machine, from, { { 30.0f, 0.0f }, { 1.1f * pitch, 0.0f } });
    CHECK (moved == first);
    CHECK (opened == ModuleId::glue);
    REQUIRE (toIndex == 2);

    overrides::reorder (rig.stored, rig.rolled, moved, toIndex);
    rig.refresh();
    CHECK (rig.machine.getModule (0) == second);
    CHECK (rig.machine.getModule (1) == first);
    CHECK (rig.machine.getModule (2) == third);

    // Out and back, or barely moved: a click.
    moved = ModuleId::glue;
    dragFrom (rig.machine, from, { { 14.0f, 0.0f }, { 2.0f, 0.0f } });
    CHECK (moved == ModuleId::glue);
    CHECK (opened == second);

    opened = ModuleId::glue;
    dragFrom (rig.machine, from, { { 6.0f, 3.0f } });
    CHECK (opened == second);
}

TEST_CASE ("The open module shows every value once, for every module", "[machine][panel]")
{
    for (int m = 0; m < numModules; ++m)
        for (std::uint32_t k = 0; k < 12; ++k)
        {
            const auto module = static_cast<ModuleId> (m);
            const auto recipe = RecipeGenerator::generate (0x5EED0000u + k * 7919u);
            const auto units = model::buildUnits (recipe, recipe, nullptr);
            const auto unit = std::find_if (units.begin(), units.end(), [module] (const auto& u) { return u.module == module; });

            if (unit == units.end())
                continue;

            INFO (info (module).displayName << " seed " << k);
            MachineArt art;
            ModulePanel panel (art);
            const auto fields = model::buildFields (recipe, recipe, module, nullptr, 1.0);
            panel.setModule (*unit, fields, recipe);

            std::vector<juce::Rectangle<float>> boxes;

            for (const auto key : { ModulePanel::Key::hold, ModulePanel::Key::bypass, ModulePanel::Key::reroll,
                                    ModulePanel::Key::reset, ModulePanel::Key::close })
                boxes.push_back (panel.keyBounds (key));

            for (int f = 0; f < panel.getFieldCount(); ++f)
                boxes.push_back (panel.fieldBounds (f));

            if (panel.hasShape())
                for (int s = 0; s < numShapes; ++s)
                    boxes.push_back (panel.shapeBounds (s));

            if (panel.hasShape() || panel.hasSteps())
                boxes.push_back (panel.displayBounds());

            for (const auto& box : boxes)
                CHECK (panel.panelBounds().contains (box));

            checkNoOverlap (boxes);

            // Every value is a slider, except the shape, which has its keys.
            CHECK (panel.getFieldCount() + (panel.hasShape() ? 1 : 0) == static_cast<int> (std::count_if (fields.begin(), fields.end(), [] (const auto& f) { return ! f.blank; })));

            // A drag on a slider reports its own key, and one finished edit.
            std::set<juce::String> keys;
            auto finished = 0;
            panel.onParamChanged = [&keys] (ModuleId, const juce::String& key, double) { keys.insert (key); };
            panel.onEditFinished = [&finished] { ++finished; };

            for (int f = 0; f < panel.getFieldCount(); ++f)
            {
                keys.clear();
                finished = 0;
                const auto box = panel.fieldBounds (f);
                dragFrom (panel, { box.getX() + 30.0f, box.getBottom() - 12.0f }, { { 40.0f, 0.0f } });
                CHECK (keys == std::set<juce::String> { juce::String (panel.getField (f).key) });
                CHECK (finished == 1);
            }
        }
}

TEST_CASE ("The open module leaves the header and the console to the machine", "[machine][panel]")
{
    MachineArt art;
    ModulePanel panel (art);
    AddModuleMenu menu (art);
    Rig rig;

    for (const auto part : { Part::seeds, Part::undo, Part::releaseAll, Part::instant })
    {
        const auto at = rig.machine.boundsOf ({ part }).getCentre().toInt();
        CHECK (! panel.hitTest (at.x, at.y));
        CHECK (! menu.hitTest (at.x, at.y));
    }

    CHECK (panel.hitTest (600, 400));

    auto closed = 0;
    panel.onClose = [&closed] { ++closed; };
    pressAt (panel, juce::Point<float> (5.0f, 400.0f));
    pressAt (panel, panel.keyBounds (ModulePanel::Key::close).getCentre());
    CHECK (closed == 2);
}

TEST_CASE ("The front plate shows four values and never the shape choice", "[machine][model]")
{
    const auto generated = RecipeGenerator::generate (0x5EED1234u);

    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto fields = model::buildFields (generated, generated, module, nullptr, 1.0);
        const auto face = model::faceFields (fields, module);

        INFO (info (module).displayName);
        CHECK (face.size() <= 4);

        for (const auto f : face)
            CHECK (fields[static_cast<size_t> (f)].key != "Shape");

        if (module == ModuleId::time && generated.slotCount > 0)
        {
            REQUIRE (face.size() == 4);
            CHECK (fields[static_cast<size_t> (face[0])].key == "slot0.mode");
            CHECK (fields[static_cast<size_t> (face[1])].key == "slot0.length");
            CHECK (fields[static_cast<size_t> (face[2])].key == "slot0.every");
            CHECK (fields[static_cast<size_t> (face[3])].key == "slot0.position");
        }
        else if (module != ModuleId::glue && module != ModuleId::time)
        {
            CHECK (face.size() == 4);
        }
    }
}

TEST_CASE ("The cyan mark marks an edit, not a lock", "[machine][model]")
{
    // A lock stores the rolled values to hold the sound (DESIGN.md 10.2); a dot on every one of them was the
    // first version of the old panel, and the screenshot showed it.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    ModuleId module = ModuleId::glue;

    for (int i = 0; i < generated.orderLength && module == ModuleId::glue; ++i)
        if (paramTable (static_cast<ModuleId> (generated.order[i])).count > 0)
            module = static_cast<ModuleId> (generated.order[i]);

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::toggleLock (stored, generated, generated, module);

    for (const auto& field : model::buildFields (overrides::applyTo (generated, stored), generated, module, &stored, 1.0))
        CHECK (! field.edited);

    const auto table = paramTable (module);
    auto index = -1;

    for (int i = 0; i < table.count && index < 0; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            index = i;

    REQUIRE (index >= 0);

    const auto range = model::editRange (generated, module, index);
    overrides::setParam (stored, module, table.specs[index].name, range.maximum);

    const auto fields = model::buildFields (overrides::applyTo (generated, stored), generated, module, &stored, 1.0);
    CHECK (fields[static_cast<size_t> (index)].edited);
}

TEST_CASE ("A Time step selects a slot position only where a slot may start", "[machine][model]")
{
    for (int step = 0; step < 16; ++step)
    {
        const auto position = model::positionForStep (step);

        if (position >= 0)
            CHECK (juce::roundToInt ((timePositions[position] - 1.0) * 4.0) == step);
    }

    // Beat 3 is the ninth sixteenth, beat 4.75 the last.
    CHECK (model::positionForStep (8) == 0);
    CHECK (model::positionForStep (15) == numTimePositions - 1);
    CHECK (model::positionForStep (0) == -1);
}

TEST_CASE ("The add menu offers what the machine does not hold, up to eight", "[machine][menu]")
{
    Rig rig;
    AddModuleMenu menu (rig.art);
    menu.setUnits (rig.machine.getUnits());

    std::vector<juce::Rectangle<float>> boxes { menu.randomBounds(), menu.closeBounds() };

    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        INFO (info (module).displayName);
        CHECK (menu.isAvailable (module) == ! model::inRack (rig.machine.getUnits(), module));
        CHECK (menu.panelBounds().contains (menu.itemBounds (i)));
        boxes.push_back (menu.itemBounds (i));
    }

    checkNoOverlap (boxes);
    CHECK (! menu.isAvailable (ModuleId::glue));

    std::vector<ModuleId> added;
    auto dismissed = 0, random = 0;
    menu.onAdd = [&added] (ModuleId m) { added.push_back (m); };
    menu.onDismiss = [&dismissed] { ++dismissed; };
    menu.onRandom = [&random] { ++random; };

    std::vector<ModuleId> expected;

    for (int i = 0; i < numEffectModules; ++i)
    {
        pressAt (menu, menu.itemBounds (i).getCentre());

        if (menu.isAvailable (static_cast<ModuleId> (i)))
            expected.push_back (static_cast<ModuleId> (i));
    }

    CHECK (added == expected);
    pressAt (menu, menu.randomBounds().getCentre());
    CHECK (random == 1);
    pressAt (menu, juce::Point<float> (5.0f, 400.0f));
    CHECK (dismissed == 1);

    // Eight reels: nothing more goes in.
    while (! rig.machine.isFull())
    {
        overrides::add (rig.stored, rig.rolled, rig.notOnMachine());
        rig.refresh();
    }

    menu.setUnits (rig.machine.getUnits());

    for (int i = 0; i < numEffectModules; ++i)
        CHECK (! menu.isAvailable (static_cast<ModuleId> (i)));
}

TEST_CASE ("The seed menu refuses a seed that does not load", "[machine][menu]")
{
    SeedMenu menu;
    menu.setSize (theme::size::windowWidth, theme::size::windowHeight);
    menu.setSeedText ("V5-0000-000", "V5-0000-000");
    menu.setHistory ({ "V5-AAAA-AAA", "V5-BBBB-BBB" });
    menu.prepareToShow();

    juce::StringArray asked;
    menu.onLoad = [&asked] (const juce::String& text) { asked.add (text); return text == "V5-BBBB-BBB"; };

    // A row that loads and one that does not: the second turns the field red.
    pressAt (menu, menu.rowBounds (1).getCentre().withX (menu.rowBounds (1).getX() + 20));
    CHECK (! menu.isInvalid());
    pressAt (menu, menu.rowBounds (0).getCentre().withX (menu.rowBounds (0).getX() + 20));
    CHECK (menu.isInvalid());
    CHECK (asked == juce::StringArray ({ "V5-BBBB-BBB", "V5-AAAA-AAA" }));

    // The star on a row toggles that row's seed, not the current one.
    juce::String starred;
    menu.onToggleFavorite = [&starred] (const juce::String& s) { starred = s; };
    pressAt (menu, menu.starBounds (0).getCentre());
    CHECK (starred == "V5-AAAA-AAA");

    // Name, save, copy, export and import sit in the popover, apart; save and export pass the typed name.
    {
        std::vector<juce::Rectangle<int>> keys { menu.fieldBounds(), menu.loadBounds(), menu.nameBounds(), menu.saveBounds(),
                                                 menu.copyBounds(), menu.exportBounds(), menu.importBounds(),
                                                 menu.tabBounds (SeedMenu::Tab::history), menu.listBounds() };

        for (const auto& key : keys)
            CHECK (menu.panelBounds().contains (key));

        checkNoOverlap (keys);

        juce::String saved = "-", exported = "-";
        auto imports = 0;
        menu.onSaveFavorite = [&saved] (const juce::String& n) { saved = n; };
        menu.onExport = [&exported] (const juce::String& n) { exported = n; };
        menu.onImport = [&imports] { ++imports; };

        menu.getNameField().setText ("Mein Groove", false);
        pressAt (menu, menu.saveBounds().getCentre());
        pressAt (menu, menu.exportBounds().getCentre());
        pressAt (menu, menu.importBounds().getCentre());

        CHECK (saved == "Mein Groove");
        CHECK (exported == "Mein Groove");
        CHECK (imports == 1);
    }

    // Outside the popover is a dismissal.
    auto dismissed = 0;
    menu.onDismiss = [&dismissed] { ++dismissed; };
    pressAt (menu, juce::Point<int> (900, 600));
    CHECK (dismissed == 1);
}

TEST_CASE ("Every component paints a real chain without failing", "[machine][paint]")
{
    // Not a screenshot test: no file is written. It proves that each painter runs over a real chain in every
    // form, which is where a bad index would show, and that a turning reel looks different from a standing one.
    juce::Image image (juce::Image::ARGB, theme::size::windowWidth, theme::size::windowHeight, true);

    const auto render = [&image] (juce::Component& component)
    {
        juce::Graphics g (image);
        component.paintEntireComponent (g, true);
    };

    const auto window = [&image] (const SlotMachine& machine)
    {
        std::vector<juce::uint32> pixels;
        const auto area = machine.windowBounds (0).toNearestInt().reduced (30);

        for (int y = area.getY(); y < area.getBottom(); y += 5)
            for (int x = area.getX(); x < area.getRight(); x += 5)
                pixels.push_back (image.getPixelAt (x, y).getARGB());

        return pixels;
    };

    for (const auto reels : { 1, 5, 8 })
    {
        Rig rig (Rig::seedWith (reels));
        rig.machine.setSignal (std::vector<float> (72, 0.3f), std::vector<float> (72, -0.2f));
        rig.machine.setLevels (0.8f, 0.95f);
        rig.machine.setSeedText ("V10-59NH-T1Z");
        rig.machine.setEdited (true);
        rig.run (50.0);
        render (rig.machine);
        const auto standing = window (rig.machine);

        rig.refresh (Motion::lever);
        rig.run (400.0);
        render (rig.machine);
        const auto turning = window (rig.machine);
        const bool moves = turning != standing;
        CHECK (moves);

        rig.run (20000.0);
        render (rig.machine);
        const bool stopped = window (rig.machine) != turning;
        CHECK (stopped);
    }

    Rig rig (Rig::seedWith (8));
    const auto recipe = overrides::applyTo (rig.rolled, rig.stored);
    ModulePanel panel (rig.art);

    for (const auto& unit : rig.machine.getUnits())
    {
        panel.setModule (unit, model::buildFields (recipe, rig.rolled, unit.module, &rig.stored, 1.0), recipe);
        render (panel);
    }

    AddModuleMenu menu (rig.art);
    menu.setUnits (rig.machine.getUnits());
    render (menu);
}
