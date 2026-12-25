#include "gui/MachineArt.h"

#include "gui/Paint.h"
#include "gui/Theme.h"

#include "ShuffleFXMachine.h"

#include <cmath>
#include <vector>

namespace shufflefx::gui
{

namespace
{

constexpr float sheetWidth = static_cast<float> (theme::size::windowWidth);
constexpr float sheetHeight = static_cast<float> (theme::size::windowHeight);

/** Where the reel pictures lie on the sheet. */
const juce::Rectangle<float> reelRegion { 0.0f, 126.0f, 1298.0f, 530.0f };

constexpr float controlsWidth = 640.0f, controlsHeight = 240.0f;
constexpr int symbolCell = 308;            ///< one cell of the symbol sheet, 14 px of it margin for the shadow
constexpr int symbolInner = 280;
constexpr float bulbSize = 22.0f;

struct Place { float x, y, w, h; };

Place placeOf (Sprite sprite) noexcept
{
    switch (sprite)
    {
        case Sprite::holdOff:      return { 10.0f, 10.0f, 78.0f, 32.0f };
        case Sprite::holdOn:       return { 100.0f, 10.0f, 78.0f, 32.0f };
        case Sprite::modeOff:      return { 190.0f, 10.0f, 100.0f, 42.0f };
        case Sprite::modeOn:       return { 300.0f, 10.0f, 100.0f, 42.0f };
        case Sprite::utility:      return { 410.0f, 10.0f, 78.0f, 30.0f };
        case Sprite::square:       return { 500.0f, 10.0f, 34.0f, 30.0f };
        case Sprite::small:        return { 545.0f, 10.0f, 26.0f, 28.0f };
        case Sprite::smallLit:     return { 580.0f, 10.0f, 26.0f, 28.0f };
        case Sprite::shuffle:      return { 10.0f, 70.0f, 196.0f, 112.0f };
        case Sprite::plus:         return { 220.0f, 70.0f, 64.0f, 64.0f };
        case Sprite::knobSmall:    return { 447.6f, 77.6f, 44.8f, 44.8f };
        case Sprite::knobRed:      return { 499.52f, 69.52f, 120.96f, 120.96f };
        case Sprite::wide:         return { 10.0f, 204.0f, 112.0f, 30.0f };
        case Sprite::holdSmallOff: return { 140.0f, 204.0f, 52.0f, 32.0f };
        case Sprite::holdSmallOn:  return { 204.0f, 204.0f, 52.0f, 32.0f };
    }

    return {};
}

struct Resource { const void* data; int bytes; };

Resource reelPicture (int reels)
{
    switch (reels)
    {
        case 1: return { machine::reels1_jpg, machine::reels1_jpgSize };
        case 2: return { machine::reels2_jpg, machine::reels2_jpgSize };
        case 3: return { machine::reels3_jpg, machine::reels3_jpgSize };
        case 4: return { machine::reels4_jpg, machine::reels4_jpgSize };
        case 5: return { machine::reels5_jpg, machine::reels5_jpgSize };
        case 6: return { machine::reels6_jpg, machine::reels6_jpgSize };
        case 7: return { machine::reels7_jpg, machine::reels7_jpgSize };
        default: return { nullptr, 0 };
    }
}

/** For every target pixel the source pixels it covers and how much of each. */
struct Span { int first; std::vector<float> weights; };

std::vector<Span> spansFor (int source, int target)
{
    std::vector<Span> spans (static_cast<size_t> (target));
    const auto ratio = static_cast<double> (source) / target;

    for (int i = 0; i < target; ++i)
    {
        auto& span = spans[static_cast<size_t> (i)];

        // Shrinking: the area under the pixel. Growing: a window of one source pixel, which is linear
        // interpolation.
        const auto width = juce::jmax (1.0, ratio);
        const auto centre = (i + 0.5) * ratio;
        const auto from = centre - width * 0.5, to = centre + width * 0.5;
        span.first = juce::jlimit (0, source - 1, static_cast<int> (std::floor (from)));
        const auto last = juce::jlimit (span.first, source - 1, static_cast<int> (std::ceil (to)) - 1);
        auto total = 0.0;

        for (int k = span.first; k <= last; ++k)
        {
            const auto covered = juce::jmax (0.0, juce::jmin (to, k + 1.0) - juce::jmax (from, static_cast<double> (k)));
            span.weights.push_back (static_cast<float> (covered));
            total += covered;
        }

        for (auto& w : span.weights)
            w = total > 0.0 ? static_cast<float> (w / total) : 1.0f / static_cast<float> (span.weights.size());
    }

    return spans;
}

} // namespace

juce::Image resampled (const juce::Image& source, juce::Rectangle<int> area, int width, int height)
{
    width = juce::jmax (1, width);
    height = juce::jmax (1, height);

    const auto isOpaque = source.isRGB();
    juce::Image result (juce::Image::ARGB, width, height, true, juce::SoftwareImageType());

    if (! source.isValid() || area.isEmpty())
        return result;

    const auto columns = spansFor (area.getWidth(), width);
    const auto rows = spansFor (area.getHeight(), height);

    // Columns first, into floats, then rows. Premultiplied throughout, so transparent edges stay clean.
    std::vector<float> middle (static_cast<size_t> (width * area.getHeight() * 4));

    {
        const juce::Image::BitmapData in (source, area.getX(), area.getY(), area.getWidth(), area.getHeight());
        const auto stride = in.pixelStride;

        for (int y = 0; y < area.getHeight(); ++y)
        {
            const auto* line = in.getLinePointer (y);
            auto* out = middle.data() + static_cast<size_t> (y * width * 4);

            for (int x = 0; x < width; ++x, out += 4)
            {
                const auto& span = columns[static_cast<size_t> (x)];
                float sum[4] = {};

                for (size_t k = 0; k < span.weights.size(); ++k)
                {
                    const auto* p = line + (span.first + static_cast<int> (k)) * stride;
                    const auto w = span.weights[k];

                    // JUCE keeps both formats in memory as blue, green, red (, alpha) on every system we build for.
                    sum[0] += w * p[0];
                    sum[1] += w * p[1];
                    sum[2] += w * p[2];
                    sum[3] += w * (isOpaque ? 255.0f : static_cast<float> (p[3]));
                }

                std::copy (sum, sum + 4, out);
            }
        }
    }

    juce::Image::BitmapData out (result, juce::Image::BitmapData::writeOnly);
    std::vector<float> line (static_cast<size_t> (width * 4));

    for (int y = 0; y < height; ++y)
    {
        const auto& span = rows[static_cast<size_t> (y)];
        std::fill (line.begin(), line.end(), 0.0f);

        for (size_t k = 0; k < span.weights.size(); ++k)
        {
            const auto* in = middle.data() + static_cast<size_t> ((span.first + static_cast<int> (k)) * width * 4);
            const auto w = span.weights[k];

            for (size_t i = 0; i < line.size(); ++i)
                line[i] += w * in[i];
        }

        auto* p = out.getLinePointer (y);

        for (size_t i = 0; i < line.size(); ++i)
            p[i] = static_cast<juce::uint8> (juce::jlimit (0.0f, 255.0f, line[i] + 0.5f));
    }

    return result;
}

void MachineArt::setScale (float physicalPixelsPerUnit)
{
    if (juce::approximatelyEqual (scale, physicalPixelsPerUnit) || physicalPixelsPerUnit <= 0.0f)
        return;

    scale = physicalPixelsPerUnit;
    cabinetImage = {};
    cabinetReels = 0;
    pictures.clear();
    symbols.clear();
    faces.clear();
}

const juce::Image& MachineArt::cached (int key, const void* data, int bytes, float width, float height,
                                       bool forScreen)
{
    auto& image = pictures[key];

    if (! image.isValid())
    {
        const auto source = juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (bytes));
        image = resampled (source, source.getBounds(), juce::roundToInt (width * scale), juce::roundToInt (height * scale));

        if (forScreen)
            image = juce::NativeImageType().convert (image);
    }

