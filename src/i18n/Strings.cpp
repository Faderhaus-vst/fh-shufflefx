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
        // Header
        { "header.subtitle",   "EFFECT RACK",                      "EFFEKT-RACK" },
        { "header.unlockAll",  "UNLOCK ALL",                       "ALLE LÖSEN" },

        // Footer
        { "footer.chain",        "CHAIN",                          "KETTE" },
        { "footer.latency",      "LATENCY {0} SMP · {1} ms",       "LATENZ {0} SMP · {1} ms" },
        { "footer.notConnected", "NOT CONNECTED",                  "NICHT VERBUNDEN" },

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

        // Add-module menu and the free slot
        { "add.title",         "ADD MODULE",                       "MODUL EINSETZEN" },
        { "add.full",          "RACK FULL",                        "RACK VOLL" },
        { "add.slotOf",        "SLOT {0} OF {1}",                  "SLOT {0} VON {1}" },
        { "add.slotFree",      "SLOT {0} FREE",                    "SLOT {0} FREI" },
        { "add.inChain",       "IN CHAIN",                         "IN KETTE" },
        { "add.hint",          "A new module goes in before GLUE and is rolled.",
                               "Neues Modul wird vor GLUE eingesetzt und gewürfelt." },

        // Rack
        { "rack.open",         "OPEN",                             "ÖFFNEN" },
        { "rack.muted",        "MUTED",                            "STUMM" },
        { "rack.locked",       "LOCKED",                           "GESPERRT" },
        { "rack.restore",      "RESTORE",                          "ZURÜCKHOLEN" },
        { "rack.removed",      "REMOVED · UNTIL THE NEXT SHUFFLE",
                               "ENTFERNT · BIS ZUM NÄCHSTEN SHUFFLE" },
        { "rack.steps",        "16 STEPS · CLICK SETS POSITION",   "16 STEPS · KLICK SETZT POSITION" },
        { "rack.slotLast",     "SLOT {0} · ALWAYS THE LAST LINK",  "SLOT {0} · IMMER LETZTES GLIED" },
        { "rack.slotClass",    "SLOT {0} · CLASS {1}",             "SLOT {0} · KLASSE {1}" },
        { "rack.glueFace",     "CONTROLLED BY WIDTH IN THE MASTER", "GESTEUERT MIT WIDTH IM MASTER" },
        { "rack.glueOpen",     "GLUE HAS NO ROLLED VALUES · IT IS CONTROLLED BY WIDTH IN THE MASTER",
                               "GLUE HAT KEINE GEWÜRFELTEN WERTE · ER WIRD ÜBER WIDTH IM MASTER GESTEUERT" },
        { "rack.mode",         "MODE",                             "MODUS" },
        { "rack.shape",        "SHAPE",                            "FORM" },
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

        // Module classes. The key is the name the core has always used (it is in dumps and decisions).
        { "Zeit",              "Time",                             "Zeit" },
        { "Dynamik",           "Dynamics",                         "Dynamik" },
        { "Ton",               "Tone",                             "Ton" },
        { "Dreck",             "Dirt",                             "Dreck" },
        { "Textur",            "Texture",                          "Textur" },
        { "Höhe",              "Pitch",                            "Höhe" },
        { "Farbe",             "Colour",                           "Farbe" },

        // Values the core names in English and the panel shows
        { "1 bar",             "1 bar",                            "1 Takt" },
        { "2 bars",            "2 bars",                           "2 Takte" },
        { "4 bars",            "4 bars",                           "4 Takte" },
        { "off",               "off",                              "aus" },
        { "on",                "on",                               "an" },
    };

    return table;
}
