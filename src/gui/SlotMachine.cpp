#include "gui/SlotMachine.h"

#include "core/OverrideRules.h"
#include "i18n/PbI18n.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace shufflefx::gui
{

namespace col = theme::colour;
namespace size = theme::size;

namespace
{

// The drum: ten flat faces around a radius of 205, seen from 1500 away (the draft's CSS perspective).
constexpr double faceAngle = 0.62831853071795865;      // 36 degrees
constexpr double drumRadius = 205.0;
constexpr double viewDistance = 1500.0;
constexpr int facesAround = 10;

constexpr float windowTop = 141.0f, windowHeight = 280.0f;
constexpr float stripTop = 449.0f;
constexpr float glueWidth = 107.0f;
constexpr float faceTop = 72.0f;                       // of the standing face, inside the window

constexpr double bulbMs = 550.0, bulbSpinMs = 110.0;
constexpr double leverDownMs = 34.0;
constexpr int leverBottom = MachineArt::numLeverFrames - 1;
constexpr double blindSpeed = 0.062;                   // faces per ms: about what a planned spin begins with
constexpr double leverClickMs = 300.0;                 // let go sooner, a pull is a click however far it went
constexpr float leverTravel = 26.0f;                   // units of hand movement per lever frame

const juce::Rectangle<float> leverArea { 1298.0f, 100.0f, 116.0f, 560.0f };
const juce::Rectangle<float> scopeArea { 32.0f, 681.0f, 276.0f, 80.0f };
const juce::Rectangle<float> meterArea { 28.0f, 772.0f, 290.0f, 28.0f };
constexpr int meterSegments = 22, meterClip = 19, wetSegments = 12;

/** The bulbs of the sign, already where they shine rather than where they are screwed in. */
const std::vector<juce::Point<float>>& bulbs()
{
    static const std::vector<juce::Point<float>> places = []
    {
        std::vector<juce::Point<float>> list
        {
            { 905.0f, 117.0f }, { 905.0f, 95.8f }, { 905.0f, 74.6f }, { 905.0f, 53.4f }, { 895.4f, 40.2f }, { 874.5f, 36.4f },
            { 853.6f, 33.0f }, { 832.6f, 29.9f }, { 811.6f, 27.2f }, { 790.5f, 24.8f }, { 769.4f, 22.7f }, { 748.3f, 21.0f },
            { 727.2f, 19.6f }, { 706.0f, 18.6f }, { 684.8f, 17.9f }, { 663.6f, 17.5f }, { 642.4f, 17.5f }, { 621.2f, 17.9f },
            { 600.0f, 18.6f }, { 578.8f, 19.6f }, { 557.7f, 21.0f }, { 536.6f, 22.7f }, { 515.5f, 24.8f }, { 494.4f, 27.2f },
            { 473.4f, 29.9f }, { 452.4f, 33.0f }, { 431.5f, 36.4f }, { 410.6f, 40.2f }, { 401.0f, 53.4f }, { 401.0f, 74.6f },
            { 401.0f, 95.8f }, { 401.0f, 117.0f }, { 421.2f, 117.0f }, { 441.3f, 117.0f }, { 461.5f, 117.0f }, { 481.6f, 117.0f },
            { 501.8f, 117.0f }, { 522.0f, 117.0f }, { 542.1f, 117.0f }, { 562.3f, 117.0f }, { 582.4f, 117.0f }, { 602.6f, 117.0f },
            { 622.8f, 117.0f }, { 642.9f, 117.0f }, { 663.1f, 117.0f }, { 683.2f, 117.0f }, { 703.4f, 117.0f }, { 723.6f, 117.0f },
            { 743.7f, 117.0f }, { 763.9f, 117.0f }, { 784.0f, 117.0f }, { 804.2f, 117.0f }, { 824.4f, 117.0f }, { 844.5f, 117.0f },
            { 864.7f, 117.0f }, { 884.8f, 117.0f }
        };

        for (auto& p : list)
            p = { 707.0f + (p.x - 707.0f) * 1.027f, 410.0f + (p.y - 410.0f) * 1.027f };

        return list;
    }();

    return places;
}

struct MasterPlace { float x, y, box; };

/** Label, knob and value stand under each other from `y` on. */
MasterPlace masterPlace (int control) noexcept
{
    switch (static_cast<SlotMachine::Control> (control))
    {
        case SlotMachine::Control::globalMix: return { 532.0f, 675.0f, 108.0f };
        case SlotMachine::Control::amount:    return { 380.0f, 690.0f, 60.0f };
        case SlotMachine::Control::width:     return { 456.0f, 690.0f, 60.0f };
        case SlotMachine::Control::inGain:    return { 661.0f, 690.0f, 60.0f };
        case SlotMachine::Control::outGain:   return { 737.0f, 690.0f, 60.0f };
    }

    return {};
}

const char* masterName (int control) noexcept
{
    static const char* const names[] = { "GLOBAL MIX", "AMOUNT", "WIDTH", "IN GAIN", "OUT GAIN" };
    return names[juce::jlimit (0, SlotMachine::numControls - 1, control)];
}

} // namespace

SlotMachine::SlotMachine (MachineArt& pictures) : art (pictures)
{
    setOpaque (true);
    setSize (size::windowWidth, size::windowHeight);
}

// --- the drum ------------------------------------------------------------------------------------------

ModuleId SlotMachine::Reel::faceAt (int index) const noexcept
{
    if (index == target && ! blind)
        return module;

    if (index == from)
        return fromModule;

    return static_cast<ModuleId> (fillerFace (salt, index, numEffectModules));
}

double SlotMachine::Reel::positionAt (double nowMs) const noexcept
{
    if (! turning)
        return target;

    if (blind)
        return startPosition + blindSpeed * (nowMs - startMs);

    return startPosition + (target - startPosition) * reelEase ((nowMs - startMs) / juce::jmax (1.0, stopMs - startMs), slow);
}

/** A drum that still turns goes on from where it is. Of its two named faces only the nearer one can be in the
    window, so that is the one it takes along. */
double SlotMachine::carryOn (Reel& reel, ModuleId before)
{
    const auto position = reel.positionAt (now);

    if (! reel.blind && std::abs (position - reel.target) <= std::abs (position - reel.from))
    {
        reel.from = reel.target;
        reel.fromModule = before;
    }

    reel.startPosition = reel.lastPosition = position;
    reel.startMs = now;
    reel.popping = false;
    return position;
}

void SlotMachine::turn (Reel& reel, const ReelStop& stop, ModuleId before)
{
    const auto position = carryOn (reel, before);
    reel.target = static_cast<int> (std::floor (position)) + stop.faces;
    reel.stopMs = now + stop.milliseconds;
    reel.glowMs = stop.slow ? now + stop.glowFrom : 0.0;
    reel.slow = stop.slow;
    reel.turning = stop.milliseconds > 0.0;
    reel.blind = false;
}

void SlotMachine::renderDrum (Reel& reel, float width)
{
    const auto scale = art.getScale();
    const auto columns = juce::jmax (1, juce::roundToInt (width * scale));
    const auto rows = juce::jmax (1, juce::roundToInt (windowHeight * scale));

    if (! reel.picture.isValid() || reel.picture.getWidth() != columns || reel.picture.getHeight() != rows)
        reel.picture = juce::Image (juce::Image::ARGB, columns, rows, true, juce::SoftwareImageType());

    const auto position = reel.positionAt (now);

    // A reel that covers a good part of a face between two frames is drawn as the average of the places in
    // between. Without that the eye sees single faces jump instead of a drum turning.
    const auto way = juce::jmin (1.0, std::abs (position - reel.lastPosition));
    const auto samples = reel.turning ? juce::jlimit (1, 5, static_cast<int> (std::ceil (way * 12.0))) : 1;

    juce::Image::BitmapData out (reel.picture, juce::Image::BitmapData::writeOnly);
    const auto bytes = static_cast<size_t> (columns * 4);
    std::vector<std::uint32_t> line (bytes);

    for (int row = 0; row < rows; ++row)
    {
        std::fill (line.begin(), line.end(), 0u);
        const auto y = (row + 0.5) / scale - windowHeight * 0.5;

        for (int sample = 0; sample < samples; ++sample)
        {
            const auto at = position - way * sample / samples * (position >= reel.lastPosition ? 1.0 : -1.0);
            const auto first = static_cast<int> (std::floor (at - 2.4));

            for (int index = first; index <= first + facesAround / 2 + 1; ++index)
            {
                // Popping, the standing face is drawn on top at its own size.
                if (reel.popping && index == reel.target)
                    continue;

                const auto angle = (index - at) * faceAngle;
                const auto cosine = std::cos (angle), sine = std::sin (angle);

                if (cosine < 0.05)
                    continue;

                // Where the line of sight through this row meets the plane of the face.
                const auto v = (y * (viewDistance + drumRadius - drumRadius * cosine) + viewDistance * drumRadius * sine)
                             / (viewDistance * cosine + y * sine);
                const auto source = (v + MachineArt::faceHeight * 0.5) * scale - 0.5;

                if (v <= -MachineArt::faceHeight * 0.5 || v >= MachineArt::faceHeight * 0.5)
                    continue;

                const auto& face = art.face (reel.faceAt (index), width);
                const auto top = juce::jlimit (0, face.getHeight() - 1, static_cast<int> (std::floor (source)));
                const auto below = juce::jmin (top + 1, face.getHeight() - 1);
                const auto part = static_cast<std::uint32_t> (juce::jlimit (0.0, 1.0, source - top) * 256.0);

                const juce::Image::BitmapData in (face, juce::Image::BitmapData::readOnly);
                const auto* a = in.getLinePointer (top);
                const auto* b = in.getLinePointer (below);
                const auto count = juce::jmin (bytes, static_cast<size_t> (face.getWidth() * 4));

                for (size_t i = 0; i < count; ++i)
                    line[i] += a[i] * (256u - part) + b[i] * part;

                break;
            }
        }

        auto* p = out.getLinePointer (row);
        const auto divisor = static_cast<std::uint32_t> (samples) * 256u;

        for (size_t i = 0; i < bytes; ++i)
            p[i] = static_cast<juce::uint8> (line[i] / divisor);
    }

    reel.lastPosition = position;
}

// --- state ---------------------------------------------------------------------------------------------

void SlotMachine::setChain (const Recipe& playing, const Recipe& rolled, const Overrides* stored, double amount,
                            Motion motion, ModuleId moved)
{
    const auto before = getReelCount();
    units = model::buildUnits (rolled, playing, stored);

    // What was taken out, in the order it happened: RESTORE brings the last one back first.
    const auto isOut = [&] (ModuleId module)
    {
        for (const auto& unit : units)
            if (unit.module == module)
                return unit.removedByHand;

        return false;
    };

    takenOut.erase (std::remove_if (takenOut.begin(), takenOut.end(), [&] (ModuleId m) { return ! isOut (m); }), takenOut.end());

    for (const auto& unit : units)
        if (unit.removedByHand && std::find (takenOut.begin(), takenOut.end(), unit.module) == takenOut.end())
            takenOut.push_back (unit.module);

    auto old = std::move (reels);
    reels.clear();

    const auto isSpin = motion == Motion::instant || motion == Motion::lever;
    std::vector<ModuleId> stood;                 // what each reel showed, or was going to

    for (const auto& unit : units)
    {
        if (unit.module == ModuleId::glue)
        {
            glueBypassed = unit.bypassed;
            continue;
        }

        if (unit.removedByHand)
            continue;

        Reel reel;
        auto known = false;
        const auto place = reels.size();

        // A spin turns the drums where they stand. Everything else moves drums about, each with its module.
        if (isSpin)
        {
            if (place < old.size())
            {
                reel = std::move (old[place]);
                known = true;
            }
        }
        else
        {
            for (auto& candidate : old)
                if (candidate.module == unit.module && candidate.salt != 0)
                {
                    reel = std::move (candidate);
                    candidate.salt = 0;
                    known = true;
                    break;
                }
        }

        if (! known)
        {
            reel = {};
            reel.salt = nextSalt++;
            reel.module = static_cast<ModuleId> (fillerFace (reel.salt, 0, numEffectModules));
        }

        const auto was = reel.module;
        reel.module = unit.module;
        reel.unit = unit;
        reel.fields = model::buildFields (playing, rolled, unit.module, stored, amount);
        reel.face = model::faceFields (reel.fields, unit.module);

        if (! isSpin && motion == Motion::single && unit.module == moved)
            turn (reel, planSpin (Motion::single, 1).front(), was);

        reels.push_back (std::move (reel));
        stood.push_back (was);
    }

    if (isSpin)
    {
        std::vector<size_t> free;

        for (size_t i = 0; i < reels.size(); ++i)
            if (! reels[i].unit.locked)
                free.push_back (i);

        const auto stops = planSpin (motion, static_cast<int> (free.size()));

        for (size_t i = 0; i < free.size(); ++i)
            turn (reels[free[i]], stops[i], stood[free[i]]);
    }

    // The drums are as wide as their number allows; the pictures of another width are of no use.
    if (before != getReelCount())
    {
        hover = {};
        pressed = {};
    }

    repaint();
}

ModuleId SlotMachine::getModule (int reel) const noexcept
{
    return juce::isPositiveAndBelow (reel, getReelCount()) ? reels[static_cast<size_t> (reel)].module : ModuleId::glue;
}

ModuleId SlotMachine::getRestorable() const noexcept
{
    return takenOut.empty() || isFull() ? ModuleId::glue : takenOut.back();
}

void SlotMachine::spinBlind()
{
    for (auto& reel : reels)
        if (! reel.unit.locked && ! reel.blind)
        {
            carryOn (reel, reel.module);
            reel.target = reel.from;
            reel.turning = reel.blind = true;
            reel.slow = false;
            reel.glowMs = 0.0;
        }

    repaint();
}

bool SlotMachine::isBlind() const noexcept
{
    return std::any_of (reels.begin(), reels.end(), [] (const Reel& reel) { return reel.blind; });
}

void SlotMachine::standStill()
{
    for (auto& reel : reels)
        if (std::exchange (reel.blind, false))
            reel.turning = false;

    repaint();
}

bool SlotMachine::isSpinning() const noexcept
{
    for (const auto& reel : reels)
        if (reel.turning)
            return true;

    return false;
}

bool SlotMachine::isSpinning (int reel) const noexcept
{
    return juce::isPositiveAndBelow (reel, getReelCount()) && reels[static_cast<size_t> (reel)].turning;
}

void SlotMachine::setSeedText (const juce::String& text)    { seedText = text; repaint (0, 0, 300, 120); }
void SlotMachine::setEdited (bool isEdited)                 { edited = isEdited; repaint (0, 0, 300, 120); }

void SlotMachine::setMode (Mode newMode)
{
    mode = newMode;
    repaint (830, 670, 230, 130);
}

void SlotMachine::setInstant (bool on)
{
    if (std::exchange (instantOn, on) != on)
        repaintPart ({ Part::instant });
}

void SlotMachine::setUndoState (bool canUndo, bool canRedo)
{
    undoPossible = canUndo;
    redoPossible = canRedo;
    repaint (0, 0, 300, 120);
}

void SlotMachine::setHostInfo (double sampleRate, int latencySamples)
{
    const auto german = pb::i18n::current() == pb::Language::german;
    const auto number = [german] (double value, int decimals)
    {
        const auto text = juce::String (value, decimals);
        return german ? text.replaceCharacter ('.', ',') : text;
    };

    hostText = sampleRate > 0.0 ? number (sampleRate / 1000.0, 1) + " kHz" : pb::tr ("machine.notConnected");
    latencyText = sampleRate > 0.0 ? pb::tr ("machine.latency", number (1000.0 * latencySamples / sampleRate, 2)) : juce::String();
    repaint (1010, 60, 290, 60);
}

void SlotMachine::setControl (Control control, double position, double origin, const juce::String& reading)
{
    auto& state = controls[static_cast<size_t> (control)];

    if (juce::exactlyEqual (state.position, position) && state.reading == reading)
        return;

    state = { position, origin, reading };
    const auto place = masterPlace (static_cast<int> (control));
    repaint (juce::Rectangle<float> (place.x - 14.0f, place.y, place.box + 28.0f, place.box + 40.0f).getSmallestIntegerContainer());
}

void SlotMachine::setSignal (const std::vector<float>& in, const std::vector<float>& out)
{
    if (signalIn == in && signalOut == out)
        return;

    signalIn = in;
    signalOut = out;
    repaint (scopeArea.getSmallestIntegerContainer());
}

void SlotMachine::setLevels (float left, float right)
{
    const std::array<float, 2> next { left, right };

    if (next == levels)
        return;

    levels = next;
    repaint (meterArea.getSmallestIntegerContainer());
}

// --- time ----------------------------------------------------------------------------------------------

void SlotMachine::advance (double nowMs)
{
    now = nowMs;
    const auto spinning = isSpinning();

    if (now >= nextBulbMs)
    {
        bulbPhase = ! bulbPhase;
        nextBulbMs = now + (spinning ? bulbSpinMs : bulbMs);

        for (const auto& place : bulbs())
            repaint (juce::Rectangle<float> (24.0f, 24.0f).withCentre (place).getSmallestIntegerContainer());
    }

    if (leverStep != 0 && now >= nextLeverMs)
    {
        leverFrame += leverStep;
        nextLeverMs = now + leverDownMs;
        repaint (leverArea.toNearestInt());

        if (leverFrame >= leverBottom)
        {
            leverFrame = leverBottom;
            leverStep = -1;
        }
        else if (leverFrame <= 0)
        {
            leverFrame = 0;
            leverStep = 0;
        }
    }

    for (int i = 0; i < getReelCount(); ++i)
    {
        auto& reel = reels[static_cast<size_t> (i)];

        if (reel.turning)
        {
            if (! reel.blind && now >= reel.stopMs)
            {
                reel.turning = false;
                reel.popping = true;

                // Its keys and knobs come back, and the header counts it again.
                repaint();
            }

            repaint (windowBounds (i).getSmallestIntegerContainer());
        }
        else if (reel.popping)
        {
            reel.popping = now < reel.stopMs + popLength (reel.slow);
            repaint (windowBounds (i).getSmallestIntegerContainer());
        }
    }
}

// --- geometry ------------------------------------------------------------------------------------------

SlotMachine::ReelRow SlotMachine::rowFor (int reels) noexcept
{
    const auto n = static_cast<float> (juce::jlimit (1, model::maxRackModules, reels));
    const auto pitch = juce::jmin (190.0f, 1104.0f / n);
    const auto left = n >= 8.0f ? 46.0f : 46.0f + (1212.0f - n * pitch - 106.0f) * 0.5f;
    return { pitch, pitch - 7.0f, left, left + n * pitch };
}

juce::Rectangle<float> SlotMachine::windowBounds (int reel) const noexcept
{
    const auto row = rowFor (getReelCount());
    return { row.left - 0.5f + static_cast<float> (reel) * row.pitch, windowTop, row.width + 1.0f, windowHeight };
}

juce::Rectangle<float> SlotMachine::stripBounds (int reel) const noexcept
{
    const auto row = rowFor (getReelCount());
    return { row.left - 1.0f + static_cast<float> (reel) * row.pitch, stripTop, row.width + 3.0f, 200.0f };
}

juce::Rectangle<float> SlotMachine::glueBounds() const noexcept
{
    return { rowFor (getReelCount()).glue - 0.5f, windowTop, glueWidth, windowHeight };
}

juce::Rectangle<float> SlotMachine::boundsOf (Hit hit) const
{
    const auto key = [] (Sprite sprite, float x, float y) -> juce::Rectangle<float>
    {
        const auto s = MachineArt::sizeOf (sprite);
        return { x, y, s.x, s.y };
    };

    const auto onReel = juce::isPositiveAndBelow (hit.reel, getReelCount());
    const auto strip = onReel ? stripBounds (hit.reel) : juce::Rectangle<float>();
    const auto wide = getReelCount() < 7;
    const auto hold = MachineArt::sizeOf (wide ? Sprite::holdOff : Sprite::holdSmallOff).x;
    const auto keysLeft = strip.getCentreX() - (hold + 3.0f * 27.0f) * 0.5f;
    const auto glueMiddle = glueBounds().getCentreX();

    switch (hit.part)
    {
        case Part::none:       return {};
        case Part::seeds:      return key (Sprite::utility, 24.0f, 76.0f);
        case Part::undo:       return key (Sprite::square, 108.0f, 76.0f);
        case Part::redo:       return key (Sprite::square, 148.0f, 76.0f);
        case Part::releaseAll: return key (Sprite::wide, 1174.0f, 76.0f);

        case Part::reel:       return onReel ? windowBounds (hit.reel) : juce::Rectangle<float>();
        case Part::hold:       return onReel ? key (wide ? Sprite::holdOff : Sprite::holdSmallOff, keysLeft, stripTop) : juce::Rectangle<float>();
        case Part::bypass:     return onReel ? key (Sprite::small, keysLeft + hold + 1.0f, stripTop) : juce::Rectangle<float>();
        case Part::reroll:     return onReel ? key (Sprite::small, keysLeft + hold + 28.0f, stripTop) : juce::Rectangle<float>();
        case Part::remove:     return onReel ? key (Sprite::small, keysLeft + hold + 55.0f, stripTop) : juce::Rectangle<float>();

        case Part::knob:
        {
            if (! onReel || ! juce::isPositiveAndBelow (hit.index, 4))
                return {};

            // Name, knob and value; the whole cell takes the hand.
            const auto cell = strip.getWidth() * 0.5f;
            return { strip.getX() + static_cast<float> (hit.index % 2) * cell, stripTop + 55.0f + static_cast<float> (hit.index / 2) * 74.0f,
                     cell, 71.0f };
        }

        case Part::glueBypass: return key (Sprite::small, glueMiddle - 13.0f, stripTop);
        case Part::add:        return key (Sprite::plus, glueMiddle - 32.0f, stripTop + 35.0f);
        case Part::restore:    return getRestorable() == ModuleId::glue ? juce::Rectangle<float>()
                                                                        : key (Sprite::utility, glueMiddle - 39.0f, stripTop + 129.0f);

        case Part::master:
        {
            if (! juce::isPositiveAndBelow (hit.index, numControls))
                return {};

            const auto place = masterPlace (hit.index);
            return { place.x, place.y + 17.0f, place.box, place.box - (hit.index == 0 ? 10.0f : 0.0f) };
        }

        case Part::mode:
            return juce::isPositiveAndBelow (hit.index, 4)
                       ? key (Sprite::modeOff, 842.0f + static_cast<float> (hit.index % 2) * 106.0f, 682.0f + static_cast<float> (hit.index / 2) * 56.0f)
                       : juce::Rectangle<float>();

        case Part::instant:    return key (Sprite::shuffle, 1084.0f, 680.0f);
        case Part::lever:      return leverArea;
    }

    return {};
}

std::vector<SlotMachine::Hit> SlotMachine::getParts() const
{
    std::vector<Hit> parts { { Part::seeds }, { Part::undo }, { Part::redo }, { Part::releaseAll }, { Part::glueBypass },
                             { Part::add }, { Part::instant }, { Part::lever } };

    if (getRestorable() != ModuleId::glue)
        parts.push_back ({ Part::restore });

    for (int i = 0; i < numControls; ++i)
        parts.push_back ({ Part::master, -1, i });

    for (int i = 0; i < 4; ++i)
        parts.push_back ({ Part::mode, -1, i });

    for (int i = 0; i < getReelCount(); ++i)
    {
        const auto& reel = reels[static_cast<size_t> (i)];

        // Nobody knows yet what a turning reel is going to be, so there is nothing on it to press.
        if (reel.turning)
            continue;

        for (const auto part : { Part::reel, Part::hold, Part::bypass, Part::reroll, Part::remove })
            parts.push_back ({ part, i });

        for (int k = 0; k < static_cast<int> (reel.face.size()); ++k)
            parts.push_back ({ Part::knob, i, k });
    }

    return parts;
}

SlotMachine::Hit SlotMachine::hitAt (juce::Point<float> position) const
{
    for (const auto& part : getParts())
        if (boundsOf (part).contains (position))
            return part;

    return {};
}

bool SlotMachine::isEnabled (Hit hit) const
{
    switch (hit.part)
    {
        case Part::none:       return false;
        case Part::undo:       return undoPossible && ! isSpinning();
        case Part::redo:       return redoPossible && ! isSpinning();
        case Part::remove:     return getReelCount() > 1 && ! isSpinning();
        case Part::add:        return ! isFull() && ! isSpinning();
        case Part::restore:    return ! isSpinning();

        case Part::releaseAll:
            for (const auto& reel : reels)
                if (reel.unit.locked)
                    return true;

            return false;

        case Part::seeds: case Part::reel: case Part::hold: case Part::bypass: case Part::reroll: case Part::knob:
        case Part::glueBypass: case Part::master: case Part::mode: case Part::instant: case Part::lever:
            return true;
    }

    return false;
}

int SlotMachine::insertionAt (float x) const noexcept
{
    const auto row = rowFor (getReelCount());
    return juce::jlimit (0, getReelCount(), juce::roundToInt ((x - row.left) / row.pitch));
}

// --- painting ------------------------------------------------------------------------------------------

void SlotMachine::paint (juce::Graphics& g)
{
    art.setScale (g.getInternalContext().getPhysicalPixelScaleFactor());
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);

    g.setOpacity (1.0f);
    g.drawImage (art.cabinet (getReelCount()), getLocalBounds().toFloat());

    paintBulbs (g);
    paintHeader (g);

    const auto carried = dragged && pressed.part == Part::reel ? pressed.reel : -1;

    for (int i = 0; i < getReelCount(); ++i)
    {
        if (i != carried && g.clipRegionIntersects (windowBounds (i).getSmallestIntegerContainer()))
            paintReel (g, i, {});

        if (g.clipRegionIntersects (stripBounds (i).getSmallestIntegerContainer().expanded (6)))
            paintStrip (g, i);
    }

    paintGlue (g);
    paintConsole (g);

    if (g.clipRegionIntersects (leverArea.toNearestInt()))
        art.drawLever (g, leverFrame, leverArea);

    if (carried >= 0)
    {
        // Where it would go in: a bar of light between two windows.
        const auto row = rowFor (getReelCount());
        const auto x = row.left - 3.5f + static_cast<float> (insertionAt (windowBounds (carried).getCentreX() + carriedBy)) * row.pitch;
        g.setColour (col::glowRing.withAlpha (0.35f));
        g.fillRoundedRectangle (x - 7.0f, windowTop - 6.0f, 14.0f, windowHeight + 12.0f, 7.0f);
        g.setColour (col::glowRing);
        g.fillRoundedRectangle (x - 2.5f, windowTop - 6.0f, 5.0f, windowHeight + 12.0f, 2.5f);

        paintReel (g, carried, { carriedBy, 0.0f });
    }
}

