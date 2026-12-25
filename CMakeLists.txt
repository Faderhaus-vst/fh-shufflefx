cmake_minimum_required(VERSION 3.22)

project(ShuffleFX VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------------------------------------
# Dependencies (pinned, see DESIGN.md 2 and docs/DECISIONS.md D-29.8 / D-29.9)
# ---------------------------------------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)

FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.16.0
    GIT_SHALLOW    TRUE)

FetchContent_MakeAvailable(JUCE Catch2)

# ---------------------------------------------------------------------------------------------------------
# Sources shared by the plugin and the test executable
# ---------------------------------------------------------------------------------------------------------
# Core: pure logic, needs nothing but juce_core. The command line tools link only this, so a generator
# change can never drag an audio dependency into them.
# Source files are UTF-8, and nine lines of GUI code depend on it - "ALLE LÖSEN", "LÄNGE", "Höhe"
# (D-129). MSVC reads source in the system codepage unless told otherwise, so on a German Windows those
# bytes would become "ALLE LÃ–SEN" at *compile* time - before `theme::utf8` has any say, since that helper
# fixes the way a string is read into a juce::String and not the way the compiler read the file (D-23).
#
# Clang and GCC assume UTF-8 already, so this costs nothing anywhere else. `tests/EncodingTests.cpp`
# is what notices if it ever goes missing.
function(shufflefx_source_encoding target)
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endfunction()

set(SHUFFLEFX_CORE_SOURCES
    src/core/ChainState.h
    src/core/Distributions.h
    src/core/Hash.h
    src/core/Prng.h
    src/core/Recipe.h
    src/core/Recipe.cpp
    src/core/Colour.h
    src/core/Colour.cpp
    src/core/Variety.h
    src/core/Variety.cpp
    src/core/RecipeGenerator.h
    src/core/RecipeGenerator.cpp
    src/core/Seed.h
    src/core/Seed.cpp
    src/core/SeedDelta.h
    src/core/SeedDelta.cpp
    src/core/Overrides.h
    src/core/OverrideRules.h
    src/core/OverrideRules.cpp
    src/core/UndoHistory.h
    src/core/UndoHistory.cpp
    src/persist/Favorites.h
    src/persist/Favorites.cpp
    src/persist/History.h
    src/persist/History.cpp
    src/persist/StateChunk.h
    src/persist/StateChunk.cpp
    src/persist/Preset.h
    src/persist/Preset.cpp)

