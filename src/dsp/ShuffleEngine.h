#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "dsp/Clock.h"
#include "dsp/ModuleChain.h"
#include "dsp/RecipeApplier.h"
#include "dsp/Analyzer.h"
#include "dsp/TailManager.h"
#include "dsp/Shapes.h"
#include "dsp/character/CharacterModule.h"
#include "dsp/colour/ColourModule.h"
#include "dsp/delay/DelayModule.h"
#include "dsp/distortion/DistortionModule.h"
#include "dsp/filter/FilterModule.h"
#include "dsp/gate/GateModule.h"
#include "dsp/glue/GlueModule.h"
#include "dsp/modulation/ModulationModule.h"
#include "dsp/noise/NoiseModule.h"
#include "dsp/pitch/PitchShifter.h"
#include "dsp/reverb/ReverbModule.h"
#include "dsp/space/SpaceModule.h"
#include "dsp/time/TimeModule.h"

#include <atomic>

namespace shufflefx
{

/** The five performance controls, read fresh from the host parameters once per block (DESIGN.md 4.5,
    D-80). They are not part of the Recipe and never travel through the configuration handover: a seed does
    not decide them, and an automation ride must reach the audio without waiting for a message-thread hop. */
struct PerformanceControls
{
    double amount = 1.0;          ///< 0 to 1
    double globalMix = 1.0;       ///< 0 to 1
    double inGainDb = 0.0;        ///< -24 to +12
    double outGainDb = 0.0;       ///< -24 to +12
    double widthPercent = 100.0;  ///< 0 to 200
};

/** Everything between a Recipe and the audio: the modules, the chain that orders and blends them, and the
    clock they all read (DESIGN.md 5.1, 11.5).

    It sits between the processor and the modules for two reasons. The processor owns host concerns - buses,
    state chunk, editor - and should not also own the handover to the audio thread; and a test can drive
    this class directly, while an AudioProcessor needs the plugin build's preprocessor definitions.

    **The handover.** A Recipe is turned into plain values on the message thread and published to the audio
    thread with one atomic exchange (CLAUDE.md, Audio-Thread). The audio thread picks it up at the start of
    a block; nothing it does there allocates, and a configuration published mid-block waits for the next
    block rather than being applied halfway.

    **Two chains, not one** (DESIGN.md 11.4, D-21, D-97). A shuffle swaps which of them is active; the one
    that just lost the job keeps running for 300 ms so its reverb and delay tails can finish, and the
    `TailManager` fades between them. The outgoing chain *is* the old one - a pointer swap, never a copy of
    its state - and both are allocated in `prepare`, because allocating in the audio thread is forbidden. */
class ShuffleEngine
{
public:
    ShuffleEngine();

    /** Allocates. Message thread only, before audio starts. */
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Message thread. Queues a recipe for the audio thread. Only the structure that is expensive to
        derive - the chain order, the shape table, the delay's note length - is computed here; the
        parameter values are resolved per block, because Amount scales them and Amount can be automated. */
    void setRecipe (const Recipe& recipe);

    /** Audio thread. Reads the play head, picks up anything the message thread queued, applies the
        performance controls, runs the chain. */
    void process (juce::AudioBuffer<float>& buffer, juce::AudioPlayHead* playHead,
                  const PerformanceControls& controls);

    /** Constant for a sample rate, independent of which modules the recipe activates, and the same for
        both chains - they register the same modules (CLAUDE.md, Latenz; D-85). A crossfade of two chains
        with different latencies would comb-filter, so this is a precondition of 11.4, not a nicety. */
    int getLatencySamples() const noexcept { return chains[activeIndex].chain.getLatencySamples(); }

    /** Test access to the chain that is currently audible. The engine never reads these itself. A test
        that sets a switch here and then shuffles would find it on the other chain unset; every caller so
        far runs a single recipe, where the active chain never changes. */
    GlueModule& getGlue() noexcept { return chains[activeIndex].glue; }
    DistortionModule& getDistortion() noexcept { return chains[activeIndex].distortion; }

    /** Test access to the fade itself, for the crossfade tests. */
    TailManager& getTailManager() noexcept { return tail; }

