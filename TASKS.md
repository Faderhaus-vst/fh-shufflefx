# TASKS.md — Arbeitsplan

Phasen werden in Reihenfolge abgearbeitet. Jede Phase endet mit einem lauffähigen Zustand und einem
Commit. Abnahmekriterien sind verbindlich. Details zu jedem Punkt stehen in `DESIGN.md` (Abschnitt in
Klammern). Vor jedem DSP-Modul: Abschnitt in `docs/DSP_NOTES.md` (siehe `CLAUDE.md` 1.1).

Status: `[ ]` offen · `[~]` in Arbeit · `[x]` fertig · `[–]` entfällt (mit Begründung)

**Zu jeder Phasenabnahme gehört zusätzlich der volle Pegellauf**, unabhängig davon, ob die Phase Pegel
berührt hat (CLAUDE.md 1.3):

```bash
./build-release/ShuffleFX_tests_artefacts/Release/ShuffleFX_tests "[statistics-full]"
```

Er ist per `[.]` vor `ctest` versteckt, damit er nicht in jedem Durchlauf zwölf Sekunden kostet — und
genau deshalb muss die Abnahme ihn erzwingen, sonst läuft er irgendwann nie mehr.

---

## Phase 0 — Vorbereitung

- [x] Repo-Struktur nach `CLAUDE.md` 3 anlegen, `docs/DECISIONS.md` und `docs/DSP_NOTES.md` mit Kopf.
- [x] `DESIGN.md` einmal komplett lesen und in `docs/DECISIONS.md` alles notieren, was unklar oder
      widersprüchlich erscheint. Nicht raten.
- [x] Recherche-Runde zu den **Referenz-Plugins**: Slot-Effekt (Time-Slots, Volume-Envelopes, Smoothing)
      und Shaper-Rack (Shape-Editor, Rate/Sync, Multiband). Ergebnis als erster Abschnitt in
      `docs/DSP_NOTES.md`: Was machen sie, welches Verhalten übernehmen wir, welches bewusst nicht.

**Abnahme:** Struktur steht, Notizen vorhanden, Fragen gesammelt.

---

## Phase 1 — Gerüst

- [x] CMake + JUCE 8 (FetchContent, Version gepinnt), Targets: VST3 + Standalone + Tests.
- [x] `PluginProcessor` mit Stereo-I/O, `prepareToPlay`, leerem `processBlock` (Pass-through),
      `getLatencySamples()` = 0 (vorläufig).
- [x] `PluginEditor` mit fester Größe 960 × 626 (D-22) und Platzhalter-Text.
- [x] `StateChunk`: JSON-Serialisierung des `ChainState` (10.1, 13). Roundtrip-Test.
- [x] `tools/install.sh`, im Host laden, Pass-through hörbar.
- [x] `pluginval` Level 5 grün (macOS, v1.0.4).
- [–] ~~Windows-Build und FL-Test beim Nutzer~~ — **entfällt**, Windows ist kein Ziel mehr (D-01,
      aufgelöst 2026-09-12). `tools/install.bat` und `tools/run_pluginval.bat` bleiben im Repo, sind aber
      nicht mehr der Weg.

**Abnahme:** Plugin lädt im Host, Audio geht durch, State-Roundtrip-Test grün, pluginval grün.

---

## Phase 2 — Seed-Engine (ohne Audio)

- [x] `core/Hash.h`: `splitmix64`, `fnv1a64`, `subSeed()` (4.2). Unit-Tests mit festen Erwartungswerten.
- [x] `core/Prng.h`: PCG32 (XSH-RR), deterministisch, unverzerrter `nextBelow`, Tests.
- [x] `core/Seed.h`: Base32 encode/decode, Versions-Präfix, Modus-Bits, Validierung (4.1). Tests inkl.
      Groß/Klein, fehlende Bindestriche, ungültige Zeichen.
- [x] **Mini-Golden-Datei** `tests/golden/hashes_v1.json`: 50 feste Eingaben für splitmix64, fnv1a64,
      subSeed und PRNG plus Seed-String-Codec, mit Test. Vorgezogen vor den Generator, damit eine
      Compiler-Abweichung an Hashwerten sichtbar wird und nicht an fertigen Recipes.