void SlotMachine::paintKey (juce::Graphics& g, Hit hit, Sprite sprite, const juce::String& caption, float fontSize,
                            juce::Colour ink, theme::Weight weight, float tracking)
{
    const auto area = boundsOf (hit);

    if (area.isEmpty() || ! g.clipRegionIntersects (area.expanded (6.0f).getSmallestIntegerContainer()))
        return;

    const auto alpha = isEnabled (hit) ? 1.0f : 0.45f;
    art.draw (g, sprite, area.getPosition(), 1.0f, alpha);

    if (isEnabled (hit) && (hover == hit || pressed == hit))
    {
        g.setColour (juce::Colours::white.withAlpha (pressed == hit ? 0.20f : 0.08f));
        g.fillRoundedRectangle (area.reduced (3.0f), size::cornerKey - 2.0f);
    }

    paint::text (g, caption, area.reduced (5.0f, 0.0f), theme::condensedFont (fontSize, weight), ink.withMultipliedAlpha (alpha), tracking);
}

void SlotMachine::paintIconKey (juce::Graphics& g, Hit hit, Sprite sprite, paint::Icon symbol, float iconSize, juce::Colour ink, float stroke)
{
    paintKey (g, hit, sprite, {}, size::fontKey, ink);
    const auto area = boundsOf (hit);

    if (! area.isEmpty())
        paint::icon (g, symbol, area, iconSize, ink.withMultipliedAlpha (isEnabled (hit) ? 1.0f : 0.45f), stroke);
}