# DSP: needs the audio modules, so only the plugin and the test runner get it.
set(SHUFFLEFX_DSP_SOURCES
    src/gui/Theme.h
    src/gui/Theme.cpp
    src/gui/Paint.h
    src/gui/Paint.cpp
    src/gui/ModuleModel.h
    src/gui/ModuleModel.cpp
    src/gui/ReelMotion.h
    src/gui/ReelMotion.cpp
    src/gui/MachineArt.h
    src/gui/MachineArt.cpp
    src/gui/SlotMachine.h
    src/gui/SlotMachine.cpp
    src/gui/ModulePanel.h
    src/gui/ModulePanel.cpp
    src/gui/SeedMenu.h
    src/gui/SeedMenu.cpp
    src/gui/AddModuleMenu.h
    src/gui/AddModuleMenu.cpp
    src/i18n/PbI18n.h
    src/i18n/PbI18n.cpp
    src/i18n/Strings.cpp
    src/dsp/ScopeTap.h
    src/dsp/Clock.h
    src/dsp/Clock.cpp
    src/dsp/IEffectModule.h
    src/dsp/RecipeApplier.h
    src/dsp/RecipeApplier.cpp
    src/dsp/Shapes.h
    src/dsp/pitch/PitchShifter.h
    src/dsp/pitch/PitchShifter.cpp
    src/dsp/delay/DelayModule.h
    src/dsp/delay/DelayModule.cpp
    src/dsp/filter/FilterModule.h
    src/dsp/filter/FilterModule.cpp
    src/dsp/glue/GlueModule.h
    src/dsp/glue/GlueModule.cpp
    src/dsp/reverb/ReverbModule.h
    src/dsp/reverb/ReverbModule.cpp
    src/dsp/noise/NoiseModule.h
    src/dsp/noise/NoiseModule.cpp
    src/dsp/distortion/DistortionModule.h
    src/dsp/distortion/DistortionModule.cpp
    src/dsp/modulation/ModulationModule.h
    src/dsp/modulation/ModulationModule.cpp
    src/dsp/character/CharacterModule.h
    src/dsp/character/CharacterModule.cpp
    src/dsp/space/SpaceModule.h
    src/dsp/space/SpaceModule.cpp
    src/dsp/gate/GateModule.h
    src/dsp/gate/GateModule.cpp
    src/dsp/time/TimeModule.h
    src/dsp/time/TimeModule.cpp
    src/dsp/ModuleChain.h
    src/dsp/ModuleChain.cpp
    src/dsp/TailManager.h
    src/dsp/TailManager.cpp
    src/dsp/Analyzer.h
    src/dsp/Analyzer.cpp
    src/dsp/colour/ColourDsp.h
    src/dsp/colour/ColourStage.h
    src/dsp/colour/ColourStage.cpp
    src/dsp/colour/ColourModule.h
    src/dsp/colour/ColourModule.cpp
    src/dsp/ShuffleEngine.h
    src/dsp/ShuffleEngine.cpp
    src/dsp/QualityCheck.h
    src/dsp/NextShuffle.h
    src/dsp/NextShuffle.cpp
    src/dsp/QualityCheck.cpp)

set(SHUFFLEFX_SHARED_SOURCES ${SHUFFLEFX_CORE_SOURCES} ${SHUFFLEFX_DSP_SOURCES})