- [–] ~~**Windows-Lauf der Mini-Golden-Datei durch den Nutzer.**~~ — **entfällt**. Es gibt keinen zweiten
      Compiler mehr, gegen den zu prüfen wäre; D-09 ist von blockierend auf Vorsichtsmaßnahme herabgestuft.
      Den Vertrag hält weiter der Python-Spiegel, der unabhängig von Compiler und Plattform ist.
- [x] **Durchsicht von DESIGN.md auf Fehler der Art D-32.** Ergebnis: D-34 bis D-46 in `docs/DECISIONS.md`,
      dreizehn Punkte, davon acht blockierend für den Generator. Warten auf Antwort.
- [x] **Python-Zweitimplementierung** als Testinfrastruktur (`tools/reference/`), als ctest-Test
      `reference-cross-check` eingebunden, wächst mit dem Generator mit.
- [x] `core/Recipe.h`: POD-Struktur für alle Module und ihre Parameter (5.2), Reihenfolge, Swing, Flags.
- [x] `core/RecipeGenerator`:
  - [x] Verteilungen: `uniform`, `centred`, `lowBiased`, `highBiased`, gewichtete Auswahl und gewichtete
        Reihenfolge, alles quantisiert und integer-basiert (D-34). Eigene Golden-Datei
        `tests/golden/distributions_v1.json`.
  - [x] Modul-Auswahl mit Budget, Klassen, Max-Module, Modi (7.1–7.3).
  - [x] Parameter-Würfeln pro Modul nach Ranges-Tabelle (5.2), feste Reihenfolge (4.3).
  - [x] Shape-Bibliothek als Daten (6).
  - [x] Rate-Gewichte und -Verwandtschaft (7.5).
  - [x] Ausschlüsse/Kopplungen (7.4), Kontrast-Regel (7.6), Wahrnehmungs-Dämpfung (7.7).
  - [x] Kettenreihenfolge inkl. Locks, Glue-letzter, Time-vor-Raum (8).
- [x] Amount-Neutralwerte als Tabelle im Code (9.1) und Funktion `applyAmount(recipe, amount)`.
- [x] **Golden-Seed-Test**: 200 Seeds → `tests/golden/recipes_v1.json`. Tool zum Neu-Erzeugen in `tools/`.
- [x] **Regel-Tests** über 10 000 Seeds pro Modus (14): Limits, Klassen, Budget, Glue, Kontrast.
- [x] Kleines CLI-Tool `tools/recipe_dump <seed>` gibt das Recipe lesbar aus.

**Abnahme:** Alle Tests grün. `recipe_dump V1-K7M3-QXE` liefert immer denselben Output.
Stichprobe von 20 Recipes von Hand gelesen: klingt das nach etwas, das ein Mensch einstellen würde?
Wenn nicht, Gewichte anpassen **vor** dem Einfrieren der Golden-Datei.

---

## Phase 3 — Chain-Infrastruktur + erste vier Module

Ziel: erster hörbarer Shuffle. Reihenfolge einhalten, jedes Modul mit DSP_NOTES-Abschnitt zuerst.

- [x] `dsp/Clock`: Bar-Clock aus `AudioPlayHead`, Fallback-Clock, Swing, `ClockInfo` pro Block (11.3).
- [x] `dsp/IEffectModule`, `dsp/ModuleChain`: Reihenfolge, Bypass, per-Modul Dry/Wet außen (5.1),
      globaler Dry-Pfad mit Latenzkompensation (9.4), Global Mix, In/Out Gain.
- [x] Parameter-Glättung 20 ms für alle Modulwerte.
- [x] Recipe → Modul-Parameter-Mapping (`RecipeApplier`), Übergabe an den Audio-Thread über eine
      lock-freie FIFO in `dsp/ShuffleEngine` (11.5).
Reihenfolge geändert: **Filter → Delay → Glue → Reverb.** Glue legt mit Autogain und Limiter die
Pegelstruktur fest, und die soll stehen, bevor der Reverb dazukommt — sonst wird der Autogain gegen eine
Kette gemessen, die sich gleich wieder ändert.

- [x] **Filter** (SVF/TPT, LP/HP/BP, Cutoff-Modulation über Shape) — DSP_NOTES zuerst. Shape-Bibliothek
      (D-63) und `RecipeApplier` gehören dazu.