void SlotMachine::paintBulbs (juce::Graphics& g)
{
    const auto& places = bulbs();

    for (size_t i = 0; i < places.size(); ++i)
        if ((i % 2 == 0) == bulbPhase
            && g.clipRegionIntersects (juce::Rectangle<float> (24.0f, 24.0f).withCentre (places[i]).getSmallestIntegerContainer()))
            art.drawBulb (g, places[i]);
}

void SlotMachine::paintHeader (juce::Graphics& g)
{
    if (! g.clipRegionIntersects ({ 0, 0, size::windowWidth, 125 }))
        return;

    const auto caption = theme::condensedFont (size::fontLabel);
    const auto digits = theme::digitFont (size::fontMode);

    paint::glowText (g, seedText, { 30.0f, 31.0f, 246.0f, 32.0f }, theme::monoFont (size::fontSeed, true), 3.0f, juce::Justification::centred);

    paintKey (g, { Part::seeds }, Sprite::utility, "SEEDS", size::fontKey, col::text);
    paintIconKey (g, { Part::undo }, Sprite::square, paint::Icon::undo, 15.0f, col::text, 2.6f);
    paintIconKey (g, { Part::redo }, Sprite::square, paint::Icon::redo, 15.0f, col::text, 2.6f);

    if (edited)
        paint::text (g, pb::tr ("machine.edited"), { 190.0f, 76.0f, 96.0f, 30.0f }, theme::condensedFont (size::fontSmall), col::cyanText, 1.0f,
                     juce::Justification::centredLeft);

    auto held = 0;

    for (const auto& reel : reels)
        held += reel.unit.locked ? 1 : 0;

    const auto left = juce::Justification::centredLeft;
    paint::text (g, pb::tr ("machine.chain"), { 1036.0f, 32.0f, 44.0f, 32.0f }, caption, col::lcdLabel, 1.0f, left);
    paint::glowText (g, juce::String (getReelCount()), { 1084.0f, 32.0f, 24.0f, 32.0f }, digits, 0.0f, left);
    paint::text (g, pb::tr ("machine.ofEight"), { 1108.0f, 32.0f, 50.0f, 32.0f }, theme::condensedFont (size::fontKey), col::lcdLabel, 0.3f, left);
    paint::text (g, pb::tr ("machine.held"), { 1166.0f, 32.0f, 74.0f, 32.0f }, caption, col::lcdLabel, 1.0f, juce::Justification::centredRight);
    paint::glowText (g, juce::String (held), { 1246.0f, 32.0f, 24.0f, 32.0f }, digits, 0.0f, left);

    const auto host = theme::condensedFont (size::fontSmall, theme::Weight::semiBold);
    paint::text (g, hostText, { 1024.0f, 76.0f, 146.0f, 15.0f }, host, col::textHost, 0.5f, left);
    paint::text (g, latencyText, { 1024.0f, 91.0f, 146.0f, 15.0f }, host, col::textHost, 0.5f, left);

    paintKey (g, { Part::releaseAll }, Sprite::wide, pb::tr ("machine.releaseAll"), size::fontKey, col::text);
}