# Golden reference files are read by the tests and written by the generator tool.
set(SHUFFLEFX_GOLDEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/golden")
set(SHUFFLEFX_SCREENSHOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/docs/screenshots")

set(SHUFFLEFX_COMMON_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_VST3_CAN_REPLACE_VST2=0)

# ---------------------------------------------------------------------------------------------------------
# Fonts, compiled in (D-23)
#
# The mockup asks for Helvetica Neue and Courier New. Neither is on every machine, and a face that falls
# back differently per system makes every comparison with the mockup a comparison of two unknowns. Both
# faces are OFL, both are in assets/fonts next to their licence text.
# ---------------------------------------------------------------------------------------------------------
juce_add_binary_data(ShuffleFXFonts
    HEADER_NAME ShuffleFXFonts.h
    NAMESPACE   fonts
    SOURCES
        assets/fonts/DSEG14Classic-Bold.ttf
        assets/fonts/BarlowCondensed-SemiBold.ttf
        assets/fonts/BarlowCondensed-Bold.ttf
        assets/fonts/BarlowCondensed-ExtraBold.ttf
        assets/fonts/JetBrainsMono-Regular.ttf
        assets/fonts/JetBrainsMono-Bold.ttf)

set_target_properties(ShuffleFXFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# The machine: rendered pictures of the cabinet, the lever, the keys and the symbols (D-145).
juce_add_binary_data(ShuffleFXMachine
    HEADER_NAME ShuffleFXMachine.h
    NAMESPACE   machine
    SOURCES
        assets/machine/cabinet.jpg
        assets/machine/reels1.jpg
        assets/machine/reels2.jpg
        assets/machine/reels3.jpg
        assets/machine/reels4.jpg
        assets/machine/reels5.jpg
        assets/machine/reels6.jpg
        assets/machine/reels7.jpg
        assets/machine/lever.jpg
        assets/machine/controls.png
        assets/machine/symbols.png
        assets/machine/bulb.png)

set_target_properties(ShuffleFXMachine PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# ---------------------------------------------------------------------------------------------------------
# Plugin: VST3 (primary) + Standalone (debugging)
# ---------------------------------------------------------------------------------------------------------
# Test build (Kit convention): name "FH ShuffleFX (test)" and the manufacturer code Pbts, so it is its own
# plugin next to the released one. Never installed anywhere by the build; the Kit's collect-vsts.ps1 copies it
# into Common Files\VST3\Faderhaus\Test.
#   cmake -S . -B build-test -A x64 -DPB_TEST_BUILD=ON
option(PB_TEST_BUILD "Test build: name with (test), own plugin id" OFF)

# A second test build beside the first, to compare two states in the host: its own name and its own id.
#   -DPB_TEST_VARIANT=Slot   ->   "FH ShuffleFX Slot (test)"
set(PB_TEST_VARIANT "" CACHE STRING "Extra word in the name of a test build, with its own plugin id")

set(shufflefx_plugin_code Shfx)
set(shufflefx_product "FH ShuffleFX")
set(shufflefx_plugin_name "FH ShuffleFX")
set(shufflefx_manufacturer_code Mipe)

if(PB_TEST_BUILD)
    set(shufflefx_product "FH ShuffleFX (test)")
    set(shufflefx_plugin_name "FH ShuffleFX (test)")
    set(shufflefx_manufacturer_code Pbts)

    if(PB_TEST_VARIANT)
        set(shufflefx_product "FH ShuffleFX ${PB_TEST_VARIANT} (test)")
        set(shufflefx_plugin_name "${shufflefx_product}")
        set(shufflefx_plugin_code Shf2)
    endif()
endif()

juce_add_plugin(ShuffleFX
    PRODUCT_NAME                "${shufflefx_product}"
    PLUGIN_NAME                 "${shufflefx_plugin_name}"
    COMPANY_NAME                "Faderhaus"
    PLUGIN_MANUFACTURER_CODE    ${shufflefx_manufacturer_code}
    PLUGIN_CODE                 ${shufflefx_plugin_code}
    FORMATS                     VST3 Standalone
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    ICON_BIG                    "${CMAKE_CURRENT_SOURCE_DIR}/assets/logo.svg"
    VST3_CATEGORIES             Fx)

target_sources(ShuffleFX PRIVATE
    src/PluginProcessor.h
    src/PluginProcessor.cpp
    src/PluginEditor.h
    src/PluginEditor.cpp
    src/gui/Theme.h
    ${SHUFFLEFX_SHARED_SOURCES})

target_include_directories(ShuffleFX PRIVATE src)

target_compile_definitions(ShuffleFX PUBLIC ${SHUFFLEFX_COMMON_DEFINITIONS})

target_link_libraries(ShuffleFX
    PRIVATE
        ShuffleFXFonts
        ShuffleFXMachine
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

shufflefx_source_encoding(ShuffleFX)

# ---------------------------------------------------------------------------------------------------------
# Tests (Catch2 v3, registered with ctest)
# ---------------------------------------------------------------------------------------------------------
enable_testing()

juce_add_console_app(ShuffleFX_tests PRODUCT_NAME "ShuffleFX Tests")

target_sources(ShuffleFX_tests PRIVATE
    tests/ClockTests.cpp
    tests/ColourTests.cpp
    tests/ChainHoldTests.cpp
    tests/ReelCountTests.cpp
    tests/ShuffleQualityTests.cpp
    tests/NextShuffleTests.cpp
    tests/DistributionTests.cpp
    tests/EncodingTests.cpp
    tests/ModuleChainTests.cpp
    tests/ParameterEffectTests.cpp
    tests/AnalyzerTests.cpp
    tests/TimeTests.cpp
    tests/UndoHistoryTests.cpp
    tests/OrderLockTests.cpp
    tests/OverrideRulesTests.cpp
    tests/OverrideWiringTests.cpp
    tests/MachineGuiTests.cpp
    tests/LockAndAddTests.cpp
    tests/LanguageTests.cpp
    tests/AddedModuleTests.cpp
    tests/AutogainTargetMotionTests.cpp
    tests/TailManagerTests.cpp
    tests/DelayTests.cpp
    tests/FavoritesTests.cpp
    tests/FilterTests.cpp
    tests/AutogainStatisticsTests.cpp
    tests/GlueTests.cpp
    tests/ReverbTests.cpp
    tests/PitchTests.cpp
    tests/RecipeApplierTests.cpp
    tests/HashTests.cpp
    tests/RecipeGoldenTests.cpp
    tests/SeedDeltaTests.cpp
    tests/SeedHistoryTests.cpp
    tests/SeedTests.cpp
    tests/StateChunkTests.cpp
    tests/GateTests.cpp
    tests/GlueTransparencyTests.cpp
    tests/SpaceTests.cpp
    tests/CharacterTests.cpp
    tests/ModulationTests.cpp
    tests/DistortionTests.cpp
    tests/NoiseTests.cpp
    tests/LevelBisectionTests.cpp
    tests/ChainCostTests.cpp
    tests/ShaperCostTests.cpp
    tests/ShaperTests.cpp
    tests/RenderDeterminismTests.cpp
    ${SHUFFLEFX_SHARED_SOURCES})

target_include_directories(ShuffleFX_tests PRIVATE src)

target_compile_definitions(ShuffleFX_tests PRIVATE
    ${SHUFFLEFX_COMMON_DEFINITIONS}
    SHUFFLEFX_GOLDEN_DIR="${SHUFFLEFX_GOLDEN_DIR}"
    SHUFFLEFX_SCREENSHOT_DIR="${SHUFFLEFX_SCREENSHOT_DIR}"
    SHUFFLEFX_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src")

target_link_libraries(ShuffleFX_tests
    PRIVATE
        ShuffleFXFonts
        ShuffleFXMachine
        Catch2::Catch2WithMain
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_core
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

shufflefx_source_encoding(ShuffleFX_tests)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(ShuffleFX_tests)

# The Python reference implementation is a second, independently written implementation of the same
# contract. It is part of the test suite, not a one-off tool: when the two disagree, that is a finding
# (docs/DECISIONS.md D-09). Skipped with a warning where no interpreter is available.
find_package(Python3 COMPONENTS Interpreter QUIET)

if(Python3_Interpreter_FOUND)
    add_test(NAME reference-cross-check
             COMMAND ${Python3_EXECUTABLE}
                     "${CMAKE_CURRENT_SOURCE_DIR}/tools/reference/check_golden.py"
                     "${SHUFFLEFX_GOLDEN_DIR}")

    # The generator is mirrored too: every recipe is produced twice and compared field by field.
    add_test(NAME generator-cross-check
             COMMAND ${Python3_EXECUTABLE}
                     "${CMAKE_CURRENT_SOURCE_DIR}/tools/reference/check_generator.py"
                     "$<TARGET_FILE:ShuffleFX_tools>"
                     2000)
else()
    message(WARNING "No Python 3 interpreter found: the reference cross-check will not run.")
endif()

# ---------------------------------------------------------------------------------------------------------
# Golden file generator. Run it deliberately, never as part of the build: the committed files are the
# reference the tests check against (docs/DECISIONS.md D-09).
# ---------------------------------------------------------------------------------------------------------
juce_add_console_app(ShuffleFX_golden PRODUCT_NAME "ShuffleFX Golden")

target_sources(ShuffleFX_golden PRIVATE
    tools/golden_gen.cpp
    ${SHUFFLEFX_CORE_SOURCES})

target_include_directories(ShuffleFX_golden PRIVATE src)

target_compile_definitions(ShuffleFX_golden PRIVATE ${SHUFFLEFX_COMMON_DEFINITIONS})

juce_add_console_app(ShuffleFX_tools PRODUCT_NAME "ShuffleFX Tools")

target_sources(ShuffleFX_tools PRIVATE
    tools/recipe_tool.cpp
    ${SHUFFLEFX_CORE_SOURCES})

target_include_directories(ShuffleFX_tools PRIVATE src)

target_compile_definitions(ShuffleFX_tools PRIVATE ${SHUFFLEFX_COMMON_DEFINITIONS})

target_link_libraries(ShuffleFX_tools
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

shufflefx_source_encoding(ShuffleFX_tools)

target_link_libraries(ShuffleFX_golden
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

shufflefx_source_encoding(ShuffleFX_golden)

# ---------------------------------------------------------------------------------------------------------
# Translations (D-136): the Kit check "no missing translation", as a copy (tools/PbI18nTest.cpp). It reads
# the dictionary and walks src/: every key that is used exists, every entry has both languages, and no
# German text is left in a literal. Part of ctest.
# ---------------------------------------------------------------------------------------------------------
juce_add_console_app(ShuffleFX_i18n PRODUCT_NAME "ShuffleFX I18n")

target_sources(ShuffleFX_i18n PRIVATE
    tools/PbI18nTest.cpp
    src/i18n/PbI18n.h
    src/i18n/PbI18n.cpp
    src/i18n/Strings.cpp)

target_include_directories(ShuffleFX_i18n PRIVATE src src/i18n)

target_compile_definitions(ShuffleFX_i18n PRIVATE
    ${SHUFFLEFX_COMMON_DEFINITIONS}
    PB_I18N_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/src"
    PB_I18N_STRINGS_FILES="${CMAKE_CURRENT_SOURCE_DIR}/src/i18n/Strings.cpp|${CMAKE_CURRENT_SOURCE_DIR}/src/i18n/PbI18n.cpp|${CMAKE_CURRENT_SOURCE_DIR}/src/i18n/PbI18n.h")

target_link_libraries(ShuffleFX_i18n
    PRIVATE
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags)

shufflefx_source_encoding(ShuffleFX_i18n)

add_test(NAME translations COMMAND ShuffleFX_i18n)

# ---------------------------------------------------------------------------------------------------------
# Pictures of the editor (docs/screenshots). Links the plugin's own code, so what it shows is the plugin. Not
# part of `all`. Its seed history and favourites are files of its own, not those of the machine it runs on.
# ---------------------------------------------------------------------------------------------------------
add_executable(ShuffleFX_screenshots EXCLUDE_FROM_ALL tools/screenshots.cpp)

target_include_directories(ShuffleFX_screenshots PRIVATE src $<TARGET_PROPERTY:ShuffleFX,INCLUDE_DIRECTORIES>)

target_compile_definitions(ShuffleFX_screenshots PRIVATE $<TARGET_PROPERTY:ShuffleFX,COMPILE_DEFINITIONS>)

target_compile_features(ShuffleFX_screenshots PRIVATE cxx_std_20)

target_link_libraries(ShuffleFX_screenshots PRIVATE ShuffleFX)

shufflefx_source_encoding(ShuffleFX_screenshots)

# ---------------------------------------------------------------------------------------------------------
# Tests of the processor and the editor themselves. They need the plugin build, which the test executable above
# does not have. Same rule: files of their own, never the user's.
# ---------------------------------------------------------------------------------------------------------
add_executable(ShuffleFX_plugin_tests tests/plugin/ShuffleTests.cpp)

target_include_directories(ShuffleFX_plugin_tests PRIVATE src $<TARGET_PROPERTY:ShuffleFX,INCLUDE_DIRECTORIES>)

target_compile_definitions(ShuffleFX_plugin_tests PRIVATE $<TARGET_PROPERTY:ShuffleFX,COMPILE_DEFINITIONS>)

target_compile_features(ShuffleFX_plugin_tests PRIVATE cxx_std_20)

target_link_libraries(ShuffleFX_plugin_tests PRIVATE ShuffleFX Catch2::Catch2)

shufflefx_source_encoding(ShuffleFX_plugin_tests)

catch_discover_tests(ShuffleFX_plugin_tests)