- [x] **Delay** (Lagrange-interpolierte Delayline, tempo-synced, Feedback-Filter, Ping-Pong). Dazu
      DC-Blocker (D-67), Zeitglättung mit 15-%-Grenze (D-66), Puffer 4 s (D-68).
- [x] **Glue** (Width M/S, Autogain RMS-Vergleich, Soft-Limiter mit 1 ms Lookahead). Reihenfolge Width →
      Autogain → Limiter (D-69). Autogain-Grenzstatistik gemessen und danach dreimal verbessert: K-Gewichtung
      nach BS.1770 brachte nichts (D-70), die Ursache ist der Bandpass (D-73), der Bandpass-Blend drückt die
      Sättigung von 10 % auf 7.5 % — das Kriterium von 5 % ist damit **noch nicht erreicht** (D-75, offen).
      Nach Gate und Time erneut messen.
- [x] **Reverb.** Zwei Anläufe Dattorro gescheitert, Notlösung als Schroeder-Moorer mit sechs Allpässen.
      Alle drei Kriterien erfüllt, Grenze an gaußschem Rauschen geeicht (D-71). Hörtest steht aus.
- [x] `getLatencySamples()` = Limiter-Lookahead, konstant. Oversampler-Anteil kommt in Phase 5.
- [x] Shuffle-Button provisorisch in der GUI (ein Button, ein Label mit Seed) → hörbar. Nächster Seed aus dem aktuellen abgeleitet (D-76).
- [x] **Render-Determinismus-Test** (14): Offline-Render, Block 64 vs. 4096 **und 100 vs. 333**, Hash
      identisch. Fand beim ersten Lauf drei echte Abhängigkeiten von der Blockgröße (D-77).

- [x] Kette im Prozessor: `dsp/ShuffleEngine` hält Clock, Module und Kette, der Prozessor hält Seed und
      Projekt-State. Zehn Seeds für den Hörtest in `docs/LISTENING_SEEDS.md`.

**Abnahme:** Shuffle in FL erzeugt hörbar unterschiedliche, brauchbare Filter/Delay/Reverb-Kombis.
Gleicher Seed klingt beim zweiten Laden gleich. Render-Test grün. Autogain hält Pegel innerhalb ±1.5 dB (Kette ohne Gate, D-18).

Der Pegel ist gemessen: K-gewichtet hält der Autogain alle nicht gesättigten Rezepte innerhalb 1.5 dB,
ungewichtet fallen sieben Hochpass-Seeds heraus. Welches Maß gilt, ist offen (D-78).

Stand 2026-09-12: alles außer dem Hörurteil erledigt. Der Render-Test ist grün, die Kette ist im Plugin,
die CPU-Last liegt bei 0.78 % eines Kerns für vier Module. Offen bleibt der Hörtest;
der Screenshot der provisorischen Oberfläche fehlt aus Rechtegründen (siehe `docs/screenshots/README.md`).
Der Hörtest ist blind vorbereitet: zwölf nummerierte Seeds in `docs/LISTENING_SEEDS.md`, Auflösung in
`docs/LISTENING_SEEDS_KEY.md`.

---

## Phase 4 — GUI

Referenz: `docs/ui-mockup.html`. Erst Struktur, dann Optik.

- [x] **Fünf Performance-Parameter** als `AudioParameterFloat` (D-80), einzige Quelle der Wahrheit, aus dem
      State-Chunk entfernt, pro Block atomar gelesen und über 20 ms geglättet. Vorgezogen, weil die GUI
      ihre Regler daran hängt. State-Chunk-Schema auf Version 2.

- [x] `gui/Theme.h`: Farb-Tokens, Typo-Skala (9/10/11/12/15/30), Zeichenhelfer für Buttons, Knobs,
      Chevron, Kreuz, Schloss (12.6). **Keine Emojis/Unicode-Icons.** Die Lock-Marke ist eine gefüllte
      Scheibe bzw. ein Ring, kein Vorhängeschloss — bei 11 px trägt nur die Silhouette (12.3).
