// Pictures of the whole editor, with the real processor behind it, for docs/screenshots (CLAUDE.md 1.3).
//
//     ShuffleFX_screenshots <folder> [scale]
//
// Every scene is reached the way a user reaches it: by pressing the parts of the machine.

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cstdio>

using namespace shufflefx;
using gui::SlotMachine;

namespace
{

template <typename Type>
Type* find (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* found = dynamic_cast<Type*> (child))
            return found;

        if (auto* found = find<Type> (*child))
            return found;
    }

    return nullptr;
}

juce::MouseEvent eventAt (juce::Component& target, juce::Point<float> at)
{
    return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             &target, &target, juce::Time(), at, juce::Time(), 1, false };
}

void press (juce::Component& target, juce::Point<float> at)
{
    target.mouseDown (eventAt (target, at));
    target.mouseUp (eventAt (target, at));
}

struct Studio
{
    Studio (juce::File folderToUse, float scaleToUse) : folder (std::move (folderToUse)), scale (scaleToUse)
    {
        processor.prepareToPlay (48000.0, 512);
        editor.reset (processor.createEditor());
        machine = find<SlotMachine> (*editor);
        panel = find<gui::ModulePanel> (*editor);
        addMenu = find<gui::AddModuleMenu> (*editor);
        editor->setSize (theme::size::windowWidth, theme::size::windowHeight);

        // Something to see on the display.
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;

        for (int block = 0; block < 90; ++block)
        {
            for (int i = 0; i < 512; ++i)
            {
                const auto t = (block * 512 + i) / 48000.0;
                const auto value = static_cast<float> (0.5 * std::exp (-6.0 * std::fmod (t, 0.25)) * std::sin (t * 700.0));
                buffer.setSample (0, i, value);
                buffer.setSample (1, i, value);
            }

            processor.processBlock (buffer, midi);
        }
    }

    void pressPart (SlotMachine::Hit hit) { press (*machine, machine->boundsOf (hit).getCentre()); }

    /** Waits until the next shuffle is prepared: there is no message loop here that could bring it later. */
    void prepareShuffle()
    {
        for (auto t = 0.0; ! processor.prepareShuffle (t); t += 20.0)
            juce::Thread::sleep (20);
    }

    void run (double milliseconds) { for (const auto end = clock + milliseconds; clock < end; clock += 16.0) machine->advance (clock); }

    void take (const juce::String& name)
    {
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        const auto file = folder.getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
        std::printf ("%s\n", file.getFullPathName().toRawUTF8());
    }

    juce::File folder;
    float scale;
    ShuffleFXProcessor processor { folder.getChildFile ("history.jsonl"), folder.getChildFile ("favorites.json") };
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    SlotMachine* machine = nullptr;
    gui::ModulePanel* panel = nullptr;
    gui::AddModuleMenu* addMenu = nullptr;
    double clock = 1.0;
};

} // namespace

int main (int count, char** arguments)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    using Part = SlotMachine::Part;

    if (count < 2)
        return 1;

    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (arguments[1]);
    folder.createDirectory();
    Studio studio (folder, count > 2 ? juce::String (arguments[2]).getFloatValue() : 1.0f);

    studio.run (100.0);
    studio.take ("machine-start");
    studio.pressPart ({ Part::instant });
    studio.take ("machine-instant");
    studio.pressPart ({ Part::instant });

    studio.pressPart ({ Part::hold, 1 });
    studio.pressPart ({ Part::bypass, 2 });
    studio.pressPart ({ Part::remove, 3 });
    studio.take ("machine-held-muted-removed");

    studio.pressPart ({ Part::reel, 1 });
    studio.take ("machine-open");
    press (*studio.panel, studio.panel->keyBounds (gui::ModulePanel::Key::close).getCentre());

    studio.pressPart ({ Part::seeds });
    studio.take ("machine-seeds");
    studio.pressPart ({ Part::seeds });

    studio.pressPart ({ Part::add });
    studio.take ("machine-add");
    press (*studio.addMenu, studio.addMenu->randomBounds().getCentre());
    studio.run (1500.0);

    while (! studio.machine->isFull())
    {
        studio.pressPart ({ Part::add });
        press (*studio.addMenu, studio.addMenu->randomBounds().getCentre());
        studio.run (1500.0);
    }

    studio.take ("machine-eight");

    studio.prepareShuffle();
    studio.pressPart ({ Part::lever });
    studio.run (1200.0);
    studio.take ("machine-spin");
    studio.run (6000.0);
    studio.take ("machine-suspense");
    studio.run (20000.0);

    while (studio.machine->getReelCount() > 1)
    {
        studio.pressPart ({ Part::remove, 0 });
        studio.take ("machine-reels-" + juce::String (studio.machine->getReelCount()));
    }

    return 0;
}
