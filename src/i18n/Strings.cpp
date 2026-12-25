// The dictionary of ShuffleFX: { key, English, German } (Kit convention, I18N.md).
//
// English is the default; German comes from the setting all Faderhaus plugins share
// (%APPDATA%\Faderhaus\settings.json, "pluginLanguage"; the file of the old brand folder is read until it exists). Only what the user reads is here. Parameter ids,
// seed strings, preset files and the keys the overrides are stored under ("Type", "slot0.mode") are
// not text and never go through this table - that is what keeps projects and presets loading (D-136).
//
// Terms that are the same in both languages (SHUFFLE, SEED, LOCK, BYPASS, MIX ...) stay literals in the code.

#include "i18n/PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // The machine
        { "machine.chain",        "CHAIN",                         "KETTE" },
        { "machine.ofEight",      "OF 8",                          "VON 8" },
        { "machine.held",         "HELD",                          "GEHALTEN" },
        { "machine.heldTag",      "HELD",                          "GEHALTEN" },
        { "machine.muted",        "MUTED",                         "STUMM" },
        { "machine.edited",       "EDITED",                        "GEÄNDERT" },
        { "machine.releaseAll",   "RELEASE ALL",                   "ALLE LÖSEN" },
        { "machine.latency",      "LATENCY {0} ms",                "LATENZ {0} ms" },
        { "machine.notConnected", "NOT CONNECTED",                 "NICHT VERBUNDEN" },
        { "machine.alwaysLast",   "ALWAYS LAST",                   "IMMER ZULETZT" },
        { "machine.add",          "ADD MODULE",                    "NEUES MODUL" },
        { "machine.full",         "FULL",                          "VOLL" },
        { "machine.restore",      "RESTORE",                       "ZURÜCK" },

        // What a part does, shown when the mouse rests on it
        { "tip.undo",             "Undo",                          "Rückgängig" },
        { "tip.redo",             "Redo",                          "Wiederholen" },
        { "tip.reel",             "Click opens the module, dragging sideways moves it",
                                  "Klick öffnet das Modul, seitlich ziehen verschiebt es" },
        { "tip.hold",             "Keeps this reel through every spin",
                                  "Diese Walze bleibt bei jedem Dreh stehen" },
        { "tip.reroll",           "Spin this reel only",           "Nur diese Walze drehen" },
        { "tip.remove",           "Remove this reel",              "Diese Walze entfernen" },
        { "tip.glue",             "Bypass Glue. Its strength is WIDTH on the console.",
                                  "Glue umgehen. Die Stärke regelt WIDTH auf der Konsole." },
        { "tip.add",              "One more reel",                 "Eine Walze mehr" },
        { "tip.lever",            "Pull the lever: all reels spin", "Hebel ziehen: alle Walzen drehen" },
        { "tip.instant",          "On: the lever spins short. Off: the long spin.",
                                  "An: der Hebel dreht kurz. Aus: der lange Dreh." },
        { "tip.mode",             "The style of the next spin",    "Der Stil des nächsten Drehs" },

        // An open module
        { "panel.spin",           "SPIN",                          "DREHEN" },
        { "panel.close",          "CLOSE",                         "SCHLIESSEN" },
        { "panel.steps",          "16 STEPS · CLICK SETS POSITION", "16 STEPS · KLICK SETZT POSITION" },

        // Seeds menu
        { "seed.enter",        "ENTER OR PASTE A SEED",            "SEED EINGEBEN ODER EINFÜGEN" },
        { "seed.invalid",      "INVALID",                          "UNGÜLTIG" },
        { "seed.load",         "LOAD",                             "LADEN" },
        { "seed.save",         "SAVE",                             "SPEICHERN" },
        { "seed.copy",         "COPY SEED",                        "SEED KOPIEREN" },
        { "seed.copied",       "COPIED",                           "KOPIERT" },
        { "seed.history",      "HISTORY {0}/{1}",                  "VERLAUF {0}/{1}" },
        { "seed.favorites",    "FAVORITES {0}",                    "FAVORITEN {0}" },
        { "seed.noHistory",    "No history yet.",                  "Noch kein Verlauf." },
        { "seed.noFavorites",  "No favorites yet. Set the star on a seed.",
                               "Noch keine Favoriten. Stern an einem Seed setzen." },
        { "preset.export",     "Export preset",                    "Preset exportieren" },
        { "preset.import",     "Import preset",                    "Preset importieren" },

        // Add-module menu
        { "add.title",         "ADD MODULE AS REEL {0}",           "MODUL ALS WALZE {0} EINSETZEN" },
        { "add.random",        "RANDOM",                           "ZUFALL" },
        { "add.inChain",       "ON THE MACHINE",                   "SCHON DABEI" },

        // Fields of Time
        { "rack.mode",         "MODE",                             "MODUS" },
        { "rack.length",       "LENGTH",                           "LÄNGE" },

        // Module states and descriptions
        { "module.alwaysOn",   "always on",                        "immer an" },
        { "module.off",        "off",                              "aus" },
        { "desc.gate",         "Rhythmic gating",                  "Rhythmisches Gating" },
        { "desc.filter",       "Tempo-synced filter",              "Taktsynchroner Filter" },
        { "desc.character",    "Tape, tube, soft clip",            "Tape, Röhre, Soft Clip" },
        { "desc.noise",        "Crackle and hiss",                 "Knistern und Rauschen" },
        { "desc.space",        "Auto-pan and width",               "Auto-Pan und Breite" },
        { "desc.delay",        "Tempo-synced echo",                "Taktsynchrones Echo" },
        { "desc.reverb",       "Room, plate, hall",                "Raum, Plate, Hall" },
        { "desc.pitch",        "Semitone shift",                   "Halbtonversatz" },

        // Shapes
        { "shape.rampDown",    "RAMP DOWN",                        "RAMPE AB" },
        { "shape.rampUp",      "RAMP UP",                          "RAMPE AUF" },
        { "shape.pulse",       "PULSE",                            "PULS" },
        { "shape.sine",        "SINE",                             "SINUS" },
        { "shape.stairs",      "STAIRS",                           "TREPPE" },
        { "shape.double",      "DOUBLE",                           "DOPPEL" },

        // Values the core names in English and the panel shows
        { "1 bar",             "1 bar",                            "1 Takt" },
        { "2 bars",            "2 bars",                           "2 Takte" },
        { "4 bars",            "4 bars",                           "4 Takte" },
        { "off",               "off",                              "aus" },
        { "on",                "on",                               "an" },
    };

    return table;
}