- [x] Layout-Gerüst: Kopfleiste, Bühne, Kette, Fußzeile (12.1).
- [–] `ChainBar`: Tabs in Recipe-Reihenfolge, Unterzeile, Wet-Balken, Lock, Entfernen, Plus-Button mit
      Liste der verfügbaren Module (12.3). **Nur die Kette, nicht alle zwölf** (D-124, 2026-09-16): zwölf
      Tabs für drei bis fünf aktive waren überwiegend Rauschen. Von Hand entfernte bleiben durchgestrichen
      stehen. **Umsortieren per Drag**: die zweite Stufe aus D-113,
      sie schlägt die Reihenfolgeregeln aus 8. Glue lässt sich nicht ziehen und nichts landet dahinter.
      Überlebt einen Shuffle, „Alle lösen" räumt sie mit auf (D-116).
      **Bypass-Punkt im Tab** (D-125, 2026-09-17): stummschalten ohne das Panel aufzuklappen, unten links,
      Ring statt Punkt und grauer Wet-Balken. Punkt und Panel-Knopf lesen einen Zustand.
- [–] `ModulePanel`: über die Bühne legen, Kopf mit Aktionen, Slider mit Randomizer-Range-Schattierung
      und Edit-Marker, Doppelklick-Reset, Shape-Vorschau (12.4). **Gebaut: Anzeige.** Kopf, Parameterraster
      für die neun Module mit Tabelle, Schattierung gegen `editRange` (D-114), Edit-Punkt und Override-Wert,
      Formvorschau über `shapes::evaluate`, Slider ziehen, Doppelklick-Reset, alle fünf Kopfaktionen.
      Time hat seine **Slot-Ansicht**: pro Slot Modus, Position, Länge, Every und Smooth, dazu die
      Geschwindigkeit nur bei Stutter (Accel) und TapeStop (Brake) — ein Feld, zwei Größen (DESIGN 12.4).
- [–] Overrides-Logik vollständig (10.2–10.5): Locks explizit/implizit, Add/Remove, Bypass, Re-roll mit
      `purpose`-Zähler, Unlock all, Verhalten beim Re-Shuffle. Tests dafür in `core/`. **Gebaut und
      verdrahtet**, „Unlock all" eingeschlossen. `overrides::applyTo` baut das Rezept,
      das die Engine bekommt; das gewürfelte bleibt unberührt, damit „gleicher Seed, gleiche Bytes" gilt.
- [x] **Shuffle-Button kennt den Sperrzustand** (D-100). Ein zweiter Shuffle während eines laufenden
      Crossfades wird bis zu 300 ms zurückgehalten. Das ist kurz, aber beim Doppelklick spürbar, und ein
      stilles Verschlucken fühlt sich wie ein hängender Knopf an. Die GUI muss den Zustand deshalb
      **kennen**, unabhängig davon, wie sie ihn zeigt: „Crossfade läuft" und „ein Rezept wartet". Die
      Engine hält beides heute nur im Audio-Thread — gebraucht wird ein `std::atomic`-Statuswort, das die
      GUI pollt (CLAUDE.md, Audio-Thread; `getTailManager()` ist Testzugriff und dafür nicht geeignet).
      **Ob** und wie die Rückmeldung aussieht, entscheidet der Nutzer im Hörtest; der Zustand wird
      trotzdem geführt. **Gebaut am 2026-09-14**: `ShuffleEngine::getCrossfadeStatus()` liest ein Atomic,
      das der Audio-Thread einmal pro Block schreibt; der Editor pollt es im selben Timer wie den Analyzer
      und reicht es an `HeaderBar::setShufflePending`. Die Anzeige „WARTET" ist gezeichnet und lässt sich
      zuschalten, ohne dass etwas Neues entsteht.
- [x] Undo/Redo-History über Seeds + Overrides (‹ ›). Ein Schritt ist ein ganzer `ChainState`, Seed und
      Overrides zusammen; pro Instanz, nur zur Laufzeit (D-25). Ein Zug am Slider ist ein Schritt, nicht
      einer pro Pixel.
- [x] `SeedMenu`: Seed-Feld mit Validierung, Copy, History (12.5). Favoriten erst Phase 7. Dazu die
      Kopfleiste, die es trägt (`HeaderBar`: Logo, Mode, Seed, Seeds, ‹ ›, Alle lösen, Shuffle) und die
      Fußzeile (`FooterBar`: Kettenlänge, Budget, gesperrt, Samplerate und Latenz).