    /** What the GUI may ask about the crossfade, from any thread (DESIGN.md 11.4, D-100).

        A second shuffle during a running fade is held for up to 300 ms. That is short, but on a fast
        double click it is felt, and a press that does nothing and says nothing reads as a stuck button
        rather than as "coming". So the state is carried whether or not anything shows it - **whether it
        shows is the user's call after the listening test**, and when that call comes the display is a
        label, not a new mechanism.

        `getTailManager()` is test access and unfit for this: the handover to the GUI goes through
        `std::atomic` or an `AbstractFifo` and through nothing else (CLAUDE.md, Audio-Thread). One word,
        written once per block by the audio thread, polled by the editor - the same shape as the Analyzer's
        six values (D-103).

        Two bits, not one. "A fade is running" and "a recipe is waiting" are different states: the first
        happens on every shuffle, the second only when a press was actually held back. A button that lit up
        for the first would blink on every shuffle and mean nothing.

        **One block late, and that is by construction.** `setRecipe` only publishes; whether the recipe is
        applied or held is decided on the audio thread when it picks the config up. So a press is visible
        here after the next block - 1.3 ms at 64 samples, which is nothing next to the 300 ms it reports
        on. Anything faster would mean deciding it twice, once on each thread. */
    struct CrossfadeStatus
    {
        bool fading = false;      ///< a crossfade is running, so a shuffle right now would be held
        bool pending = false;     ///< a shuffle *was* held and is waiting for the fade to end
    };

    CrossfadeStatus getCrossfadeStatus() const noexcept
    {
        const auto word = status.load (std::memory_order_relaxed);
        return { (word & 1) != 0, (word & 2) != 0 };
    }

    /** The band levels the GUI draws its walls from (DESIGN.md 15a, D-103). It sits after Glue, so what it
        reports is what leaves the plugin - including the autogain and the limiter. */
    Analyzer& getAnalyzer() noexcept { return analyzer; }

private:
    /** One recipe plus the structure derived from it. Trivially copyable: it travels between the threads
        as bytes, and it holds the Recipe itself rather than resolved values, because resolving depends on
        Amount and Amount is live. */
    struct Config
    {
        Recipe recipe;

        std::uint8_t order[numModules] {};
        int orderLength = 0;

        double swing = 0.0;

        // Per-module setup that is structure rather than value, and too expensive to redo per block:
        // baking a shape table is 257 evaluations, and none of it depends on Amount.
        int filterShape = 0;
        int filterSteps = 3;
        double filterCurve = 1.0;
        double filterDuty = 0.5;
        double filterCycleInQuarters = 1.0;

        int gateShape = 0;
        int gateSteps = 3;
        double gateCurve = 1.0;
        double gateDuty = 0.5;
        double gateSmooth = 0.05;
        double gateCycleInQuarters = 1.0;
        double gatePhase = 0.0;

        int spaceShape = 0;
        int spaceSteps = 3;
        double spaceCurve = 1.0;
        double spaceDuty = 0.5;
        double spaceCycleInQuarters = 1.0;
        double spacePhase = 0.0;

        double delayInQuarters = 0.5;
        double modulationCycleInQuarters = 4.0;

        /** The seven shapers added in version 5 (D-127). Structure only: the shape, its curve, the cycle
            and the phase. **Depth is deliberately absent** - it is a ranged parameter that Amount scales,
            so it arrives per block with the resolved values and never goes stale here. */
        struct ShaperSetup
        {
            bool active = false;
            int shape = 0;
            double curve = 1.0;
            double cycleInQuarters = 1.0;
            double phase = 0.0;
        };

        ShaperSetup shapers[numModules] {};

        /** Time's slots, resolved out of the recipe. The module never sees a quantised index. */
        TimeModule::Slot timeSlots[2] {};
        int timeSlotCount = 0;
    };

    /** One complete chain: every module, the chain that orders and blends them, and the configuration it
        is running. Two of these exist so a shuffle can be a swap rather than a reconfiguration. */
    struct Chain
    {
        Chain();

        void prepare (double sampleRate, int maxBlockSize, int numChannels);
        void reset();

