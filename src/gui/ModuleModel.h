#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

/** What the rack shows about the chain, read from the recipe and the overrides (DESIGN.md 12.3, 12.4).

    Kept apart from the components because this is the part with answers a test can check: which units the
    rack holds, which state each one is in, what a slider reaches and what a click on it sets. The rack
    draws these, it does not decide them. Most of it moved here unchanged from the former chain bar and
    module panel (D-114, D-124, D-125), because the redesign changes the picture and not the meaning. */
namespace shufflefx::gui::model
{

/** One editable thing of a module: one row of its parameter table, or one setting of one Time slot. */
struct Field
{
    juce::String key;       ///< how the override names it: a parameter name, or "slot0.mode"
    juce::String label;     ///< what the rack writes above the knob or the slider
    juce::String reading;   ///< the value as text, in its own units

    double position = 0.0;              ///< where the value sits on the control, 0 to 1
    double effective = 0.0;             ///< where Amount actually leaves it, 0 to 1 (DESIGN.md 9.2)
    double origin = 0.0;                ///< where the value arc starts: 0, or the zero of a bipolar range
    double bandFrom = 0.0, bandTo = 1.0;///< the range the generator draws from, 0 to 1
    Range range { 0.0, 1.0 };           ///< what the control spans, in the field's own units
    bool logarithmic = false;
    int steps = 0;                      ///< 0 = continuous, otherwise the number of options
    bool edited = false;                ///< the user's value, not the seed's: the cyan dot
    bool blank = false;                 ///< a spacer, so a Time slot starts on its own row
};

/** The fields of one module. `playing` is what the engine has, `rolled` what the seed alone says - the
    second is what tells an edit from a lock, because a lock stores the rolled values too. */
std::vector<Field> buildFields (const Recipe& playing, const Recipe& rolled, ModuleId module,
                                const Overrides* stored, double amount);

/** Up to four fields for the front plate: the first parameters of the module, without the shape choice
    (the shape has its own keys in the open module). Time shows Length and Every of its first slot. */
std::vector<int> faceFields (const std::vector<Field>& fields, ModuleId module);

/** The value a control at `position` (0 to 1) sets, in the field's own units. Stepped fields snap. */
double valueAt (const Field& field, double position) noexcept;

/** How far a control reaches (D-114). Forwards to `delta::editRange`, which the seed format quantises over. */
Range editRange (const Recipe& recipe, ModuleId module, int index) noexcept;

/** The index of the parameter called `name` in the module's table, or -1. */
int indexOfParam (ModuleId module, const char* name) noexcept;

/** The variant line: "REPEAT 1/8" for Time, "LP 1/8" for a filter. */
juce::String variantText (const Recipe& recipe, ModuleId module);

/** One rack unit. */
struct Unit
{
    ModuleId module = ModuleId::glue;
    bool active = false;          ///< in the seed's chain (a bypassed module still is)
    bool removedByHand = false;   ///< drawn as a vent panel with a restore key
    bool locked = false;          ///< any lock
    bool implicitLock = false;    ///< added by hand: AUTO-LOCK, dashed
    bool bypassed = false;        ///< STUMM
    double wet = 0.0;             ///< 0 to 1, what the wet segments show
    juce::String variant;
};

/** The units in rack order: the chain as the seed's recipe orders it (Glue last), then the modules the user
    took out by hand, which keep a unit because they carry a decision (DESIGN.md 12.3, D-124). Glue is
    always the last entry. */
/** `rolled` says which modules are in the rack and in which order; `playing` says what they are set to.
    The variant line and the wet meter read `playing`: under a lock or after an edit the seed has rolled
    something else, and showing that made a locked reverb look as if it had changed its type (D-137). */
std::vector<Unit> buildUnits (const Recipe& rolled, const Recipe& playing, const Overrides* stored);

/** The modules the add menu offers: everything but Glue. Whether one is already in the rack is
    `inRack`. */
bool inRack (const std::vector<Unit>& units, ModuleId module) noexcept;

/** How many units are modules (not Glue), active or removed. The rack holds five. */
int moduleUnitCount (const std::vector<Unit>& units) noexcept;

inline constexpr int maxRackModules = 5;

/** The status tag of a unit, by the handoff's priority: STUMM before GESPERRT before AUTO-LOCK. */
enum class Status { none, muted, locked, autoLock };
Status statusOf (const Unit& unit) noexcept;

/** The sixteen sixteenth-notes of one bar, lit where a Time slot plays (from its position and length). */
std::array<bool, 16> timeSteps (const Recipe& recipe);

/** The slot position a click on a sixteenth selects, or -1 when no slot may start there. */
int positionForStep (int step) noexcept;

/** The German name of a shape for its key. */
juce::String shapeName (int shape);

/** The mode as the style switch writes it. */
juce::String modeLabel (Mode mode);

/** The short description of a module in the add menu. */
juce::String moduleDescription (ModuleId module);

} // namespace shufflefx::gui::model