void SlotMachine::paintReel (juce::Graphics& g, int index, juce::Point<float> shift)
{
    auto& reel = reels[static_cast<size_t> (index)];
    const auto window = windowBounds (index) + shift;
    const auto radius = size::cornerReel;

    juce::Graphics::ScopedSaveState state (g);

    if (! shift.isOrigin())
    {
        // Out of the machine and in the hand: a drum of its own.
        g.setColour (col::black.withAlpha (0.45f));
        g.fillRoundedRectangle (window.translated (0.0f, 8.0f).expanded (3.0f), radius);
        g.setColour (col::paperBottom);
        g.fillRoundedRectangle (window, radius);
    }

    juce::Path outline;
    outline.addRoundedRectangle (window, radius);
    g.reduceClipRegion (outline);

    renderDrum (reel, window.getWidth());
    g.setOpacity (reel.unit.bypassed && ! reel.turning ? 0.4f : 1.0f);
    g.drawImage (reel.picture, window);

    if (reel.popping)
    {
        const auto zoom = static_cast<float> (popScale (now - reel.stopMs, reel.slow));
        const auto face = juce::Rectangle<float> (window.getX(), window.getY() + faceTop, window.getWidth(), MachineArt::faceHeight);
        g.drawImage (art.face (reel.module, window.getWidth()),
                     face.withSizeKeepingCentre (face.getWidth() * zoom, face.getHeight() * zoom));
    }

    // The curve of the drum: dark above and below, a little light across the middle.
    {
        juce::ColourGradient shade (col::reelShade.withAlpha (0.74f), 0.0f, window.getY(),
                                    col::reelShade.withAlpha (0.72f), 0.0f, window.getBottom(), false);
        shade.addColour (0.30, col::reelShade.withAlpha (0.12f));
        shade.addColour (0.47, col::reelLight.withAlpha (0.05f));
        shade.addColour (0.70, col::reelShade.withAlpha (0.10f));
        g.setGradientFill (shade);
        g.fillRect (window);

        for (const auto fromLeft : { true, false })
        {
            const auto edge = fromLeft ? window.getX() : window.getRight();
            const auto inside = fromLeft ? edge + 12.0f : edge - 12.0f;
            g.setGradientFill (juce::ColourGradient (col::black.withAlpha (0.38f), edge, 0.0f, col::black.withAlpha (0.0f), inside, 0.0f, false));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (edge, inside), window.getY(), juce::jmax (edge, inside), window.getBottom()));
        }
    }

    const auto ring = [&] (juce::Colour line, juce::Colour inner, float thickness, float depth, float alpha)
    {
        for (float d = depth; d > 0.0f; d -= 4.0f)
        {
            g.setColour (inner.withAlpha (alpha * 0.16f));
            g.drawRoundedRectangle (window.reduced (thickness * 0.5f), radius, d * 2.0f);
        }

        g.setColour (line.withAlpha (alpha));
        g.drawRoundedRectangle (window.reduced (thickness * 0.5f), radius, thickness);
    };

    if (reel.turning)
    {
        // One of the last two, and the one before it stands: now everyone looks here.
        if (reel.slow && now >= reel.glowMs)
            ring (col::glowRing, col::glowInner, 4.0f, 28.0f, 0.15f + 0.85f * static_cast<float> (0.5 - 0.5 * std::cos ((now - reel.glowMs) / 340.0 * juce::MathConstants<double>::twoPi)));

        return;
    }

    if (reel.unit.locked)
        ring (col::cyan, col::cyan, 3.0f, 16.0f, 1.0f);
    else if (hover == Hit { Part::reel, index } && shift.isOrigin())
        ring (col::glowRing, col::glowInner, 2.0f, 8.0f, 0.55f);

    if (reel.unit.bypassed || reel.unit.locked)
    {
        const auto label = pb::tr (reel.unit.bypassed ? "machine.muted" : "machine.heldTag");
        const auto font = theme::condensedFont (size::fontKey, theme::Weight::extraBold);
        const auto box = juce::Rectangle<float> (theme::trackedWidth (font, label, 1.2f) + 20.0f, 21.0f)
                             .withCentre ({ window.getCentreX(), window.getBottom() - 18.5f });
        g.setColour (reel.unit.bypassed ? col::tagDark : col::cyan);
        g.fillRoundedRectangle (box, size::cornerSmall);
        paint::text (g, label, box, font, reel.unit.bypassed ? col::text : col::onCyan, 1.2f);
    }
}

