#include "gui/ModuleModel.h"
#include "i18n/PbI18n.h"

#include "core/OverrideRules.h"
#include "core/SeedDelta.h"
#include "dsp/RecipeApplier.h"
#include "gui/Theme.h"

namespace shufflefx::gui::model
{

namespace
{

/** A length in units of a 1/48 note as a note name. 12 units are a quarter. */
juce::String noteName (std::uint32_t units)
{
    switch (units)
    {
        case 3:  return "1/16";
        case 6:  return "1/8";
        case 9:  return "1/8D";
        case 12: return "1/4";
        case 18: return "1/4D";
        case 24: return "1/2";
        case 48: return "1/1";
        default: return juce::String (units) + "/48";
    }
}

juce::String choiceLabel (const Recipe& recipe, ModuleId module, int index, const char* const* labels, int count)
{
    const auto value = juce::jlimit (0, count - 1, static_cast<int> (recipe.param (module, index)));
    return labels[value];
}

/** Where a value sits inside a range, 0 to 1, on the axis the field is drawn on. */
double positionOf (Range range, double value, bool logarithmic) noexcept
{
    if (logarithmic && range.minimum > 0.0 && value > 0.0)
        return juce::jlimit (0.0, 1.0, std::log (value / range.minimum) / std::log (range.maximum / range.minimum));

    if (range.maximum <= range.minimum)
        return 0.0;

    return juce::jlimit (0.0, 1.0, (value - range.minimum) / (range.maximum - range.minimum));
}

const ModuleOverride* overrideFor (const Overrides* stored, ModuleId module) noexcept
{
    if (stored == nullptr)
        return nullptr;

    const auto found = stored->modules.find (juce::String (info (module).id));
    return found == stored->modules.end() ? nullptr : &found->second;
}

void addParamFields (std::vector<Field>& fields, const Recipe& recipe, const Recipe& seedRecipe, ModuleId module,
                     const ModuleOverride* stored, double amount)
{
    const auto table = paramTable (module);

    // What Amount leaves of each value, from the class the chain uses (DESIGN.md 9.1, 9.2).
    const auto resolved = RecipeApplier::apply (recipe, module, amount);

    for (int i = 0; i < table.count; ++i)
    {
        const auto& spec = table.specs[i];

        Field field;
        field.key = spec.name;
        field.label = juce::String (spec.name).toUpperCase();

        // A colour module's three macros mean what its effect makes of them: Freeze, Drift and Length for
        // Freeze, Rate, Bits and Tone for Crush (D-142). The key stays "A", which is what an override stores.
        if (isColourModule (module) && i >= colourParam::a && i <= colourParam::c)
        {
            const auto typeValue = [&]
            {
                if (stored != nullptr)
                    if (const auto found = stored->params.find ("Type"); found != stored->params.end())
                        return juce::roundToInt (found->second);

                return static_cast<int> (recipe.param (module, colourParam::type));
            }();

            field.label = juce::String (colour::macroName (colourFxFor (module, typeValue), i - colourParam::a)).toUpperCase();
        }
        field.range = editRange (recipe, module, i);
        field.logarithmic = spec.mapping == Mapping::logarithmic && spec.kind == ParamKind::ranged;
        field.steps = spec.kind == ParamKind::choice ? spec.steps : 0;

        const auto drawn = spec.kind == ParamKind::ranged ? paramRange (recipe, module, i) : field.range;

        field.bandFrom = positionOf (field.range, drawn.minimum, field.logarithmic);
        field.bandTo = positionOf (field.range, drawn.maximum, field.logarithmic);

        // A bipolar range starts its arc at zero (handoff 4: "bei bipolaren Parametern die Mitte").
        if (! field.logarithmic && field.steps == 0 && field.range.minimum < 0.0 && field.range.maximum > 0.0)
            field.origin = positionOf (field.range, 0.0, false);

        // What the user set, if anything, otherwise what the recipe holds. Not simply the playing recipe:
        // a module out of the chain still carries its overrides and `applyTo` skips it.
        const double* set = nullptr;

        if (stored != nullptr)
        {
            const auto found = stored->params.find (field.key);

            if (found != stored->params.end())
                set = &found->second;
        }

        const auto value = set != nullptr ? *set
                                          : (spec.kind == ParamKind::choice ? static_cast<double> (recipe.param (module, i))
                                                                            : paramValue (recipe, module, i));

        // A choice the core names in English ("off", "2 bars") is shown in the language of the panel.
        field.reading = spec.kind == ParamKind::choice ? pb::tr (paramText (module, i, value)) : paramText (module, i, value);
        field.position = positionOf (field.range, value, field.logarithmic);

        const auto reachedAudio = spec.kind == ParamKind::choice ? value : resolved.value (i);
        field.effective = positionOf (field.range, reachedAudio, field.logarithmic);

        // A stored value is only an *edit* when it differs from what the seed rolled: a lock stores the
        // rolled values themselves.
        const auto seedValue = spec.kind == ParamKind::choice ? static_cast<double> (seedRecipe.param (module, i))
                                                              : paramValue (seedRecipe, module, i);

        field.edited = set != nullptr && ! juce::exactlyEqual (*set, seedValue);

        fields.push_back (field);
    }
}

void addSlotFields (std::vector<Field>& fields, const Recipe& recipe, const ModuleOverride* stored)
{
    // Time has slots instead of a parameter table (DESIGN.md 12.4, D-15).
    for (int slot = 0; slot < recipe.slotCount; ++slot)
    {
        const auto& source = recipe.slots[slot];
        const auto mode = static_cast<TimeMode> (juce::jlimit (0, numTimeModes - 1, static_cast<int> (source.mode)));
        const auto prefix = recipe.slotCount > 1 ? "S" + juce::String (slot + 1) + " " : juce::String();

        const auto add = [&fields, stored, slot, &prefix] (const char* name, const juce::String& label,
                                                           const juce::String& reading, double value, int steps,
                                                           Range range)
        {
            Field field;
            field.key = "slot" + juce::String (slot) + "." + name;
            field.label = prefix + label;
            field.reading = reading;
            field.range = range;
            field.steps = steps;
            field.position = positionOf (range, value, false);
            field.effective = field.position;   // nothing in a slot is scaled by Amount (DESIGN.md 9.1)
            field.bandFrom = 0.0;
            field.bandTo = 1.0;

            if (stored != nullptr)
                field.edited = stored->params.count (field.key) > 0;

            fields.push_back (field);
        };

        const auto lengthCount = timeLengthCount (mode);
        const auto lengthIndex = juce::jlimit (0, lengthCount - 1, static_cast<int> (source.length));
        const auto everyIndex = juce::jlimit (0, 2, static_cast<int> (source.every));
        const auto positionIndex = juce::jlimit (0, numTimePositions - 1, static_cast<int> (source.position));

        add ("mode", pb::tr ("rack.mode"), juce::String (timeModeLabels[static_cast<int> (mode)]).toUpperCase(),
             static_cast<double> (mode), numTimeModes, { 0.0, numTimeModes - 1.0 });

        add ("position", "POSITION",
             "BEAT " + juce::String (timePositions[positionIndex], 2).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."),
             positionIndex, numTimePositions, { 0.0, numTimePositions - 1.0 });

        add ("length", pb::tr ("rack.length"), noteName (timeLength48 (mode, lengthIndex)),
             lengthIndex, lengthCount, { 0.0, juce::jmax (1, lengthCount - 1) - 0.0 });

        add ("every", "EVERY", theme::upper (pb::tr (everyLabels[everyIndex])), everyIndex, 3, { 0.0, 2.0 });

        // Speed only where it does something, labelled by what it is there (DESIGN.md 12.4).
        if (mode == TimeMode::stutter || mode == TimeMode::tapeStop)
        {
            const auto normalised = static_cast<double> (source.speed) / (rangedSteps - 1);

            add ("speed", mode == TimeMode::stutter ? "ACCEL" : "BRAKE",
                 mode == TimeMode::stutter ? juce::String (1.0 + 1.5 * normalised, 2) + "x"
                                           : juce::String (juce::roundToInt ((0.25 + 0.75 * normalised) * 100.0)) + " %",
                 source.speed, 0, { 0.0, rangedSteps - 1.0 });
        }

        add ("smooth", "SMOOTH",
             juce::String (2.0 + 13.0 * static_cast<double> (source.smooth) / (rangedSteps - 1), 1) + " ms",
             source.smooth, 0, { 0.0, rangedSteps - 1.0 });

        // The next slot starts on its own row of the three-column grid.
        while (fields.size() % 3 != 0)
        {
            Field spacer;
            spacer.blank = true;
            fields.push_back (spacer);
        }
    }
}

} // namespace

std::vector<Field> buildFields (const Recipe& playing, const Recipe& rolled, ModuleId module, const Overrides* stored,
                                double amount)
{
    std::vector<Field> fields;
    const auto* entry = overrideFor (stored, module);

    if (module == ModuleId::time)
        addSlotFields (fields, playing, entry);
    else
        addParamFields (fields, playing, rolled, module, entry, juce::jlimit (0.0, 1.0, amount));

    return fields;
}

std::vector<int> faceFields (const std::vector<Field>& fields, ModuleId module)
{
    std::vector<int> face;

    if (module == ModuleId::time)
    {
        for (int i = 0; i < static_cast<int> (fields.size()); ++i)
            if (fields[static_cast<size_t> (i)].key == slotKey (0, "length") || fields[static_cast<size_t> (i)].key == slotKey (0, "every"))
                face.push_back (i);

        return face;
    }

    for (int i = 0; i < static_cast<int> (fields.size()) && face.size() < 4; ++i)
    {
        const auto& field = fields[static_cast<size_t> (i)];

        if (! field.blank && field.key != "Shape")
            face.push_back (i);
    }

    return face;
}

double valueAt (const Field& field, double position) noexcept
{
    position = juce::jlimit (0.0, 1.0, position);

    // A stepped field snaps to an option; there is nothing between "1/8" and "1/4".
    if (field.steps > 0)
        return std::round (position * (field.steps - 1));

    if (field.logarithmic && field.range.minimum > 0.0)
        return field.range.minimum * std::pow (field.range.maximum / field.range.minimum, position);

    return field.range.minimum + position * (field.range.maximum - field.range.minimum);
}

Range editRange (const Recipe& recipe, ModuleId module, int index) noexcept
{
    return delta::editRange (recipe, module, index);
}

int indexOfParam (ModuleId module, const char* name) noexcept
{
    const auto table = paramTable (module);

    for (int i = 0; i < table.count; ++i)
        if (juce::String (table.specs[i].name) == name)
            return i;

    return -1;
}

juce::String variantText (const Recipe& recipe, ModuleId module)
{
    switch (module)
    {
        case ModuleId::time:
        {
            if (recipe.slotCount == 0)
                return "-";

            const auto mode = static_cast<TimeMode> (juce::jlimit (0, numTimeModes - 1, static_cast<int> (recipe.slots[0].mode)));
            const auto lengths = timeLengthCount (mode);
            const auto index = juce::jlimit (0, juce::jmax (0, lengths - 1), static_cast<int> (recipe.slots[0].length));

            return juce::String (timeModeLabels[static_cast<int> (mode)]) + " " + noteName (timeLength48 (mode, index));
        }

        case ModuleId::gate:
            return choiceLabel (recipe, module, 0, shapeLabels, numShapes) + " " + choiceLabel (recipe, module, 1, rateLabels, numRates);

        case ModuleId::filter:
            return choiceLabel (recipe, module, 0, filterTypeLabels, numFilterTypes) + " " + choiceLabel (recipe, module, 5, rateLabels, numRates);

        case ModuleId::space:
            return choiceLabel (recipe, module, 0, shapeLabels, numShapes) + " " + choiceLabel (recipe, module, 1, rateLabels, numRates);

        case ModuleId::character:  return choiceLabel (recipe, module, 0, characterTypeLabels, 4);
        case ModuleId::distortion: return choiceLabel (recipe, module, 0, distortionTypeLabels, 5);
        case ModuleId::noise:      return choiceLabel (recipe, module, 0, noiseTypeLabels, 5);
        case ModuleId::modulation: return choiceLabel (recipe, module, 0, modulationTypeLabels, 3);
        case ModuleId::delay:      return choiceLabel (recipe, module, 0, delayTimeLabels, numDelayTimes);
        case ModuleId::reverb:     return choiceLabel (recipe, module, 0, reverbTypeLabels, 3);

        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
        {
            const auto fx = colourFxFor (module, static_cast<int> (recipe.param (module, colourParam::type)));

            juce::String text = info (fx).name;

            // The tonal effects say which key they are in; everything else has no key to show.
            if (fx == ColourFx::vocoder || fx == ColourFx::resonator || fx == ColourFx::ring)
                text << " " << keyLabels[juce::jlimit (0, 11, static_cast<int> (recipe.param (module, colourParam::key)))]
                     << (recipe.param (module, colourParam::scale) == 1 ? "m" : "");

            return text;
        }

        case ModuleId::pitch:
        {
            const auto option = juce::jlimit (0, numSemitones - 1, static_cast<int> (recipe.param (module, 0)));
            const auto cents = juce::roundToInt (paramValue (recipe, module, 1));

            return juce::String (semitoneLabels[option]) + " st " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
        }

        case ModuleId::glue: return pb::tr ("module.alwaysOn");
    }

    return {};
}

std::vector<Unit> buildUnits (const Recipe& recipe, const Recipe& playing, const Overrides* stored)
{
    std::vector<Unit> units;
    std::array<bool, numModules> placed {};

    const auto add = [&] (ModuleId module)
    {
        if (module == ModuleId::glue || placed[static_cast<size_t> (module)])
            return;

        placed[static_cast<size_t> (module)] = true;

        Unit unit;
        unit.module = module;
        unit.active = recipe.isActive (module);
        // What plays, not what the seed rolled. A bypassed module is inactive in `playing` and still has its
        // values there, so `recipe` decides whether it is in and `playing` what it shows.
        unit.variant = unit.active ? variantText (playing, module) : pb::tr ("module.off");
        unit.wet = unit.active ? RecipeApplier::apply (playing, module, 1.0).mix : 0.0;

        if (const auto* entry = overrideFor (stored, module))
        {
            unit.locked = overrides::isLocked (*stored, module);
            unit.implicitLock = overrides::isImplicitLock (*stored, module);
            unit.removedByHand = entry->removed;
            unit.bypassed = entry->bypassed;
        }

        units.push_back (unit);
    };

    for (int i = 0; i < recipe.orderLength; ++i)
        add (static_cast<ModuleId> (juce::jlimit (0, numModules - 1, static_cast<int> (recipe.order[i]))));

    if (stored != nullptr)
        for (int i = 0; i < numModules; ++i)
            if (const auto* entry = overrideFor (stored, static_cast<ModuleId> (i)))
                if (entry->removed || entry->added)
                    add (static_cast<ModuleId> (i));

    Unit glue;
    glue.module = ModuleId::glue;
    glue.active = true;
    glue.variant = variantText (recipe, ModuleId::glue);
    glue.wet = 1.0;

    if (const auto* entry = overrideFor (stored, ModuleId::glue))
        glue.bypassed = entry->bypassed;

    units.push_back (glue);
    return units;
}

bool inRack (const std::vector<Unit>& units, ModuleId module) noexcept
{
    for (const auto& unit : units)
        if (unit.module == module)
            return true;

    return false;
}

int moduleUnitCount (const std::vector<Unit>& units) noexcept
{
    int count = 0;

    for (const auto& unit : units)
        if (unit.module != ModuleId::glue)
            ++count;

    return count;
}

Status statusOf (const Unit& unit) noexcept
{
    if (unit.removedByHand)
        return Status::none;

    if (unit.bypassed)
        return Status::muted;

    if (unit.locked && ! unit.implicitLock)
        return Status::locked;

    if (unit.implicitLock)
        return Status::autoLock;

    return Status::none;
}

std::array<bool, 16> timeSteps (const Recipe& recipe)
{
    std::array<bool, 16> steps {};

    for (int slot = 0; slot < recipe.slotCount; ++slot)
    {
        const auto& source = recipe.slots[slot];
        const auto mode = static_cast<TimeMode> (juce::jlimit (0, numTimeModes - 1, static_cast<int> (source.mode)));
        const auto position = timePositions[juce::jlimit (0, numTimePositions - 1, static_cast<int> (source.position))];
        const auto length = timeLength48 (mode, juce::jlimit (0, timeLengthCount (mode) - 1, static_cast<int> (source.length)));

        // Beats are counted from one; a sixteenth is three units of 1/48.
        const auto first = juce::roundToInt ((position - 1.0) * 4.0);
        const auto count = juce::jmax (1, static_cast<int> (length / 3));

        for (int k = first; k < first + count && k < 16; ++k)
            if (k >= 0)
                steps[static_cast<size_t> (k)] = true;
    }

    return steps;
}

int positionForStep (int step) noexcept
{
    for (int i = 0; i < numTimePositions; ++i)
        if (juce::roundToInt ((timePositions[i] - 1.0) * 4.0) == step)
            return i;

    return -1;
}

juce::String shapeName (int shape)
{
    static const char* const names[] = { "shape.rampDown", "shape.rampUp", "shape.pulse", "shape.sine", "shape.stairs", "shape.double", "OFFBEAT", "SWING" };
    return pb::tr (names[juce::jlimit (0, 7, shape)]);
}

juce::String modeLabel (Mode mode)
{
    switch (mode)
    {
        case Mode::subtle:   return "SUBTLE";
        case Mode::rhythmic: return "RHYTHMIC";
        case Mode::dirty:    return "DIRTY";
        case Mode::chaos:    return "CHAOS";
    }

    return {};
}

juce::String moduleDescription (ModuleId module)
{
    switch (module)
    {
        case ModuleId::time:       return "Repeat, Stutter, Reverse, Tape Stop";
        case ModuleId::gate:       return pb::tr ("desc.gate");
        case ModuleId::filter:     return pb::tr ("desc.filter");
        case ModuleId::character:  return pb::tr ("desc.character");
        case ModuleId::distortion: return "Clip, Fold, Bitcrush";
        case ModuleId::noise:      return pb::tr ("desc.noise");
        case ModuleId::space:      return pb::tr ("desc.space");
        case ModuleId::modulation: return "Chorus, Phaser, Flanger";
        case ModuleId::delay:      return pb::tr ("desc.delay");
        case ModuleId::reverb:     return pb::tr ("desc.reverb");
        case ModuleId::pitch:      return pb::tr ("desc.pitch");
        case ModuleId::grain:      return "Freeze, Smear, Scatter, Cloud, Chop";
        case ModuleId::tone:       return "Vowel, Vocoder, Resonator, Ring, Shift, Sub";
        case ModuleId::lofi:       return "Crush, Radio, Phone, Warble, Fold";
        case ModuleId::motion:     return "Ensemble, Jet, Shimmer, Gated, Pump";
        case ModuleId::glue:       return {};
    }

    return {};
}

} // namespace shufflefx::gui::model