        /** Structure derived from the recipe - chain order, shape tables, note lengths. */
        void applyConfig (const Config& config) noexcept;

        /** Resolves the recipe at the given Amount and hands the values to the chain. Arithmetic only, no
            allocation, so it is allowed per block. */
        void resolveParams (double amount) noexcept;

        void setControls (const PerformanceControls& controls) noexcept;

        TimeModule time;
        GateModule gate;
        FilterModule filter;
        SpaceModule space;
        CharacterModule character;
        ModulationModule modulation;
        PitchModule pitch;
        DistortionModule distortion;
        NoiseModule noise;
        DelayModule delay;
        ReverbModule reverb;
        ColourModule grain { ModuleId::grain };
        ColourModule tone { ModuleId::tone };
        ColourModule lofi { ModuleId::lofi };
        ColourModule motion { ModuleId::motion };
        GlueModule glue;
        ModuleChain chain;

        /** What this chain is running. The outgoing chain keeps its own, so a tail is resolved against the
            recipe that produced it rather than against the one that replaced it. */
        Config config {};

        /** The Amount the module parameters were last resolved at. Resolving again costs a handful of
            transcendentals per module, so it happens when the value actually moved and not every block. */
        double resolvedAmount = -1.0;
    };

    void takePublishedConfig() noexcept;

    /** Swaps the chains, configures the incoming one and starts the fade. Audio thread. */
    void beginSwitch (const Config& config, double amount) noexcept;

    Clock clock;

    Chain chains[2];
    TailManager tail;
    Analyzer analyzer;

    /** Which of the two is audible, and which is finishing its tails. */
    int activeIndex = 0;
    int tailIndex = 1;

    /** A recipe that arrived while a fade was running. Held rather than applied, because dropping the
        outgoing chain mid-fade is a bigger click than the one the fade exists to prevent (D-100). */
    Config pending {};
    bool hasPending = false;

    /** The two bits above, in one word. Written by the audio thread at the end of every block and by
        `setRecipe` on the message thread, read by the editor - `relaxed` because nothing else is ordered
        against it and a reading one block old is a reading one block old either way. */
    std::atomic<int> status { 0 };

    void publishStatus() noexcept
    {
        status.store ((tail.isFading() ? 1 : 0) | (hasPending ? 2 : 0), std::memory_order_relaxed);
    }

    /** Whether the first block after prepare still has to snap the blends.

        `prepare` snaps them against Amount 1, because it does not know what the host will send. If the
        host's Amount is 0, the chain then ramps down over 20 ms and the listener hears a fifth of a second
        of full effect at a setting that promises none. Snapping once more on the first block, at the Amount
        that actually arrived, costs nothing and removes it. */
    bool needsBlendSnap = true;

    /** Whether any recipe has been applied yet. The first one is snapped rather than faded: there is no
        sound to protect at load, and a 300 ms fade-in would sit at the start of every measurement (D-100). */
    bool hasRecipe = false;

    /** Three buffers, exchanged rather than queued.

        Only the newest configuration is ever wanted, which a queue gets wrong at both ends: full, it drops
        the newest and leaves the chain on a stale recipe; not full, it makes the audio thread apply
        configurations nobody will hear. So each side owns one buffer, `published` holds the third, and a
        publish is one exchange. The three indices are always a permutation of 0, 1, 2, so neither side can
        ever touch the buffer the other holds.

        The slot index and the "this one is new" bit live in the **same** atomic. Splitting them over two -
        an index and a flag - leaves a window in which a publish lands between the reader's two operations,
        and the reader then applies a configuration it has already seen. One word, one exchange, no window. */
    static constexpr int slotMask = 0x3;
    static constexpr int freshBit = 0x4;

    Config configs[3] {};
    std::atomic<int> published { 1 };

    int writeSlot = 0;      ///< message thread only
    int readSlot = 2;       ///< audio thread only

    /** The Amount of the last block, so a chain that enters mid-ride starts at the right values. */
    double lastAmount = 1.0;

    double preparedSampleRate = 44100.0;
    int preparedChannels = 2;
};

} // namespace shufflefx