void SlotMachine::paintStrip (juce::Graphics& g, int index)
{
    const auto& reel = reels[static_cast<size_t> (index)];
    const auto strip = stripBounds (index);

    if (reel.turning)
    {
        paint::glowText (g, "?", strip, theme::condensedFont (size::fontQuestion, theme::Weight::extraBold), 0.0f, juce::Justification::centred);
        return;
    }

    const auto wide = getReelCount() < 7;
    const auto held = reel.unit.locked;
    paintKey (g, { Part::hold, index }, wide ? (held ? Sprite::holdOn : Sprite::holdOff) : (held ? Sprite::holdSmallOn : Sprite::holdSmallOff),
              "HOLD", size::fontHold, held ? col::onCyan : col::text, held ? theme::Weight::extraBold : theme::Weight::bold);

    const auto on = ! reel.unit.bypassed;
    paintIconKey (g, { Part::bypass, index }, on ? Sprite::smallLit : Sprite::small, paint::Icon::power, 13.0f, on ? col::onLamp : col::textOff);
    paintIconKey (g, { Part::reroll, index }, Sprite::small, paint::Icon::spin, 13.0f, col::text);
    paintIconKey (g, { Part::remove, index }, Sprite::small, paint::Icon::cross, 13.0f, col::text);

    // How much of the module is in the sound.
    paint::text (g, "WET", { strip.getX() + 4.0f, stripTop + 39.0f, 26.0f, 13.0f }, theme::condensedFont (size::fontTiny), col::textDim, 1.0f,
                 juce::Justification::centredLeft);

    const auto first = strip.getX() + 32.0f;
    const auto pitch = (strip.getRight() - 4.0f - first + 2.0f) / static_cast<float> (wetSegments);
    const auto lit = juce::roundToInt (reel.unit.wet * wetSegments);

    for (int k = 0; k < wetSegments; ++k)
        paint::segment (g, { first + static_cast<float> (k) * pitch, stripTop + 42.5f, pitch - 2.0f, 6.0f }, col::amber, k < lit && on);

    const auto alpha = on ? 1.0f : 0.45f;

    for (int k = 0; k < static_cast<int> (reel.face.size()); ++k)
    {
        const auto& field = reel.fields[static_cast<size_t> (reel.face[static_cast<size_t> (k)])];
        const auto cell = boundsOf ({ Part::knob, index, k });
        const auto centre = juce::Point<float> (cell.getCentreX(), cell.getY() + 36.0f);

        paint::text (g, field.label, { cell.getX() + 1.0f, cell.getY(), cell.getWidth() - 2.0f, 13.0f }, theme::condensedFont (size::fontLabel),
                     col::label.withMultipliedAlpha (alpha), 0.8f);

        paint::knobArc (g, centre, 20.0f, 0.0f, 1.0f, col::knobTrack, 3.4f);
        paint::knobArc (g, centre, 20.0f, static_cast<float> (field.bandFrom), static_cast<float> (field.bandTo), col::amberDim.withMultipliedAlpha (alpha), 3.4f);
        paint::knobArc (g, centre, 20.0f, static_cast<float> (field.origin), static_cast<float> (field.effective),
                        (field.edited ? col::cyan : col::amber).withMultipliedAlpha (alpha), 3.4f);
        art.draw (g, Sprite::knobSmall, centre - juce::Point<float> (17.9f, 17.9f), 0.8f, alpha);
        paint::knobPointer (g, centre, static_cast<float> (field.position), 14.0f, 10.0f, 3.0f, col::pointer);

        const auto text = theme::monoFont (size::fontLabel, true);
        const auto narrow = theme::condensedFont (size::fontKey);
        paint::text (g, field.reading, { cell.getX() + 1.0f, cell.getY() + 57.0f, cell.getWidth() - 2.0f, 14.0f },
                     theme::trackedWidth (text, field.reading, 0.0f) > cell.getWidth() - 4.0f ? narrow : text,
                     (field.edited ? col::cyanText : col::text).withMultipliedAlpha (alpha));
    }
}