- [x] `StageView` Stufe 1: Himmel, Sonne (= Global Mix, Drag), Gitter, Knobs, Nachtabsenkung (12.2).
      Waveform-Wände erst Stufe 2 (Phase 6). **Die Maus kam nach** (D-123, 2026-09-15): `StageControls`
      liegt über der Bühne und nimmt die Drücke, ohne etwas zu malen. Vertikal ziehen, Shift fein,
      Doppelklick auf Default, Rechtsklick ins Host-Menü; Sonne und großer Knob sind ein Bedienelement.
      Beschrieben in DESIGN 12.2a.
- [x] Schriften als BinaryData (D-23): **Archivo** für Sans, **JetBrains Mono** für Zahlen, beide OFL, beide
      mit Lizenztext in `assets/fonts`. Statische Schnitte, nicht der Variable Font — Google Fonts liefert
      Archivo nur noch variabel, und eine benannte Instanz daraus zu ziehen ist nichts, was JUCE verlässlich
      kann.
- [x] Amount-Ring auf Knobs (9.2) — im Panel ein dünner Streifen über der Spur statt eines Rings, weil die
      Modulparameter Slider sind. Er erklärt, warum ein Regler bei Amount unter 100 % nicht das tut, was er
      anzeigt. Abweichung in DESIGN 9.2 eingetragen.
- [x] Screenshot nach `docs/screenshots/`, Vergleich mit Mockup, Abweichungen notieren. `phase4-window.png`
      und `phase4-panel.png` zeigen das ganze Fenster. Abweichungen bisher: Zeiger und Wertbogen laufen über
      denselben Winkel (DESIGN 12.2), die kleinen Knobs tragen keinen Bogen. Offen bleibt der Hörtest.

**Abnahme:** Alle Interaktionen aus dem Mockup funktionieren mit echtem Audio. Panel auf/zu ohne
Flackern. Kein Override geht beim Re-Shuffle unerwartet verloren (Tests).

---

## Phase 5 — Restliche Module

Jeweils: DSP_NOTES-Abschnitt → Implementierung → Unit-Test (Impulsantwort, kein NaN, Bypass = Dry,
Reset leert) → Ranges aus DESIGN.md 5.2 anbinden → in FL hören → Golden-Datei prüfen (Generator ändert
sich nicht, nur Module kommen dazu — wenn doch, Version erhöhen).

Reihenfolge geändert (Nutzer, 2026-09-12): **Gate → Messung → Space, Character, Modulation → Distortion →
Noise → Messung.** Gate zuerst und sofort messen, weil es den Effektivwert per Definition senkt und D-70
ohne es geschlossen wurde; liegen fünf Module dazwischen, ist die Ursache nicht mehr zuzuordnen. Time
bleibt in Phase 6.

- [x] **Gate** (Volume-Shaper mit Shape-Tabelle, Smooth, Phase). Smooth war unterspezifiziert, jetzt
      zentrierter zirkulärer Mittelwert über die Tabelle (D-81).
- [x] **Autogain-Messung nach dem Gate.** Sättigung 4.5 % ohne Gate (unverändert), **56 % mit** — der
      Zuwachs ist vollständig dem Gate zuzuordnen und rechnerisch zu erwarten (D-82, offen).
- [x] **Space** (Pan-Shaper + M/S-Width). Mono-Eingang und Reihenfolge Width→Pan geprüft (D-83),
      Panning mit gleicher Leistung.
- [x] **Character** (Tape/Tube/SoftClip/Downsample-mild, Tilt-Tone). Kennlinien festgelegt (D-84),
      Anti-Aliasing nach D-46. **Ohne Wow/Flutter** — braucht Latenz, die DESIGN 9.4 ausschließt (D-85).
- [x] **Modulation** (Chorus/Phaser/Flanger). Stimmen- und Stufenzahl ins Recipe, Generator-Version 3
      (D-86). Chorus-Normierung offen (D-87).
- [x] **Distortion** (HardClip/Foldback/Waveshaper/Bitcrush/RingMod) mit `juce::dsp::Oversampling` 4×,
      Kennlinien festgelegt (D-89), Latenz 60 Samples und immer im Pfad. Zwei offene Befunde: D-90
      (−120 dBFS unerreichbar) und D-91 (Oversampler kostet 0.8 dB auf jedem Rezept).
