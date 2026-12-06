#pragma once

#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

namespace shufflefx::gui
{

/** The master column (DESIGN.md 12.1, handoff 1): title, signal display, two level meters, the Global Mix
    knob with its LCD, and the four small knobs Amount, Width, In gain and Out gain.

    The five knobs are host parameters. This component draws them and takes the mouse; what a value means
    and where it is written is the editor's business (it maps a `Control` to a parameter). */
class MasterSection final : public juce::Component
{
public:
    enum class Control { globalMix, amount, width, inGain, outGain };
    static constexpr int numControls = 5;

    MasterSection();

    /** One control's state: its normalised value, where its arc starts, and the text under it. */
    void setControl (Control control, double normalised, double origin, const juce::String& text);

    /** The signal history, oldest first, -1..1, and the output levels 0..1 per channel. */
    void setSignal (const std::vector<float>& input, const std::vector<float>& output);
    void setLevels (float left, float right);

    std::function<void (Control, double normalised)> onValueChange;
    std::function<void (Control)> onGestureStart, onGestureEnd, onDefaultRequested, onHostMenuRequested;

    // --- geometry --------------------------------------------------------------------------------------
    juce::Rectangle<int> knobBounds (Control control) const noexcept;   ///< the knob drawing itself
    juce::Rectangle<int> displayBounds() const noexcept;
    juce::Rectangle<int> meterBounds (int channel) const noexcept;
    juce::Rectangle<int> mixLcdBounds() const noexcept;

    /** Which control a press at `point` lands on, if any. */
    int controlAt (juce::Point<int> point) const noexcept;

    /** Pixels of vertical travel for the whole range. */
    static constexpr double travelSmall = 140.0;
    static constexpr double travelMix = 200.0;
    static constexpr double fineFactor = 5.0;

    static constexpr int meterSegments = 22;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct State
    {
        double value = 0.0, origin = 0.0;
        juce::String text;
    };

    std::array<State, numControls> controls {};
    std::vector<float> signalIn, signalOut;
    float levelLeft = 0.0f, levelRight = 0.0f;

    int dragging = -1;
    double dragValue = 0.0;
    int lastY = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterSection)
};

} // namespace shufflefx::gui