void SlotMachine::paintGlue (juce::Graphics& g)
{
    const auto window = glueBounds();

    if (! g.clipRegionIntersects (window.withBottom (660.0f).expanded (8.0f).getSmallestIntegerContainer()))
        return;

    art.drawSymbol (g, ModuleId::glue, { window.getX() + 7.0f, window.getY() + 78.0f }, 92.0f, glueBypassed ? 0.35f : 1.0f);

    const auto shadowed = [&] (const juce::String& label, float y, float height, const juce::Font& font, juce::Colour ink)
    {
        const juce::Rectangle<float> area { window.getX() + 4.0f, window.getY() + y, window.getWidth() - 8.0f, height };
        paint::text (g, label, area.translated (0.0f, 1.5f), font, col::black.withAlpha (0.7f), 1.0f);
        paint::text (g, label, area, font, ink, 1.0f);
    };

    shadowed ("GLUE", 181.0f, 24.0f, theme::condensedFont (size::fontReel, theme::Weight::extraBold), col::glueText);
    shadowed (glueBypassed ? pb::tr ("machine.muted") : pb::tr ("machine.alwaysLast"), 205.0f, 17.0f, theme::condensedFont (size::fontSmall), col::glueSub);

    paintIconKey (g, { Part::glueBypass }, glueBypassed ? Sprite::small : Sprite::smallLit, paint::Icon::power, 13.0f, glueBypassed ? col::textOff : col::onLamp);
    paintIconKey (g, { Part::add }, Sprite::plus, paint::Icon::plus, 26.0f, col::onAmber, 4.0f);

    const auto middle = window.getCentreX();
    paint::text (g, isFull() ? pb::tr ("machine.full") : pb::tr ("machine.add"), { middle - 52.0f, stripTop + 105.0f, 104.0f, 16.0f },
                 theme::condensedFont (size::fontBody), col::amberValue, 0.8f);

    if (const auto gone = getRestorable(); gone != ModuleId::glue)
    {
        paintKey (g, { Part::restore }, Sprite::utility, pb::tr ("machine.restore"), size::fontKey, col::text);
        paint::text (g, juce::String (info (gone).displayName).toUpperCase(), { middle - 52.0f, stripTop + 164.0f, 104.0f, 15.0f },
                     theme::condensedFont (size::fontKey), col::textDim, 0.6f);
    }
}