- [x] **Noise** (Vinyl/TapeHiss/Pink/StaticBurst/Radio), Samples aus `hash(seed, module, sampleIndex, ch)`
      (4.4), Envelope-Follower, Pegelkopplung. Determinismus dreifach geprüft: Wiederholung, Blockgröße,
      Loop-Sprung. Ereignismodell festgelegt (D-92), Rechenzeit offen (D-93).
- [x] **Ereignismodell auf Blockrückschau** (D-93), **TailManager** mit 300-ms-Crossfade (D-100),
      **Limiter meldet seine Reduktion** an den Autogain (D-88).
- [x] **Vier tote Parameter repariert und ein Wirkungstest gebaut** (D-98): Noise Tone, Distortion Tone,
      Distortion Pre/Post. `tests/ParameterEffectTests.cpp` prüft über `paramTable`, dass jeder gewürfelte
      Parameter am Ausgang ankommt.
- [ ] **D-99: Reverb-Typprofile bauen.** Gemessen ist jetzt, dass Room, Plate und Hall bei gleichem Decay
      und Predelay **identisch** rendern (2.4e-05 relativer Unterschied, also Quantisierung). Der Typ ist
      heute ein reiner Bereichsumschalter, und D-19 stimmt so nicht. Der Test dafür steht als `[!mayfail]`
      und wird grün, wenn die Profile existieren. **Entscheidung des Nutzers ausstehend**: Typ ins Modul
      durchreichen und Koeffizienten umschalten, oder nur den Damping-Bereich typabhängig machen (billiger,
      deckt die Helligkeit, nicht die Dichte).
- [ ] Ausschluss-/Kopplungsregeln 7.4 und Dämpfung 7.7 mit echten Modulen hören und ggf. Faktoren in
      `DECISIONS.md` anpassen (dann Version erhöhen). **Wartet auf den Hörtest** — der Stand vom
      2026-09-13 ist installiert und ist der erste, bei dem ein Hörurteil trägt (elf Module, Reverb mit
      echten Typen, Ausklingzeit korrigiert).

**Abnahme:** Alle 10 Effektmodule + Glue laufen. Render-Determinismus-Test über alle Module grün.

**Was aus Phase 5 nach Phase 6 wandert:**

| Punkt | Warum |
|---|---|
| D-73, die 5.3 % an der Grenze | Time bewegt die Zahl ohnehin: es schneidet Material heraus wie ein Gate, und Rezepte mit Gate laufen achtmal so oft an die Grenze. Der `[!mayfail]` bleibt bis danach (Festlegung des Nutzers) |
| D-87, Chorus-Normierung | Der Chorus teilt durch die Stimmenzahl und verliert rund 3 dB. Entscheidung vertagt, hängt mit der Sättigungsquote zusammen |
| D-88, Wirkung der Limiter-Kompensation | Heute 0.07 dB im Median. Behalten, weil Time sie erst fordert; Messung **und** Maximierer-Test nach Phase 6 |
| D-96, FIR gegen polyphasen IIR im Oversampler | Vertagt bis zum Hörtest: halbiert die Latenz, kostet lineare Phase |
| Reverb-Size ändert keine Geometrie | Fiel bei D-99 auf. Size wirkt heute nur auf die Ausklingzeit; eine Längenänderung bräuchte denselben Mechanismus wie die Typprofile |
| Ausschluss-/Kopplungsregeln 7.4, Dämpfung 7.7 | Braucht den Hörtest, nicht mehr Code |
| 16 unbewertete Ausreißer | Isoliert (D-102): fünf davon sind Folge der 1.6-Korrektur, also eines behobenen Fehlers. Ob die Zahl stört, ist eine Hörfrage |
Latenz konstant bei jedem Toggle. pluginval grün.

---

## Phase 6 — Time-Modul und Fahnen

- [ ] **Nach Phase 6: CMake-Option für den Oversampler-Vergleich (D-96).** Ein zweiter `.vst3`-Build mit
      polyphasem IIR statt FIR, eigener Name und eigene Plugin-ID, damit beide gleichzeitig im Projekt
      liegen und als zwei Instanzen verglichen werden können. **Kein Laufzeitschalter** — die Latenz
      unterscheidet sich um 55 Samples, und eine Latenz, die sich zur Laufzeit ändert, macht die Zusage
      „konstant für eine Samplerate" unwahr. Der Nutzer hört den ersten Durchgang auf dem FIR-Stand; die
      Abwägung Latenz gegen nichtlineare Phase ist eine Feinheit und gehört nicht ins erste Hören.