    return image;
}

const juce::Image& MachineArt::cabinet (int reels)
{
    reels = juce::jlimit (1, 8, reels);

    if (cabinetReels == reels && cabinetImage.isValid())
        return cabinetImage;

    // The eight reel machine is the whole picture; fewer reels replace the middle of it.
    const auto& whole = cached (0, machine::cabinet_jpg, machine::cabinet_jpgSize, sheetWidth, sheetHeight, false);

    if (const auto picture = reelPicture (reels); picture.data != nullptr)
    {
        cabinetImage = whole.createCopy();
        const auto& middle = cached (reels, picture.data, picture.bytes, reelRegion.getWidth(),
                                     reelRegion.getHeight(), false);
        juce::Graphics g (cabinetImage);
        g.drawImageAt (middle, juce::roundToInt (reelRegion.getX() * scale), juce::roundToInt (reelRegion.getY() * scale));
    }
    else
    {
        cabinetImage = whole;
    }

    // What is only ever drawn lives where the renderer has it at hand; what is computed on stays in memory.
    cabinetImage = juce::NativeImageType().convert (cabinetImage);
    cabinetReels = reels;
    return cabinetImage;
}

void MachineArt::drawLever (juce::Graphics& g, int frame, juce::Rectangle<float> area)
{
    const auto& strip = cached (20, machine::lever_jpg, machine::lever_jpgSize, area.getWidth() * numLeverFrames, area.getHeight());
    const auto width = static_cast<float> (strip.getWidth()) / numLeverFrames;
    const auto x = juce::roundToInt (width * static_cast<float> (juce::jlimit (0, numLeverFrames - 1, frame)));

    g.setOpacity (1.0f);
    g.drawImage (strip.getClippedImage ({ x, 0, juce::jmin (juce::roundToInt (width), strip.getWidth() - x), strip.getHeight() }), area);
}