void SlotMachine::paintConsole (juce::Graphics& g)
{
    if (! g.clipRegionIntersects ({ 0, 664, size::windowWidth, 156 }))
        return;

    if (g.clipRegionIntersects (scopeArea.getSmallestIntegerContainer()))
    {
        g.setColour (col::grid);
        g.fillRect (scopeArea.getX(), scopeArea.getCentreY(), scopeArea.getWidth(), 1.0f);

        for (int i = 1; i < 4; ++i)
            g.fillRect (scopeArea.getX() + scopeArea.getWidth() * static_cast<float> (i) * 0.25f, scopeArea.getY(), 1.0f, scopeArea.getHeight());

        const auto trace = [&] (const std::vector<float>& signal, juce::Colour colour, float thickness)
        {
            if (signal.size() < 2)
                return;

            juce::Path line;

            for (size_t i = 0; i < signal.size(); ++i)
            {
                const juce::Point<float> p { scopeArea.getX() + scopeArea.getWidth() * static_cast<float> (i) / static_cast<float> (signal.size() - 1),
                                             scopeArea.getCentreY() - juce::jlimit (-1.0f, 1.0f, signal[i]) * 38.0f };
                i == 0 ? line.startNewSubPath (p) : line.lineTo (p);
            }

            g.setColour (colour);
            g.strokePath (line, juce::PathStrokeType (thickness, juce::PathStrokeType::curved));
        };

        trace (signalIn, col::scopeIn, 1.4f);
        trace (signalOut, col::amber, 2.0f);
    }

    for (int channel = 0; channel < 2; ++channel)
    {
        const auto y = 774.0f + 14.0f * static_cast<float> (channel);
        paint::text (g, channel == 0 ? "L" : "R", { 28.0f, y, 14.0f, 10.0f }, theme::condensedFont (size::fontLabel), col::textDim, 0.0f,
                     juce::Justification::centredLeft);

        const auto lit = juce::roundToInt (levels[static_cast<size_t> (channel)] * meterSegments);

        for (int k = 0; k < meterSegments; ++k)
            paint::segment (g, { 44.0f + static_cast<float> (k) * 12.45f, y + 1.0f, 10.4f, 8.0f }, k >= meterClip ? col::clip : col::amber, k < lit);
    }

    for (int i = 0; i < numControls; ++i)
    {
        const auto place = masterPlace (i);
        const auto& state = controls[static_cast<size_t> (i)];
        const auto big = i == 0;
        const juce::Point<float> centre { place.x + place.box * 0.5f, place.y + 17.0f + place.box * 0.5f };
        const auto radius = place.box * 0.5f - 4.0f;
        const auto zoom = big ? 0.76f : 1.02f;
        const auto knob = MachineArt::sizeOf (big ? Sprite::knobRed : Sprite::knobSmall).x * zoom;

        paint::text (g, masterName (i), { place.x - 14.0f, place.y, place.box + 28.0f, 16.0f }, theme::condensedFont (size::fontKey), col::textMaster, 1.0f);
        paint::knobArc (g, centre, radius, 0.0f, 1.0f, col::knobTrack, 4.0f);
        paint::knobArc (g, centre, radius, static_cast<float> (state.origin), static_cast<float> (state.position), col::amber, 4.0f);
        art.draw (g, big ? Sprite::knobRed : Sprite::knobSmall, centre - juce::Point<float> (knob * 0.5f, knob * 0.5f), zoom);
        paint::knobPointer (g, centre, static_cast<float> (state.position), big ? 30.0f : 13.0f, big ? 18.0f : 9.0f, big ? 5.0f : 3.0f,
                            big ? col::pointerRed : col::pointer);
        paint::text (g, state.reading, { place.x - 14.0f, place.y + 18.0f + place.box - (big ? 10.0f : 0.0f), place.box + 28.0f, 15.0f },
                     theme::monoFont (size::fontSmall, true), col::amberValue);
    }

    for (int i = 0; i < 4; ++i)
    {
        const auto lit = static_cast<int> (mode) == i;
        paintKey (g, { Part::mode, -1, i }, lit ? Sprite::modeOn : Sprite::modeOff, model::modeLabel (static_cast<Mode> (i)), size::fontMode,
                  lit ? col::onAmber : col::modeOff, theme::Weight::extraBold, 1.0f);
    }

    if (const auto key = boundsOf ({ Part::instant }); g.clipRegionIntersects (key.expanded (8.0f).getSmallestIntegerContainer()))
    {
        const Hit hit { Part::instant };
        art.draw (g, Sprite::shuffle, key.getPosition());

        const auto cap = key.reduced (9.0f);

        if (instantOn)
        {
            juce::ColourGradient light (col::shuffleTop.withAlpha (0.55f), 0.0f, cap.getY(), col::shuffleLow.withAlpha (0.45f), 0.0f, cap.getBottom(), false);
            light.addColour (0.5, col::shuffleLow.withAlpha (0.0f));
            g.setGradientFill (light);
        }
        else
        {
            g.setColour (col::shuffleOff);
        }

        g.fillRoundedRectangle (cap, size::cornerReel);

        // The lamp: on or off without telling the colours of the key apart.
        const auto lamp = juce::Rectangle<float> (34.0f, 6.0f).withCentre ({ key.getCentreX(), cap.getY() + 11.0f });
        g.setColour (instantOn ? col::lampOn : col::lampOff);
        g.fillRoundedRectangle (lamp, 3.0f);
        g.setColour (col::onAmber.withAlpha (0.8f));
        g.drawRoundedRectangle (lamp, 3.0f, 1.2f);

        if (hover == hit || pressed == hit)
        {
            g.setColour (juce::Colours::white.withAlpha (pressed == hit ? 0.22f : 0.09f));
            g.fillRoundedRectangle (cap, size::cornerReel);
        }

        const auto letters = [&] (const juce::String& label, float y, float height, float fontSize)
        {
            const juce::Rectangle<float> area { key.getX(), key.getY() + y, key.getWidth(), height };
            const auto font = theme::condensedFont (fontSize, theme::Weight::extraBold);

            if (instantOn)
                paint::text (g, label, area.translated (0.0f, 1.0f), font, col::onAmberLip.withAlpha (0.7f), 2.0f);

            paint::text (g, label, area, font, instantOn ? col::onAmber : col::modeOff, 2.0f);
        };

        letters ("INSTANT", 29.0f, 38.0f, size::fontInstant);
        letters ("SHUFFLE", 68.0f, 20.0f, 19.0f);
    }
}

// --- the hand -----------------------------------------------------------------------------------------

void SlotMachine::repaintReel (int reel)
{
    repaint (windowBounds (reel).getSmallestIntegerContainer());
    repaint (stripBounds (reel).getSmallestIntegerContainer().expanded (6));
}

void SlotMachine::repaintPart (Hit hit)
{
    if (hit.part != Part::none)
        repaint (boundsOf (hit).expanded (8.0f).getSmallestIntegerContainer());
}

void SlotMachine::mouseMove (const juce::MouseEvent& event)
{
    const auto next = hitAt (event.position);

    if (next == hover)
        return;

    repaintPart (hover);
    hover = next;
    repaintPart (hover);

    const auto enabled = isEnabled (hover);
    setMouseCursor (hover.part == Part::knob || hover.part == Part::master ? juce::MouseCursor::UpDownResizeCursor
                    : enabled ? juce::MouseCursor::PointingHandCursor
                              : juce::MouseCursor::NormalCursor);
}

void SlotMachine::mouseExit (const juce::MouseEvent&)
{
    repaintPart (hover);
    hover = {};
}

void SlotMachine::mouseDown (const juce::MouseEvent& event)
{
    const auto hit = hitAt (event.position);
    pressed = {};
    dragged = false;
    carriedBy = 0.0f;

    if (! isEnabled (hit))
        return;

    if (event.mods.isPopupMenu())
    {
        // The host's own menu for its own parameters - automation, MIDI learn (D-123).
        if (hit.part == Part::master && onHostMenuRequested != nullptr)
            onHostMenuRequested (static_cast<Control> (hit.index));

        return;
    }

    pressed = hit;
    pressedAt = event.position;
    repaintPart (hit);

    if (hit.part == Part::knob)
    {
        const auto& reel = reels[static_cast<size_t> (hit.reel)];
        dragValue = reel.fields[static_cast<size_t> (reel.face[static_cast<size_t> (hit.index)])].position;
    }
    else if (hit.part == Part::master)
    {
        dragValue = controls[static_cast<size_t> (hit.index)].position;

        if (onGestureStart != nullptr)
            onGestureStart (static_cast<Control> (hit.index));
    }
    else if (hit.part == Part::lever)
    {
        leverStep = 0;
        leverFired = false;
        leverPressedMs = now;
    }
}