Der aufwendigste Teil. Eigener DSP_NOTES-Abschnitt mit Skizze des Ringbuffers, der Slot-Logik und der
Lesezeiger-Strategien (Repeat, Stutter-Beschleunigung, Reverse, HalfSpeed, TapeStop-Bremskurve, Scratch).

- [x] 2-Takt-Ringbuffer, Schreibzeiger aus der **absoluten Position**, Loop-sicher über Zeitstempel je
      64 Samples (D-105).
- [x] Slot-Modell: Position, Länge, Verhalten; 1–2 Slots pro Takt, TapeStop darf in den nächsten Takt.
- [x] Lesezeiger pro Verhalten, Catmull-Rom, Crossfade an allen vier Stellen (D-105).
- [x] Bypass bei gestopptem Transport **und** beim Start mitten im Takt, beides als Test.
- [x] `TailManager`: 300 ms Equal-Power-Crossfade beim Kettenwechsel (11.4). **In Phase 5 vorgezogen**, auf
      Anweisung des Nutzers, weil die Kostenfrage aus D-97 daran hing. Gebaut sind **zwei vollständige
      Ketten**, nicht nur A/B für Delay/Reverb — D-21 hatte das so entschieden, die Zeile hier war älter.
      Offen davon: „Shuffle am nächsten Takt".
- [x] `dsp/Analyzer` gebaut (3 Bandpässe + Follower, sechs `std::atomic<float>`, DSP_NOTES 14, D-103).
- [–] **`StageView` Stufe 2 wandert nach Phase 4**: Waveform-Wände, Perspektive, Farben, Höhenbegrenzung
      (12.2) setzen die GUI voraus, die es noch nicht gibt. Der Analyzer, der sie speist, steht.
- [x] **Limiter-Kompensation (D-88) mit Time im Pfad erneut gemessen** (D-106): der Limiter arbeitet mit
      Kompensation 0.002 dB härter, der Autogain steht bei 0.09 dB gegen eine Decke von 6.0. Die
      Entscheidung hält auch für das Modul, für das sie aufgehoben wurde. Alte Beschreibung: Heute bringt sie 0.07 dB im Median;
      behalten wurde sie, weil Rezepte mit Gate achtmal so oft an die Grenze laufen wie solche ohne (28 von
      68 gegen 7 von 132) und Time ein stärkeres Modul dieser Art ist. Zu messen: beide Seiten des
      Schalters gegen beide Testsignale **und** der Maximierer-Test — was die Kompensation nützlicher
      macht, macht auch ihre Schleife stärker.

**Abnahme:** Repeat/Stutter/Reverse sitzen hörbar auf dem Grid bei 90, 128 und 174 BPM. TapeStop
klingt sauber (kein Knacken am Ende). Shuffle mitten in einer Reverb-Fahne knackt nicht. Wände bewegen
sich zur Musik.

**Stand nach der Messrunde (D-106):** alles gebaut und gemessen; die Abnahme wartet auf den **Hörtest**.
Wände fehlen noch, weil sie zur GUI gehören. Ein offener Punkt liegt beim Nutzer: die 5.3 % aus D-73,
sieben von 132 Rezepten gegen eine Regel von 5 %.

---

## Phase 7 — Sharing, Favoriten, Feinschliff

- [x] Modified-Seed-Delta: Bitlayout festlegen, in `docs/SEED_FORMAT.md` dokumentieren, Encode/Decode
      mit Tests (10.6). Ziel: typische Edits < 12 Zeichen — **erreicht**: ein bewegter Regler kostet 8
      Zeichen, ein entferntes Modul 7. Drei Festlegungen in D-117: Locks bleiben draußen, ein Re-Roll wird
      beim Kodieren in Werte aufgelöst, 12 Bit pro Wert über den **Editier**-Bereich (D-114).
      `setSeedText` nimmt modifizierte Seeds an, `getModifiedSeedText` erzeugt sie.
- [x] Favoriten (`favorites.json`, atomar, Backup) und History (`history.jsonl`, 500 Einträge) (13).
      Beide schreiben Lesen–Ändern–Schreiben unter einer `InterProcessLock` (D-118): atomar schützt vor
      halben Dateien, nicht vor dem verlorenen Schreibvorgang, und die Dateien sind global. Die History war
      seit Phase 4 ungeschützt und ist mit nachgezogen.