juce::Point<float> MachineArt::sizeOf (Sprite sprite) noexcept
{
    const auto place = placeOf (sprite);
    return { place.w, place.h };
}

void MachineArt::draw (juce::Graphics& g, Sprite sprite, juce::Point<float> at, float zoom, float opacity)
{
    const auto& sheet = cached (21, machine::controls_png, machine::controls_pngSize, controlsWidth, controlsHeight);
    const auto place = placeOf (sprite);

    // The shadow falls a little outside the key; the neighbours on the sheet are at least that far away.
    constexpr float side = 5.0f, above = 2.0f, below = 6.0f;
    const juce::Rectangle<float> source { place.x - side, place.y - above, place.w + 2.0f * side, place.h + above + below };
    const auto pixels = (source * scale).toNearestInt().getIntersection (sheet.getBounds());

    if (pixels.isEmpty())
        return;

    const auto exact = pixels.toFloat() / scale;
    const juce::Rectangle<float> target { at.x + (exact.getX() - place.x) * zoom, at.y + (exact.getY() - place.y) * zoom,
                                          exact.getWidth() * zoom, exact.getHeight() * zoom };
    g.setOpacity (opacity);
    g.drawImage (sheet.getClippedImage (pixels), target);
}

void MachineArt::drawBulb (juce::Graphics& g, juce::Point<float> centre)
{
    g.setOpacity (1.0f);
    g.drawImage (cached (22, machine::bulb_png, machine::bulb_pngSize, bulbSize, bulbSize),
                 juce::Rectangle<float> (bulbSize, bulbSize).withCentre (centre));
}

const juce::Image& MachineArt::symbol (ModuleId module, float size)
{
    auto& image = symbols[{ static_cast<int> (module), juce::roundToInt (size * 8.0f) }];

    if (! image.isValid())
    {
        if (! symbolSheet.isValid())
            symbolSheet = juce::ImageFileFormat::loadFrom (machine::symbols_png, static_cast<size_t> (machine::symbols_pngSize));

        const auto index = static_cast<int> (module);
        const auto side = juce::roundToInt (size * scale * static_cast<float> (symbolCell) / static_cast<float> (symbolInner));
        image = resampled (symbolSheet, { index % 4 * symbolCell, index / 4 * symbolCell, symbolCell, symbolCell }, side, side);
        image = juce::NativeImageType().convert (image);
    }

    return image;
}

void MachineArt::drawSymbol (juce::Graphics& g, ModuleId module, juce::Point<float> at, float size, float opacity)
{
    const auto margin = size * static_cast<float> (symbolCell - symbolInner) * 0.5f / static_cast<float> (symbolInner);

    g.setOpacity (opacity);
    g.drawImage (symbol (module, size), juce::Rectangle<float> (at.x, at.y, size, size).expanded (margin));
}

const juce::Image& MachineArt::face (ModuleId module, float width)
{
    auto& image = faces[{ static_cast<int> (module), juce::roundToInt (width * 8.0f) }];

    if (! image.isValid())
    {
        image = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (width * scale)),
                             juce::jmax (1, juce::roundToInt (faceHeight * scale)), true, juce::SoftwareImageType());

        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (static_cast<float> (image.getWidth()) / width,
                                                      static_cast<float> (image.getHeight()) / faceHeight));

        const auto wide = width > 171.0f;
        const auto size = wide ? 106.0f : 96.0f;
        const auto top = wide ? 0.0f : 4.0f;

        drawSymbol (g, module, { (width - size) * 0.5f, top }, size);
        paint::text (g, juce::String (info (module).displayName).toUpperCase(),
                     { 2.0f, top + size + 2.0f, width - 4.0f, 22.0f },
                     theme::condensedFont (theme::size::fontReel, theme::Weight::extraBold), theme::colour::ink, 0.6f);
    }

    return image;
}

} // namespace shufflefx::gui
