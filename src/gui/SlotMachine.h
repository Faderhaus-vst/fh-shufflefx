#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "gui/MachineArt.h"
#include "gui/ModuleModel.h"
#include "gui/Paint.h"
#include "gui/ReelMotion.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace shufflefx::gui
{

/** The slot machine (DESIGN.md 12, D-145): the whole panel at its design size of 1414 x 820.

    One reel per module, one to eight, and Glue as the fixed drum behind them. The lever spins them: long,
    or short while INSTANT is on. Under every reel its keys and four knobs, under Glue the plus and RESTORE. The
    console carries the display, the five master knobs and the style.

    The component draws and reports. Every place that can be pressed has one name (`Part`) and one rectangle
    (`boundsOf`), used by the painting, the mouse and the tests alike. Time comes in through `advance`, so a
    test can run a spin without waiting for it. */
class SlotMachine final : public juce::Component,
                          public juce::TooltipClient
{
public:
    enum class Control { globalMix, amount, width, inGain, outGain };
    static constexpr int numControls = 5;

    enum class Part
    {
        none, seeds, undo, redo, releaseAll,
        reel, hold, bypass, reroll, remove, knob,          ///< `reel` says which, `index` which knob
        glueBypass, add, restore,
        master, mode,                                      ///< `index`: the Control, the Mode
        instant, lever
    };

    struct Hit
    {
        Part part = Part::none;
        int reel = -1;
        int index = -1;

        bool operator== (const Hit& other) const noexcept
        {
            return part == other.part && reel == other.reel && index == other.index;
        }
    };

    explicit SlotMachine (MachineArt& pictures);

    // --- what it shows -----------------------------------------------------------------------------------

    /** The chain. `playing` is what the engine has, `rolled` what the seed says. `motion` says how it came
        about: a spin turns every reel that is not held, `single` turns only `moved`. */
    void setChain (const Recipe& playing, const Recipe& rolled, const Overrides* stored, double amount,
                   Motion motion = Motion::none, ModuleId moved = ModuleId::glue);

    void setSeedText (const juce::String& text);
    void setEdited (bool edited);
    void setMode (Mode mode);

    /** INSTANT is on: the next pull of the lever spins short. A spin that runs is not touched. */
    void setInstant (bool on);
    void setUndoState (bool canUndo, bool canRedo);
    void setHostInfo (double sampleRate, int latencySamples);
    void setControl (Control control, double normalised, double origin, const juce::String& reading);
    void setSignal (const std::vector<float>& in, const std::vector<float>& out);
    void setLevels (float left, float right);

    /** Moves everything that moves by itself to `nowMs`: reels, bulbs, lever. */
    void advance (double nowMs);

    /** Turns every reel that is not held, before anybody knows what comes. The next chain that arrives as a
        spin takes the drums over from where they are (D-146). */
    void spinBlind();
    bool isBlind() const noexcept;

    /** Ends that without a new chain. */
    void standStill();

    bool isSpinning() const noexcept;
    bool isSpinning (int reel) const noexcept;

    const std::vector<model::Unit>& getUnits() const noexcept { return units; }
    const juce::String& getHostText() const noexcept { return hostText; }
    const juce::String& getLatencyText() const noexcept { return latencyText; }
    int getLeverFrame() const noexcept { return leverFrame; }
    int getReelCount() const noexcept { return static_cast<int> (reels.size()); }
    ModuleId getModule (int reel) const noexcept;
    bool isFull() const noexcept { return getReelCount() >= model::maxRackModules; }

    /** The module RESTORE brings back: the last one taken out, or Glue when there is none. */
    ModuleId getRestorable() const noexcept;

    // --- what it reports ---------------------------------------------------------------------------------
    std::function<void (Motion)> onSpin;                       ///< the lever, also while the reels turn: `lever` or `instant`
    std::function<void (bool on)> onInstantToggled;
    std::function<void()> onSeeds, onUndo, onRedo, onReleaseAll, onAdd;
    std::function<void (ModuleId)> onOpen, onToggleHold, onToggleBypass, onReroll, onRemove, onRestore;
    std::function<void (ModuleId, int toIndex)> onReorder;     ///< an insertion point, see `overrides::reorder`
    std::function<void (Mode)> onModeChosen;

    std::function<void (ModuleId, const juce::String& key, double value)> onParamChanged;
    std::function<void (ModuleId, const juce::String& key)> onParamReset;
    std::function<void()> onEditFinished;

    std::function<void (Control, double normalised)> onValueChange;
    std::function<void (Control)> onGestureStart, onGestureEnd, onDefaultRequested, onHostMenuRequested;

    // --- geometry, on the sheet ----------------------------------------------------------------------------
    struct ReelRow { float pitch = 0.0f, width = 0.0f, left = 0.0f, glue = 0.0f; };
    static ReelRow rowFor (int reels) noexcept;

    juce::Rectangle<float> windowBounds (int reel) const noexcept;
    juce::Rectangle<float> stripBounds (int reel) const noexcept;
    juce::Rectangle<float> glueBounds() const noexcept;

    /** Where a part is, or empty when it is not there now. */
    juce::Rectangle<float> boundsOf (Hit hit) const;

    /** Everything there is to press at the moment, disabled or not. */
    std::vector<Hit> getParts() const;
    Hit hitAt (juce::Point<float> position) const;
    bool isEnabled (Hit hit) const;

    // Component
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    struct Reel
    {
        ModuleId module = ModuleId::glue;
        model::Unit unit;
        std::vector<model::Field> fields;
        std::vector<int> face;                   ///< which fields the four knobs show

        // The drum. Faces are numbered without end; `target` is the one that stands in the window.
        std::uint32_t salt = 0;
        int from = 0, target = 0;
        double startPosition = 0.0;              ///< where the spin began: between two faces when it cut off another
        ModuleId fromModule = ModuleId::glue;
        double startMs = 0.0, stopMs = 0.0, glowMs = 0.0;
        bool turning = false, popping = false, slow = false;
        bool blind = false;                      ///< turning without a target
        double lastPosition = 0.0;
        juce::Image picture;

        ModuleId faceAt (int index) const noexcept;
        double positionAt (double nowMs) const noexcept;
    };

    struct ControlState { double position = 0.0, origin = 0.0; juce::String reading; };

    double carryOn (Reel& reel, ModuleId before);
    void turn (Reel& reel, const ReelStop& stop, ModuleId before);
    void renderDrum (Reel& reel, float width);
    void press (Hit hit);
    void pullLever();
    void dragKnob (const juce::MouseEvent&);
    void repaintPart (Hit hit);
    void repaintReel (int reel);
    int insertionAt (float x) const noexcept;

    void paintHeader (juce::Graphics&);
    void paintBulbs (juce::Graphics&);
    void paintReel (juce::Graphics&, int reel, juce::Point<float> shift);
    void paintStrip (juce::Graphics&, int reel);
    void paintGlue (juce::Graphics&);
    void paintConsole (juce::Graphics&);
    void paintKey (juce::Graphics&, Hit hit, Sprite sprite, const juce::String& caption, float fontSize, juce::Colour ink,
                   theme::Weight weight = theme::Weight::bold, float tracking = 0.8f);
    void paintIconKey (juce::Graphics&, Hit hit, Sprite sprite, paint::Icon symbol, float size, juce::Colour ink, float stroke = 3.0f);

    MachineArt& art;

    std::vector<Reel> reels;
    std::vector<model::Unit> units;
    std::vector<ModuleId> takenOut;              ///< in the order they were taken out
    bool glueBypassed = false;
    std::uint32_t nextSalt = 1;

    juce::String seedText, hostText, latencyText;
    bool edited = false, undoPossible = false, redoPossible = false;
    Mode mode = Mode::rhythmic;
    bool instantOn = false;
    std::array<ControlState, numControls> controls;
    std::vector<float> signalIn, signalOut;
    std::array<float, 2> levels {};

    double now = 0.0;
    bool bulbPhase = false;
    double nextBulbMs = 0.0;
    int leverFrame = 0, leverStep = 0;           ///< +1 on the way down, -1 on the way up
    double nextLeverMs = 0.0, leverPressedMs = 0.0;
    bool leverFired = false;                     ///< this press has spun already

    Hit hover, pressed;
    juce::Point<float> pressedAt;
    double dragValue = 0.0;                      ///< runs on between the steps of a stepped knob
    bool dragged = false;
    float carriedBy = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlotMachine)
};

} // namespace shufflefx::gui