- [x] SeedMenu vervollständigen: Favoriten mit Namen, Copy modified seed, Save as favorite. Der zweite
      Kopierknopf erscheint nur, wenn es etwas hinzuzufügen gibt.
- [x] Modus-Dropdown (Subtle/Rhythmic/Dirty/Chaos) an Seed-Bits gekoppelt. Gebaut, schreibt die oberen zwei
      Bit um und lässt die unteren dreißig stehen — und seit **Generator-Version 4** (2026-09-15) hängen die
      Sub-Seeds auch nur noch an diesen dreißig Bit (D-119). Vorher bekamen sie den vollen 32-Bit-Wert, also
      war ein Moduswechsel ein neuer Wurf statt einer Variante; über 200 Seeds teilten Subtle und Rhythmic
      nur in 40 Fällen das Swing. Jetzt in allen: `CHECK (subtle.swing == chaos.swing)` steht als Prüfung
      in `tests/SeedTests.cpp`.
- [x] **Pitch als zwölftes Modul** (D-121, DSP_NOTES 16), im selben Versionssprung. Eigene Klasse Höhe,
      Kosten 30, vor Distortion in der Kette, Gewichtsspalte pro Modus. Die Spalte ist die einzige Zahl der
      Tabelle in DESIGN 7.1, die noch nie gehört wurde — sie steht mit den übrigen Gewichten zum
      Gegenhören an.
- [x] **Shaper auf jedem Modul** (D-127, 2026-09-25, Generator-Version 5): sieben neue mit je fünf
      Parametern, Kurve im Blend-Zweig der Kette für die vier, die Mix bewegen. Dabei gefunden und behoben:
      die Phase hing an der Blockzerlegung, seit jeher (D-128).
- [ ] Alle Randomizer-Gewichte einmal mit 50 Shuffles pro Modus gegenhören, Notizen in `DECISIONS.md`,
      Anpassungen → Generator-Version erhöhen, Golden neu. **Punkte 1 und 1b des Sammelsprungs sind vorab
      gefahren** (Version 3 → 4, `docs/GOLDEN_REGEN.md` 10 und 10.1): sie ändern, woraus und womit gezogen
      wird, und wer die Gewichte davor beurteilt, hört einen Strom, den es danach nicht mehr gibt. Was
      übrig ist — die Gewichte selbst, die Kopplungen, die Reverb-Profile — wartet auf das Hörurteil.
- [x] Performance: CPU-Messung bei 48 kHz / 64 Samples, alle Module aktiv (D-120). Eine Instanz liegt bei
      3.0–3.3 % eines Kerns, **aber die absolute Zahl ist sitzungsrelativ** (D-101) und das 3-%-Ziel
      deshalb Orientierung, keine Abnahmebedingung. Die Zahl, die trägt: alle Module kosten das
      **2.21-fache** einer leeren Kette, gemessen im selben Lauf — Stand nach dem Sprung auf Version 4, also
      mit zwölf Modulen. Vor Pitch stand dort 2.15 aus einem eigenen Lauf; die beiden Zahlen unterscheiden
      sich um mehr als das Modul (auch das Rezept ist ein anderes), also ist die neue die gültige und die
      Differenz kein Messergebnis über Pitch. Zwei Instanzen kosten das 1.94-fache
      einer — ein zweites Plugin kostet ein zweites Plugin und nichts Schlimmeres.
- [x] Letzter pluginval-Lauf Level 10, Release-Build, `tools/install.sh`. **SUCCESS** — in Phase 2 war
      Level 10 schon grün, und seitdem sind die Module, zwei Ketten, Oversampler, Analyzer und die GUI
      dazugekommen. Bestätigung, kein Fund.

**Abnahme:** Ein editierter Seed lässt sich kopieren, in eine zweite Instanz einfügen und klingt
identisch. Favoriten überleben Neustart von FL. CPU-Ziel erreicht.

---

## Dinge, die in keiner Phase stehen (bewusst)

Siehe `DESIGN.md` 15. Wer eins davon anfassen will, trägt es erst in `docs/DECISIONS.md` ein.
