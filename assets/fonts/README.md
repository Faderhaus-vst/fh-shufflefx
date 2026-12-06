# Fonts

All faces are compiled into the binary (D-23, D-133). A face that falls back differently per system turns
every comparison with the design into a comparison of two unknowns.

| File | Used for | Source | Licence |
|---|---|---|---|
| `BarlowCondensed-SemiBold.ttf`, `-Bold.ttf`, `-ExtraBold.ttf` | names, labels, keys (`theme::condensedFont`) | [google/fonts](https://github.com/google/fonts), `ofl/barlowcondensed` | OFL 1.1, `BarlowCondensed-OFL.txt` |
| `JetBrainsMono-Regular.ttf`, `JetBrainsMono-Bold.ttf` | seed, values, tags, footer (`theme::monoFont`) | [JetBrains/JetBrainsMono](https://github.com/JetBrains/JetBrainsMono) | OFL 1.1, `JetBrainsMono-OFL.txt` |
| `Archivo-Regular.ttf` | short descriptions in the add menu (`theme::sansFont`) | [Omnibus-Type/Archivo](https://github.com/Omnibus-Type/Archivo), `fonts/ttf` | OFL 1.1, `Archivo-OFL.txt` |

**Static instances, not variable fonts.** Pulling a named instance out of a variable font is not something JUCE
does reliably; every file here says exactly which weight it is.

The OFL allows embedding and redistribution as long as the licence text travels with the font and the font is
not sold on its own. The licence files are in this directory, next to the fonts they belong to.