void SlotMachine::dragKnob (const juce::MouseEvent& event)
{
    dragValue = juce::jlimit (0.0, 1.0, dragValue + (pressedAt.y - event.position.y) / (event.mods.isShiftDown() ? 700.0 : 140.0));
    pressedAt = event.position;

    if (pressed.part == Part::master)
    {
        if (onValueChange != nullptr)
            onValueChange (static_cast<Control> (pressed.index), dragValue);

        return;
    }

    if (! juce::isPositiveAndBelow (pressed.reel, getReelCount()))
        return;

    // Copies: reporting the value brings the next chain in, which replaces the reel.
    const auto module = reels[static_cast<size_t> (pressed.reel)].module;
    const auto& reel = reels[static_cast<size_t> (pressed.reel)];
    const auto field = reel.fields[static_cast<size_t> (reel.face[static_cast<size_t> (pressed.index)])];

    if (onParamChanged != nullptr)
        onParamChanged (module, field.key, model::valueAt (field, dragValue));
}

void SlotMachine::mouseDrag (const juce::MouseEvent& event)
{
    const auto moved = event.position - pressedAt;

    switch (pressed.part)
    {
        case Part::knob:
        case Part::master:
            dragged = true;
            dragKnob (event);
            break;

        case Part::reel:
            // Sideways out of its place. An unsteady click stays a click.
            if (! dragged && std::abs (moved.x) > 10.0f && getReelCount() > 1 && ! isSpinning())
                dragged = true;

            if (dragged)
            {
                carriedBy = moved.x;
                repaint (0, static_cast<int> (windowTop) - 10, static_cast<int> (leverArea.getX()), static_cast<int> (windowHeight) + 24);
            }

            break;

        case Part::lever:
        {
            dragged = dragged || std::abs (moved.y) > 5.0f;
            leverFrame = juce::jlimit (0, leverBottom, juce::roundToInt (moved.y / leverTravel));
            repaint (leverArea.toNearestInt());

            if (leverFrame == leverBottom && ! leverFired)
            {
                leverFired = true;
                pullLever();
            }

            break;
        }

        case Part::none: case Part::seeds: case Part::undo: case Part::redo: case Part::releaseAll: case Part::hold: case Part::bypass:
        case Part::reroll: case Part::remove: case Part::glueBypass: case Part::add: case Part::restore: case Part::mode: case Part::instant:
            break;
    }
}

void SlotMachine::mouseUp (const juce::MouseEvent& event)
{
    const auto hit = std::exchange (pressed, Hit {});
    const auto moved = std::exchange (dragged, false);
    repaintPart (hit);

    switch (hit.part)
    {
        case Part::none:
            return;

        case Part::knob:
            if (moved && onEditFinished != nullptr)
                onEditFinished();

            return;

        case Part::master:
            if (onGestureEnd != nullptr)
                onGestureEnd (static_cast<Control> (hit.index));

            return;

        case Part::lever:
            nextLeverMs = now;

            // A click spins at once, and the lever goes down and up behind it. A quick press is a click even
            // when the hand slipped; a slow pull let go early only gets the lever back.
            if (! leverFired && (! moved || now - leverPressedMs <= leverClickMs))
            {
                leverStep = 1;
                pullLever();
            }
            else
            {
                leverStep = leverFrame > 0 ? -1 : 0;
            }

            return;

        case Part::reel:
            // Carried out and brought back is a click with an unsteady hand (D-137).
            if (moved && std::abs (carriedBy) > 10.0f)
            {
                const auto to = insertionAt (windowBounds (hit.reel).getCentreX() + carriedBy);
                const auto module = getModule (hit.reel);
                carriedBy = 0.0f;
                repaint();

                // The two gaps next to it are the place it is in.
                if (to != hit.reel && to != hit.reel + 1 && onReorder != nullptr)
                    onReorder (module, to);

                return;
            }

            carriedBy = 0.0f;

            if (moved)
                repaint();

            break;

        case Part::seeds: case Part::undo: case Part::redo: case Part::releaseAll: case Part::hold: case Part::bypass: case Part::reroll:
        case Part::remove: case Part::glueBypass: case Part::add: case Part::restore: case Part::mode: case Part::instant:
            break;
    }

    // A key counts when the hand leaves it where it was pressed.
    if (boundsOf (hit).contains (event.position))
        press (hit);
}

void SlotMachine::pullLever()
{
    if (onSpin != nullptr)
        onSpin (instantOn ? Motion::instant : Motion::lever);
}

void SlotMachine::press (Hit hit)
{
    const auto report = [] (const std::function<void()>& callback) { if (callback != nullptr) callback(); };
    const auto tell = [] (const std::function<void (ModuleId)>& callback, ModuleId module) { if (callback != nullptr) callback (module); };
    const auto module = getModule (hit.reel);

    switch (hit.part)
    {
        case Part::seeds:      report (onSeeds); break;
        case Part::undo:       report (onUndo); break;
        case Part::redo:       report (onRedo); break;
        case Part::releaseAll: report (onReleaseAll); break;
        case Part::add:        report (onAdd); break;
        case Part::reel:       tell (onOpen, module); break;
        case Part::hold:       tell (onToggleHold, module); break;
        case Part::bypass:     tell (onToggleBypass, module); break;
        case Part::reroll:     tell (onReroll, module); break;
        case Part::remove:     tell (onRemove, module); break;
        case Part::glueBypass: tell (onToggleBypass, ModuleId::glue); break;
        case Part::restore:    tell (onRestore, getRestorable()); break;

        case Part::mode:
            if (onModeChosen != nullptr)
                onModeChosen (static_cast<Mode> (hit.index));

            break;

        case Part::instant:
            // A switch: it says how the next pull of the lever spins, and starts and ends nothing.
            if (onInstantToggled != nullptr)
                onInstantToggled (! instantOn);

            break;

        case Part::none: case Part::knob: case Part::master: case Part::lever:
            break;
    }
}

void SlotMachine::mouseDoubleClick (const juce::MouseEvent& event)
{
    const auto hit = hitAt (event.position);

    if (hit.part == Part::master)
    {
        if (onDefaultRequested != nullptr)
            onDefaultRequested (static_cast<Control> (hit.index));
    }
    else if (hit.part == Part::knob && onParamReset != nullptr)
    {
        const auto& reel = reels[static_cast<size_t> (hit.reel)];
        const auto module = reel.module;
        const auto key = reel.fields[static_cast<size_t> (reel.face[static_cast<size_t> (hit.index)])].key;
        onParamReset (module, key);
    }
}

juce::String SlotMachine::getTooltip()
{
    switch (hover.part)
    {
        case Part::undo:       return pb::tr ("tip.undo");
        case Part::redo:       return pb::tr ("tip.redo");
        case Part::reel:       return pb::tr ("tip.reel");
        case Part::hold:       return pb::tr ("tip.hold");
        case Part::bypass:     return "Bypass";
        case Part::reroll:     return pb::tr ("tip.reroll");
        case Part::remove:     return pb::tr ("tip.remove");
        case Part::glueBypass: return pb::tr ("tip.glue");
        case Part::add:        return pb::tr ("tip.add");
        case Part::lever:      return pb::tr ("tip.lever");
        case Part::instant:    return pb::tr ("tip.instant");
        case Part::mode:       return pb::tr ("tip.mode");

        case Part::none: case Part::seeds: case Part::releaseAll: case Part::knob: case Part::restore: case Part::master:
            return {};
    }

    return {};
}

} // namespace shufflefx::gui
