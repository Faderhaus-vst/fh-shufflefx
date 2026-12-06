#pragma once

#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace shufflefx::gui
{

/** The four regions of the window (DESIGN.md 12.1, handoff section 1).

    | region   | x   | y   | w   | h   |
    |----------|-----|-----|-----|-----|
    | header   | 0   | 0   | 960 | 56  |
    | master   | 12  | 68  | 240 | 520 |
    | rack     | 264 | 68  | 684 | 520 |
    | footer   | 0   | 600 | 960 | 26  |

    The body between header and footer is 544 high: 12 padding, 520 of master and rack, 12 padding. Kept
    apart from the editor because the arithmetic is the part that can be wrong, and a rectangle is testable
    where a painted window is not. */
struct Layout
{
    juce::Rectangle<int> header, master, rack, footer;

    static constexpr int headerHeight = 56;
    static constexpr int footerHeight = 26;
    static constexpr int padding = 12;
    static constexpr int masterWidth = 240;

    static Layout forWindow (juce::Rectangle<int> window) noexcept
    {
        Layout layout;
        auto area = window;

        layout.header = area.removeFromTop (headerHeight);
        layout.footer = area.removeFromBottom (footerHeight);

        area.reduce (padding, padding);
        layout.master = area.removeFromLeft (masterWidth);
        area.removeFromLeft (padding);
        layout.rack = area;

        return layout;
    }
};

} // namespace shufflefx::gui
