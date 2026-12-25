# DECISIONS.md — offene und getroffene Entscheidungen

Regel aus `CLAUDE.md` 1.4: Nicht raten, nicht still entscheiden. Jeder unklare oder widersprüchliche Punkt
bekommt hier einen Eintrag mit Optionen und Empfehlung. Entschiedene Punkte bleiben stehen (Status +
Datum), damit nachvollziehbar bleibt, warum etwas so ist. Eine getroffene Entscheidung, die DESIGN.md
ändert, wird **auch dort** eingetragen.

Status: `OFFEN` · `ENTSCHIEDEN` · `VERSCHOBEN` (mit Phase)

**Stand 2026-09-10:** Alle Einträge D-01 bis D-53 sind entschieden (Antwort des Nutzers). Abweichungen oder
Präzisierungen gegenüber der Empfehlung bei D-04, D-15, D-16, D-23, D-24 und D-29. Die Änderungen sind in
`DESIGN.md` Version 1.1 eingepflegt und dort mit „(D-xx)" markiert.

## Was wirklich noch offen ist

Drei Einträge, Stand **2026-10-27**. Zwei warten auf ein Hörurteil, einer auf die Windows-Zielentscheidung (der erste Build ist gelaufen, 2026-11-09). **D-122 ist erledigt**: die
blinde Seed-Liste ist neu gemessen und neu besetzt, siebzehn Seeds unter Generator-Version 5. Alles andere in dieser Datei
ist entschieden, erledigt oder ein Messergebnis — die Liste steht hier, damit das sichtbar ist, ohne
hundertzwanzig Einträge zu lesen.

| | Worum es geht | Wartet auf |
|---|---|---|
| **D-71** | Der Reverb erfüllt zwei von drei Kriterien; der Scheitelfaktor liegt bei 6.52 gegen ein Ziel von 6 | ein Hörurteil: reicht das, oder braucht es eine andere Topologie |
| **D-129** | Windows ist vorbereitet (Option 3 gefahren); die Zielentscheidung — gleichwertig oder zweitrangig — steht aus. Der erste MSVC-Build ist am 2026-11-09 gelaufen und grün, D-09 eingelöst (Eintrag am Ende) | deine Zielentscheidung |
| **D-96** | Polyphase-IIR statt FIR im Oversampler — 4.4 statt 59.5 Samples Latenz, dafür nicht linearphasig | den Hörtest; danach als zweiter Build hinter einer CMake-Option |

**D-126 ist am 2026-09-20 entschieden** (gemeinsames Budget 140, `maxModules` überall 6) und wartet nur
noch auf die Ausführung im Sammelsprung, Punkt 2b.

**D-119 ist am 2026-09-15 erledigt** und deshalb aus dieser Liste heraus: Sub-Seeds hängen jetzt an den
unteren dreißig Bit, der Sprung auf Generator-Version 4 ist gefahren, und `tests/SeedTests.cpp` prüft mit
`CHECK (subtle.swing == chaos.swing)`, dass das Dropdown tut, was D-04 verspricht.

**Die Statuswörter, damit sie etwas bedeuten:** `ENTSCHIEDEN` — eine Wahl wurde getroffen. `ERLEDIGT` —
gewählt und gebaut. `ERGEBNIS` — eine Messung, kein Handlungsbedarf. `OFFEN` — wartet wirklich auf jemanden.
Bis zum 2026-09-14 stand `OFFEN` auch über fünfzehn Einträgen, die längst gebaut oder reine Befunde waren;
das ist bereinigt.

---

Priorität: **A** = blockiert Phase 1/2 (Seed-Format, Generator, Golden-Datei) · **B** = vor der
betroffenen Phase nötig · **C** = Annahme, die ich treffe, wenn niemand widerspricht.

---

## Phase 0 — Fragen aus dem vollständigen Lesen von DESIGN.md (2026-09-09)

### D-01 · A · ENTSCHIEDEN 2026-09-10 · Entwicklungsrechner ist ein Mac, Ziel ist Windows
**Betrifft:** DESIGN 2, CLAUDE.md 4.
**Problem:** Diese Session läuft auf macOS (arm64, Apple clang 21, CMake 4.4, kein Xcode-IDE, kein Ninja).
Windows-Build, `tools\install.bat`, FL Studio und pluginval-unter-Windows kann ich hier nicht ausführen.
**Optionen:**
1. Cross-plattform entwickeln: CMake/JUCE sind portabel. Ich baue und teste (ctest, pluginval) lokal auf
   macOS; du baust auf Windows, installierst nach VST3 und hörst in FL. Jede Phase-Abnahme hat damit zwei
   Hälften: „Tests grün (macOS)" von mir, „lädt in FL" von dir.
2. Du gibst mir Zugang zu einer Windows-Maschine (Remote/SSH), auf der ich baue und pluginval fahre.
3. Nur Windows: ich schreibe Code blind, du baust. (Nicht empfohlen, verletzt „immer lauffähig".)
**Empfehlung:** Option 1. Zusätzlich `tools/install.sh` für macOS (VST3 nach `~/Library/Audio/Plug-Ins/VST3`)
zum lokalen Hören in irgendeinem Host, ohne dass macOS deshalb offizielles Ziel wird.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

**Aufgelöst (2026-09-12):** Windows fällt als Ziel weg. Entwickelt, gebaut, getestet und **gehört** wird auf
macOS. Die Zwei-Hälften-Abnahme pro Phase entfällt damit ersatzlos: eine Phase ist abgenommen, wenn die
Tests grün sind und das Hörurteil vorliegt, beides auf derselben Plattform. Windows bleibt als späteres Ziel
denkbar; was dann nachzuholen wäre, steht in D-09 und D-79.

### D-02 · A · ENTSCHIEDEN 2026-09-10 · Base32-Alphabet hat nur 31 Zeichen
**Betrifft:** DESIGN 4.1.
**Problem:** `ABCDEFGHJKMNPQRSTUVWXYZ23456789` sind 31 Symbole (23 Buchstaben + 8 Ziffern). Base32 braucht 32.
Es wurden jeweils *beide* Seiten der Verwechslungspaare gestrichen (0 und O, 1 und I und L). Es reicht,
eine Seite zu streichen: ohne O ist 0 eindeutig, ohne I/L ist 1 eindeutig.
**Optionen:**
1. Crockford-Base32: `0123456789ABCDEFGHJKMNPQRSTVWXYZ` (ohne I, L, O, U). Etabliert, Decoder nimmt
   O→0 und I/L→1 tolerant an. Seeds enthalten dann auch 0 und 1.
2. DESIGN-Alphabet plus ein Zeichen, z. B. `0` ergänzen (→ `0ABCDEFGH…`). Kein Standard, aber optisch
   näher am Mockup.
**Empfehlung:** Option 1 (Crockford), inkl. toleranter Eingabe. Optik der Seeds ändert sich minimal.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-03 · A · ENTSCHIEDEN 2026-09-10 · 7 Zeichen Base32 = 35 Bit, Seed ist 32 Bit
**Betrifft:** DESIGN 4.1.
**Problem:** 7 × 5 = 35 Bit, aber kodiert wird eine 32-Bit-Zahl. 3 Bit bleiben übrig.
**Optionen:**
1. 3-Bit-Prüfsumme (aus Hash der 32 Bit). Tippfehler und Zufallsstrings werden zu 7/8 erkannt und rot
   markiert. Nachteil: man kann nicht „irgendwas" eintippen und bekommt einen Seed.
2. Die 3 Bit müssen 0 sein. Dann beginnt jeder Seed mit einem von nur vier Zeichen — hässlich.
3. Die 3 Bit ignorieren (jede Eingabe gültig, Anzeige normalisiert). Keine Validierung außer Alphabet.
**Empfehlung:** Option 1. Layout der 35 Bit: `[2 Modus][30 Zufall][3 Prüfsumme]`, Prüfsumme = niedrigste
3 Bit von `splitmix64(seed32)`. Bei ungültiger Prüfsumme rot, nicht übernommen (DESIGN 12.5).

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-04 · A · ENTSCHIEDEN 2026-09-10 · Modus-Dropdown vs. Modus-Bits im Seed
**Betrifft:** DESIGN 4.1, 12.1, TASKS Phase 7.
**Problem:** Der Modus steckt in den obersten 2 Bit des Seeds. Was passiert, wenn der Nutzer das Dropdown
bei bestehendem Seed umstellt?
**Optionen:**
1. Dropdown schreibt die Modus-Bits um → neuer Seed-String, neues Recipe, Eintrag in History/Undo.
   Shuffle würfelt immer im aktuell gewählten Modus.
2. Dropdown ist nur Vorwahl für den *nächsten* Shuffle; der aktuelle Seed bleibt.
3. Dropdown löst sofort einen kompletten Shuffle im neuen Modus aus.
**Empfehlung:** Option 1. Seed eingeben/einfügen setzt umgekehrt das Dropdown.

**Entscheidung (2026-09-10):** Empfehlung angenommen, mit Präzisierung: Die Modus-Bits sind die obersten zwei Bit, die unteren 30 bleiben
beim Umschalten unverändert. Damit ist „derselbe Wurf in anderem Charakter" möglich und Modi sind direkt
vergleichbar. Neuer Seed-String, neuer History-Eintrag, undo-fähig. → DESIGN 4.1.

### D-05 · A · ENTSCHIEDEN 2026-09-10 · Modul-Gewichte pro Modus fehlen
**Betrifft:** DESIGN 7.1, 7.2.
**Problem:** 7.2 verlangt „gewichtete Zufallsreihenfolge (Gewicht aus Modus)", 7.1 gibt nur Prosa
(„Gate und Time hoch gewichtet"). Ohne Zahlen keine Golden-Datei.
**Vorschlag (Gewicht 0 = nie):**

| Modul | Subtle | Rhythmic | Dirty | Chaos |
|---|---|---|---|---|
| Time | 4 | 30 | 12 | 20 |
| Gate | 8 | 30 | 12 | 20 |
| Filter | 30 | 18 | 15 | 20 |
| Character | 10 | 8 | 30 | 20 |
| Distortion | 0 | 6 | 30 | 20 |
| Noise | 6 | 6 | 22 | 20 |
| Space | 26 | 10 | 8 | 20 |
| Modulation | 14 | 8 | 10 | 20 |
| Delay | 18 | 18 | 12 | 20 |
| Reverb | 26 | 10 | 8 | 20 |

Gewichtete Reihenfolge = wiederholtes gewichtetes Ziehen ohne Zurücklegen (eigener `purpose` pro Zug).
**Empfehlung:** Tabelle so übernehmen, in Phase 2 nach der 20-Recipes-Stichprobe justieren, dann einfrieren.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-06 · A · ENTSCHIEDEN 2026-09-10 · Subtle: Max 3 Module ist mit Budget 50 unerreichbar
**Betrifft:** DESIGN 5 (Kosten), 7.1.
**Problem:** Billigste drei Module: Space 15 + Filter 20 + Delay/Character/Noise/Modulation 20 = 55 > 50.
Subtle ist faktisch ein 2-Modul-Modus.
**Optionen:** (1) Subtle-Budget auf 65 (Filter+Space+Reverb = 60 passt, Time+Reverb+Filter = 75 nicht).
(2) Bei „Max 3, Budget 50" bleiben und akzeptieren, dass es meist 2 werden. (3) Kosten senken.
**Empfehlung:** Option 1, Budget 65.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-07 · A · ENTSCHIEDEN 2026-09-10 · Time-Kosten hängen von der Variante ab, die erst nach der Auswahl gewürfelt wird
**Betrifft:** DESIGN 4.3 (Schritt 2 vor 3), 5 (Time 30/45).
**Optionen:**
1. Time-Variante wird *vor* der Modulauswahl aus Times eigenem Sub-Seed bestimmt (deterministisch, ändert
   die Reihenfolge der anderen Entscheidungen nicht), Kosten damit bekannt. 4.3 wird entsprechend ergänzt.
2. Time kostet in der Auswahl immer 30; fällt danach TapeStop/Scratch und das Budget reicht nicht, wird
   auf die nächstgünstigere Variante zurückgefallen.
**Empfehlung:** Option 1.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-08 · A · ENTSCHIEDEN 2026-09-10 · Glue-Width: gewürfelt oder Performance-Regler?
**Betrifft:** DESIGN 4.5 („Width (Glue)" nicht aus dem Seed) vs. 5.2 Glue („Width 95–115 % einzige
gewürfelte Größe") vs. 12.2 (Width ist einer der vier kleinen Bühnen-Knobs neben Amount/In/Out).
**Optionen:**
1. Width ist reiner Projekt-/Performance-Wert wie Amount, Default 100 %. Glue hat keinen Seed-Anteil.
2. Seed würfelt Width 95–115 %, der Knob zeigt ihn und speichert Änderungen als Override auf Glue.
**Empfehlung:** Option 1 — passt zur Knob-Gruppe und zu 4.5. 5.2 wird korrigiert.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-09 · C · ENTSCHIEDEN 2026-09-10, herabgestuft 2026-09-12 · Recipe-Werte quantisiert speichern (Compiler-Determinismus)
**Betrifft:** DESIGN 11.1, 14 (Golden Seeds), 10.6.
**Problem:** Die Golden-Datei entsteht auf macOS/clang und muss auf Windows/MSVC identisch reproduziert
werden. Float-Rechnung (FMA-Kontraktion, `pow`/`exp`-Implementierungen) ist zwischen Compilern nicht
bitgleich.
**Empfehlung:** Generator arbeitet ausschließlich mit Integer-Arithmetik auf dem PRNG-Ausgang und speichert
jeden Parameter **quantisiert als Integer** (8–12 Bit je Parameter, gleiche Quantisierung wie später das
Modified-Seed-Delta). Log-Verteilungen über Integer-Lookup-Tabellen. Die Umrechnung in Float passiert erst
im `RecipeApplier`. Damit sind Golden-Test und Seed-Delta trivial kompilerunabhängig.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

**Herabgestuft (2026-09-12):** Von **blockierend** auf **Vorsichtsmaßnahme**. Mit dem Wegfall von Windows
gibt es keinen zweiten Compiler mehr, gegen den die Golden-Dateien zu prüfen wären; die MSVC-Prüfung
entfällt als Abnahmebedingung.

**Die Integer-Arithmetik bleibt**, und zwar unverändert. Sie kostet nichts, sie hat den Generator sauberer
gemacht als eine Float-Fassung es wäre, und sie ist der Grund, warum die Golden-Datei überhaupt ein Vertrag
ist und nicht ein Protokoll dessen, was ein bestimmter Compiler an einem bestimmten Tag tut. Der
Python-Spiegel prüft sie weiter gegen eine unabhängige zweite Implementierung — das ist der eigentliche
Wert, und der hat mit der Plattform nichts zu tun.

**Nachzuholen, falls Windows je dazukommt:** `tools/regen_golden.bat` auf einem MSVC-Build laufen lassen und
prüfen, dass sich **keine** der drei Golden-Dateien ändert. Erwartet wird Byte-Gleichheit; jede Abweichung
ist ein echter Fund und kein Rundungsrauschen, weil nirgends im Generator ein Float vorkommt.

### D-10 · A · ENTSCHIEDEN 2026-09-10 · Kontrast-Regel: „charakteristischer Parameter" pro Modul fehlt
**Betrifft:** DESIGN 7.6.
**Vorschlag (Intensität = Mittel aus normiertem Mix und normiertem Kennwert innerhalb seiner Range):**

| Modul | Kennwert | Besonderheit |
|---|---|---|
| Time | Length (lang = intensiv) | Mix fix 100 % → Intensität = 0.5 + 0.5·Length, praktisch nie Kandidat |
| Gate | Depth | |
| Filter | Sweep | kein Mix → Intensität = Mittel(Sweep, Resonance) |
| Character | Drive | |
| Distortion | Drive | |
| Noise | Level | Mix fix 100 % → Intensität = normiertes Level |
| Space | Pan amount | |
| Modulation | Depth | |
| Delay | Feedback | |
| Reverb | Decay (innerhalb Typ-Range) | |

Skalierung auf 35 %: Mix **und** Kennwert werden beide mit demselben Faktor auf ihren Range-Anfang hin
skaliert, bis die Intensität 35 % erreicht.
**Empfehlung:** Tabelle übernehmen.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-11 · A · ENTSCHIEDEN 2026-09-10 · 7.4 und 7.7 überlappen sich
**Betrifft:** DESIGN 7.4 („Noise + Reverb → Noise −4 dB", „Distortion + Gate → Dist-Mix × 0.75") und 7.7
(Paare Noise/Reverb, Distortion/Gate dämpfen das zweite um 30 %).
**Optionen:** (1) Beides stapelt sich (Noise −4 dB *und* −30 % ≈ −7 dB gesamt). (2) 7.4 ist die spezifische
Regel und gewinnt; 7.7 gilt nur für Delay/Modulation und Space/Modulation.
**Empfehlung:** Option 2. Außerdem: „das zweite Modul" = das in der **Kettenreihenfolge** spätere (7.7
läuft nach Schritt 5). Da Noise-Mix fest 100 % ist, wird bei Noise stattdessen das Level um 3 dB gesenkt.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-12 · A · ENTSCHIEDEN 2026-09-10 · „Delay-Mix darf bis 45 %" nach dem Würfeln
**Betrifft:** DESIGN 7.4 (Gate RampDown, Depth > 60 %), 5.2 Delay (Mix 12–35 %), 7.3 (Raum-Budget 45 %).
**Optionen:** (1) Bereits gewürzelten Wert linear von 12–35 auf 12–45 umskalieren (deterministisch, kein
Neuwurf). (2) Delay-Mix neu würfeln mit erweiterter Range. (3) Regel streichen.
**Empfehlung:** Option 1. Das Raum-Budget (Delay + Reverb ≤ 45 %) bleibt bindend; bei Überschreitung
werden beide Mixe **proportional** herunterskaliert.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-13 · A · ENTSCHIEDEN 2026-09-10 · Rate-Verwandtschaft: was ist der „erste" Shaper?
**Betrifft:** DESIGN 7.5, 4.3 (Schritt 4 vor Kettenreihenfolge Schritt 5).
**Empfehlung:** „Erster" = Reihenfolge der Modultabelle (Gate → Filter → Space), nicht Kettenposition.
Filter zählt nur mit Sweep > 0. Jeder weitere Shaper bezieht sich auf den ersten. Doppelt/halb bleibt in
derselben Familie (1/4D → 1/8D, 1/4T → 1/8T); fällt das Ergebnis aus der Rate-Liste (z. B. 1/2 doppelt),
wird geclampt. „Rate schneller als 1/8" (TapeStop/Scratch-Regel) = Periode kürzer als 1/8, also 1/16
und 1/8T ausgeschlossen, 1/8D erlaubt.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-14 · A · ENTSCHIEDEN 2026-09-10 · Swing: Definition und Verteilung
**Betrifft:** DESIGN 4.3 Schritt 1, 5.
**Empfehlung:** Swing s ∈ [0, 18 %] verschiebt die Achtel-Offbeats um s × (1/3 Achtel) nach hinten (FL-/
MPC-Konvention: 100 % = Triolenposition). Umsetzung als stückweise lineare Verzerrung der Beat-Phase in
der Bar-Clock, damit auch 1/16-Shaper konsistent mitgehen. Wirkt **nur** auf Shaper-Phasen, nicht auf
Time-Slots und Delay-Zeiten. Verteilung: 40 % exakt 0, sonst Beta-artig zur unteren Hälfte über 0–18 %.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-15 · A · ENTSCHIEDEN 2026-09-10 · Time-Slot-Semantik ist unterbestimmt
**Betrifft:** DESIGN 5.2 Time, 11.3. Muss vor Phase 2 stehen, weil das Recipe die Felder braucht.
Offene Punkte und Vorschlag:
1. **Length** = Grain-/Segmentlänge (Repeat-Loop, Reverse-Abschnitt). **Slot-Dauer** = von Position bis
   Taktende oder bis zum nächsten Slot. Repeat 1/8 ab 3.5 wiederholt das Achtel also dreimal.
2. **Modus pro Slot**, nicht pro Modul (zwei Slots in Dirty/Chaos dürfen unterschiedliche Modi haben).
3. Slots enden am Taktende; Ausnahme TapeStop darf in den nächsten Takt hineinlaufen, weil die Stille
   danach zum Effekt gehört. Bremsdauer > Slot-Dauer wird geclampt.
4. **Scratch** ist nirgends definiert. Vorschlag: Lesezeiger fährt im Dreieck über `Length` vor und zurück,
   2–4 Züge, Speed 1.0–2.0×, kubisch interpoliert, Crossfade an den Umkehrpunkten.
5. **Wiederholrate:** neues Feld `every` ∈ {1, 2, 4} Takte (Gewichte 40/35/25), weil ein Repeat auf jedem
   Takt schnell nervt. Subtle/Rhythmic bevorzugen 2/4. Ist eine Ergänzung von DESIGN.
6. **Taktart:** Positionen 3.0–4.75 setzen 4/4 voraus. v1: Taktlänge aus dem Host; Slots, deren Position
   außerhalb des Takts liegt, werden nicht gespielt. Shaper laufen unabhängig davon in Beats.

**Entscheidung (2026-09-10):** Empfehlung angenommen inklusive des neuen Feldes `every` (1, 2 oder 4 Takte), Gewichtung 40 / 40 / 20 %.
Scratch ist definiert: Der Lesezeiger läuft über die Slot-Dauer (1/8 oder 1/16) vorwärts, kehrt bei der
Hälfte um, läuft mit 2× rückwärts und dann wieder vorwärts bis zum Slot-Ende. Die Geschwindigkeit folgt einer
Sinus-Halbwelle, damit die Richtungswechsel nicht knacken; Crossfade an den Umkehrpunkten wie bei den anderen
Varianten. → DESIGN 5.2 Time, 4.3.

### D-16 · A · ENTSCHIEDEN 2026-09-10 · Laufzeit-Noise pro Tick ist zu grob
**Betrifft:** DESIGN 4.4.
**Problem:** Ein PPQ-Tick (1/960 Viertel) sind bei 120 BPM / 48 kHz ≈ 25 Samples. Ein Hash pro Tick liefert
Sample-and-Hold-Rauschen um 1,9 kHz, kein weißes Rauschen. Außerdem ist `0xN015E` kein gültiges Literal.
**Empfehlung:** Index = Sample-Position seit Songstart bei der aktuellen Samplerate
(`round(timeInSeconds × sampleRate)` aus `PositionInfo`), Hash pro Sample. Bitidentisch bei gleicher
Samplerate, spektral identisch bei anderer — genau das, was 11.1 verlangt. Konstante wird `0x4E015E`.
Vinyl-Density in Events/s (frei), StaticBurst taktsynchron 1/8–1/2.

**Entscheidung (2026-09-10):** Empfehlung angenommen: Hash pro Sample-Index. Zwei Ergänzungen: (1) Der Sample-Index wird **einmal pro Block**
aus der PPQ-Position berechnet und innerhalb des Blocks nur inkrementiert, nicht pro Sample neu aus PPQ
abgeleitet, sonst gibt es an Blockgrenzen Sprünge oder Drift. (2) Konsequenz steht in DESIGN 11.1: Noise ist
deterministisch pro (Seed, Samplerate), aber nicht bitidentisch über Sampleraten hinweg; nur die spektrale
Charakteristik ist identisch. Das Seed-Versprechen gilt für alles andere unverändert. Der
Samplerate-Invarianz-Test prüft Noise mit Spektrum-Toleranz, nicht per Hash. → DESIGN 4.4, 11.1, 14.

### D-17 · B (Phase 3) · ENTSCHIEDEN 2026-09-10 · Distortion-Dry/Wet und Oversampler-Latenz
**Betrifft:** DESIGN 9.4, 11.2.
**Problem:** Wenn die Chain Distortions Dry/Wet *nach* dem Downsampling mischt, ist der Dry-Anteil um die
Oversampler-Latenz früher → Kammfilter. JUCEs FIR-Latenz ist zudem ein Float.
**Optionen:** (1) Dry/Wet für Distortion **innerhalb** des oversampelten Pfads mischen (Chain hält eine
Kopie des hochgetasteten Signals). (2) Dry-Kopie um die Latenz verzögern (braucht ganzzahlige Latenz).
**Empfehlung:** Option 1. Latenz per `std::ceil` melden und die Wet-Summe um die Differenz zum Float-Wert
mit einer kurzen Fractional-Delay-Kompensation ausgleichen — oder eigenen Halbband-FIR mit ungerader Länge,
dann ist die Latenz exakt ganzzahlig. Wenn Distortion inaktiv ist, sitzt der Identity-Oversampler direkt
vor Glue.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-18 · B (Phase 3) · ENTSCHIEDEN 2026-09-10 · Autogain kämpft gegen Gate/Time
**Betrifft:** DESIGN 5.2 Glue.
**Problem:** Ein Gate mit 60 % Depth senkt den RMS dauerhaft um mehrere dB. Autogain (400 ms, ±9 dB) hebt
das wieder an → lautere Peaks, obwohl das Gate genau das wollte.
**Optionen:** (1) Wie spezifiziert. (2) Asymmetrisch: max +6 dB Anhebung, −9 dB Absenkung, zusätzlich
2 s Glättung der Korrektur. (3) Autogain nur gegen Pegel*anstieg* (reines Absenken).
**Empfehlung:** Option 2. Abnahmekriterium „±1.5 dB" aus TASKS Phase 3 wird dann mit einer Kette ohne Gate
gemessen.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-19 · B (Phase 3) · ENTSCHIEDEN 2026-09-10 · Reverb: FDN in v1 oder Plate mit drei Profilen?
**Betrifft:** DESIGN 5.2 Reverb, TASKS Phase 3.
**Empfehlung:** v1 = Dattorro-Plate für alle drei Typen mit drei Parameterprofilen (Room kurz/dicht, Plate
hell, Hall lang/Predelay). FDN für Room/Hall nach v1. Generator und Golden-Datei sind davon unberührt (Typ
wird weiter gewürfelt).

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-20 · B (Phase 5) · ENTSCHIEDEN 2026-09-10 · Gate-Depth linear oder in dB?
**Betrifft:** DESIGN 5.2 Gate. Das Shaper-Rack zeichnet Volume-Kurven in dB (Mitte = −6 dB).
**Empfehlung:** Depth in dB-Tiefe: Gain(dB) = −Depth × 36 dB (85 % ≈ −31 dB, 35 % ≈ −13 dB), Kurve auf
der dB-Achse. Klingt musikalischer als linear (linear 50 % = nur −6 dB).

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-21 · B (Phase 3) · ENTSCHIEDEN 2026-09-10 · Fahnen: ganze Kette doppelt oder nur Delay/Reverb?
**Betrifft:** DESIGN 11.4.
**Problem:** „alte und neue Kette laufen parallel" vs. „Delay und Reverb werden doppelt instanziiert". Wird
nur der Raum gedoppelt, klicken Modul-Wechsel bei den anderen Modulen (20 ms Glättung hilft nicht bei
Hinzufügen/Entfernen).
**Optionen:** (1) Zwei komplette Ketten A/B, 300 ms Equal-Power-Crossfade, kurzzeitig 2× CPU. (2) Nur
Delay/Reverb doppelt, Rest hart umschalten mit 20 ms Fade.
**Empfehlung:** Option 1. Beide Ketten haben identische Latenz (Regel), also kein Versatz.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-22 · B (Phase 4) · ENTSCHIEDEN 2026-09-10 · GUI-Höhe: 690 px laut DESIGN, 626 px im Mockup
**Betrifft:** DESIGN 12 (960 × 690) vs. gemessenes Mockup: Kopf 52 + Bühne 448 + Kette 94 + Fuß 30 + Rahmen = 626.
**Optionen:** (1) 960 × 626 wie das Mockup. (2) 960 × 690, Bühne wächst auf 484 px.
**Empfehlung:** Option 1 — das Mockup ist die Referenz für den Vergleich per Screenshot.
Weitere Mockup-Abweichungen, bei denen **DESIGN gewinnt** (nur zur Kenntnis): Mockup gibt Filter und Glue
einen Mix-Regler (9.3 sagt nein), Dist hat „Bias", Character „Wow" (nicht in 5.2), Footer-Latenz ist Platzhalter.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-23 · B (Phase 4) · ENTSCHIEDEN 2026-09-10 · Schriften auf Windows
**Betrifft:** DESIGN 12.6 (Mockup: Helvetica Neue / Courier New).
**Problem:** Helvetica Neue gibt es unter Windows nicht; Systemschriften machen den Vergleich mit dem Mockup
plattformabhängig.
**Empfehlung:** Zwei OFL-Schriften als BinaryData einbetten (z. B. Inter für Sans, JetBrains Mono für Werte).
Alternative: Segoe UI / Consolas systemseitig.

**Entscheidung (2026-09-10):** Empfehlung angenommen. Konkret: **Archivo** (OFL) für Sans, **JetBrains Mono** (OFL) für Zahlen, beide als
BinaryData eingebettet. Falls Archivo im Retro-Look zu neutral wirkt, ist Chakra Petch (OFL) die Alternative,
Entscheidung aber erst nach dem ersten GUI-Build. → DESIGN 12.6.

### D-24 · B (Phase 4) · ENTSCHIEDEN 2026-09-10 · Ranges der Performance-Regler
**Betrifft:** DESIGN 4.5, 12.2 — In/Out-Gain und Width-Knob haben keine Ranges.
**Empfehlung:** In/Out −12…+12 dB (Default 0), Width 0–150 % (Default 100), Amount 0–100 % (Default 100),
Global Mix 0–100 % (Default 100). Doppelklick = Default.

**Entscheidung (2026-09-10):** In Gain und Out Gain jeweils −24…+12 dB, Default 0.0, Skala linear in dB, Rasterung 0.1 dB. Width 0–200 %,
Default 100 %, 0 % = Mono, 100 % = unverändert. Alle drei sind Projektwerte, kein Seed-Anteil,
automatisierbar. → DESIGN 4.5.

### D-25 · B (Phase 4) · ENTSCHIEDEN 2026-09-10 · Drei „Histories"
**Betrifft:** DESIGN 12.5 (History letzte 50), 13 (history.jsonl 500), TASKS Phase 4 (Undo/Redo ‹ ›).
**Empfehlung:** Undo/Redo = pro Instanz, Seeds **und** Overrides, nur zur Laufzeit (nicht im Projekt
gespeichert). Seed-Menü-History = die letzten 50 Zeilen aus `history.jsonl`, also global über alle Instanzen.
Favoriten separat.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-26 · B (Phase 4) · ENTSCHIEDEN 2026-09-10 · Gesperrte Module „behalten ihre Position" bei veränderter Kettenlänge
**Betrifft:** DESIGN 8 Regel 2, 10.2.
**Empfehlung:** Gesperrte Module behalten ihren absoluten Slot-Index; ungesperrte füllen die freien Slots in
gewürfelter Reihenfolge. Ist der Index größer als die neue Kettenlänge, wird das Modul hinten angehängt
(vor Glue). Glue bleibt immer letzter, auch wenn er nie gesperrt werden kann.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-27 · B (Phase 3) · ENTSCHIEDEN 2026-09-10 · Amount und Module mit festem Mix (Time, Noise)
**Betrifft:** DESIGN 9.1 (Neutral Mix = 0 %) vs. 5.2 Time („Mix 100 % fix, mit Dry klingt es falsch").
**Optionen:** (1) Time-Mix folgt Amount trotzdem (bei 50 % halb dry, klingt wie beschrieben „falsch", aber
der Nutzer hat es in der Hand). (2) Time ist unter Amount binär: aktiv ab 50 %, mit 20 ms Fade. (3) Amount
skaliert bei Time die Slot-Anzahl/Länge statt Mix.
**Empfehlung:** Option 1 — einfach, vorhersehbar, konsistent mit „skaliert alles". Noise: Level in dB
linear zu −∞ (Floor −80 dB). Cutoff-Interpolation logarithmisch.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-28 · B (Phase 6) · ENTSCHIEDEN 2026-09-10 · Analyzer: Bandpässe statt FFT
**Betrifft:** DESIGN 16.
**Empfehlung:** Jetzt entscheiden: drei Bandpässe (≈ 40–200 Hz, 200–2500 Hz, 2500–12000 Hz) + Follower
(Attack 5 ms, Release 80 ms). Billig, deterministisch, reicht für drei Wandschichten.

**Entscheidung (2026-09-10):** Empfehlung angenommen.

### D-29 · C · ENTSCHIEDEN 2026-09-10 · Kleinannahmen, einzeln
**Betrifft:** verschiedene Stellen in DESIGN.md; jede Nummer ist eine eigene Entscheidung.

1. **Filter-Sweep-Skala.** 0–40 % ↔ 0–1,2 Oktaven, also 100 % = 3 Oktaven. Modulation **bipolar** um den
   angezeigten Cutoff (±halbe Sweep-Tiefe). → DESIGN 5.2 Filter.
2. **Fallback-Clock.** Bei gestopptem Transport startet sie bei Phase 0 mit dem letzten BPM; das Time-Modul
   blendet mit 20 ms aus/ein statt hart. Der Fallback-Zustand ist nicht deterministisch, was akzeptabel ist,
   weil dann nicht gerendert wird. → DESIGN 11.3.
3. **Sterne und Trabanten** der StageView kommen aus einem festen Konstanten-Seed über `subSeed`, nicht aus
   einer anderen Zufallsquelle (CLAUDE.md-Regel gilt „nirgends", also auch in der GUI). → DESIGN 12.2.
4. **Bypass** wird im Projekt-State gespeichert (Session), nie im Seed, und beim Shuffle aufgehoben. → DESIGN 10.4.
5. **State-Version.** `"version": 1` im State-JSON ist die **Schema**-Version des State-Chunks; die
   Generator-Version steht im Seed-String. → DESIGN 10.1.
6. **Datenordner.** `%APPDATA%\ShuffleFX` wird über `juce::File::userApplicationDataDirectory` aufgelöst
   (macOS: `~/Library/Application Support/ShuffleFX`). → DESIGN 13.
7. **Beta-artige Verteilung** = Mittel zweier Uniform-Züge (Dreieck), Integer-basiert (siehe D-09). → DESIGN 4.3.
8. **Tests.** Catch2 v3 per FetchContent (gepinnt), eigenes Konsolen-Target, in ctest registriert. pluginval als
   Binary aus GitHub-Release, per Skript in `tools/` geholt. → DESIGN 2.
9. **JUCE-Version.** Neuestes 8.0.x-Tag zum Start von Phase 1, im CMake gepinnt.
10. **VST3-Codes.** Manufacturer-Code `Mipe`, Plugin-Code `Shfx` (4 Zeichen, JUCE-Konvention). → DESIGN 2.
11. **Noise-Follow** 50–100 % = Anteil des Follower-Pegels am Noise-Level: `level × lerp(1, follower, follow)`.
    → DESIGN 5.2 Noise.
12. **Handoff-Ordner** `files/` bleibt auf der Platte, ist per `.gitignore` aus dem Repo ausgeschlossen (Duplikat
    der Root-Dokumente) und kann gelöscht werden, sobald du es freigibst.

**Entscheidung (2026-09-10):** Alle zwölf Annahmen angenommen; auf Wunsch als nummerierte Liste ausgeschrieben.

---

## Phase 2 — Entscheidungen beim Bau der Seed-Engine (2026-09-10)

### D-30 · A · ENTSCHIEDEN 2026-09-10 · Eingefrorene Konstanten der Seed-Engine
**Betrifft:** DESIGN 4.1, 4.2; `src/core/Hash.h`, `Prng.h`, `Seed.cpp`.

Diese Werte bestimmen, wie jeder Seed klingt. Eine Änderung an einem davon lässt jeden bestehenden Seed
anders klingen und erfordert eine neue Generator-Version. Sie sind in `tests/golden/hashes_v1.json`
festgeschrieben und werden auf jeder Plattform geprüft.

1. **splitmix64** ist der Mix-Finalizer, angewandt auf `x + 0x9E3779B97F4A7C15`. Das Addieren der Gamma
   gehört dazu: ohne sie wäre `splitmix64(0) == 0`, und der Seed 0 wäre entartet.
2. **fnv1a64** liest Bytes über `unsigned char`. Mit `char` wäre das Ergebnis von der Vorzeichen-Konvention
   des Compilers abhängig — genau die Klasse von Fehler, die die Mini-Golden-Datei sichtbar machen soll.
3. **PRNG** ist PCG32 in der XSH-RR-Variante, Multiplikator `0x5851F42D4C957F2D`, Default-Stream
   `0xDA3E39CB94B95BDB`. Die Rotation ist gegen ein Rotieren um 0 abgesichert (`(32 - rot) & 31`), sonst
   wäre das Verhalten undefiniert.
4. **Bounded Draw** (`nextBelow`) nach Lemire mit Rejection-Schwelle `(2^32 - bound) % bound`. Kein Modulo-
   Bias, keine vorzeichenbehaftete Arithmetik. Ein Bias hier würde jede gewichtete Auswahl schief ziehen.
5. **Modus-Bits.** `0 = Subtle, 1 = Rhythmic, 2 = Dirty, 3 = Chaos`, in der Reihenfolge aus DESIGN 7.1
   (nicht in der Reihenfolge des Mockup-Dropdowns). → DESIGN 4.1.
6. **Fehlendes Versionspräfix** bei der Eingabe wird als aktuelle Version gelesen, damit ein kopierter
   Seed-Körper ohne `V1-` einfügbar ist. Ein *falsches* Präfix (`V0`, `V2`) wird abgelehnt. → DESIGN 4.1.

### D-31 · B · ENTSCHIEDEN 2026-09-10 · Beispiel-Seed in DESIGN.md korrigiert
**Betrifft:** DESIGN 4.1, 10.1; TASKS Phase 2.
**Problem:** Der durchgängige Beispiel-Seed `V1-K7M3-QX9` stammt aus der Zeit vor der Prüfsumme (D-03) und
besteht sie nicht: er kodiert den Wert `0x99E83BF5` mit den Prüfbits 1, erwartet werden 6.
**Entscheidung (2026-09-10):** Beispiel auf `V1-K7M3-QXE` geändert — derselbe 32-Bit-Wert, nur das letzte
Zeichen trägt die richtigen Prüfbits. `docs/ui-mockup.html` bleibt unverändert, es ist ein Artefakt der
Designphase; der echte GUI-Code in Phase 4 formatiert Seeds über `seed::toString`.

### D-32 · A · ENTSCHIEDEN 2026-09-10 · `subSeed` war symmetrisch in Seed und Purpose
**Betrifft:** DESIGN 4.2, `src/core/Hash.h`.
**Problem:** Die in DESIGN 4.2 notierte Formel kombinierte die drei Kanäle mit XOR:

```
h = splitmix64(seed) ^ splitmix64(fnv1a64(moduleId)) ^ splitmix64(purpose);
return splitmix64(h);
```

XOR ist kommutativ, und Seed und Purpose laufen durch **dieselbe** Funktion. Damit gilt
`subSeed(a, id, b) == subSeed(b, id, a)` für jedes Paar. Konkret gemessen: über 3 Seeds × 11 Module ×
16 Purposes lieferten 528 Aufrufe nur 506 verschiedene Werte, also 22 Kollisionen — 11 aus
`splitmix64(x) ^ splitmix64(x) == 0` (Seed gleich Purpose) und 11 aus vertauschten Paaren. Ein 64-Bit-Hash
darf bei 528 Aufrufen keine einzige Kollision haben. Praktische Folge wäre gewesen, dass Seed 1 für die
erste Entscheidung eines Moduls exakt dieselbe Einstellung liefert wie Seed 0 für die zweite.

**Optionen:**
1. Kanäle verketten: `h = splitmix64(seed); h = splitmix64(h ^ fnv1a64(id)); h = splitmix64(h ^ purpose)`.
   Die Symmetrie verschwindet, weil die Eingaben an verschiedenen Stufen eintreten.
2. Pro Kanal eine eigene Domänenkonstante addieren und weiter XOR-en. Behebt die Gleichheit, aber die
   Kommutativität zwischen Seed und Purpose bleibt strukturell bestehen.
3. Formel behalten und die Kollisionen als selten hinnehmen.

**Entscheidung (2026-09-10):** Option 1. Die Änderung kostet nichts, DESIGN 4.2 ist entsprechend
korrigiert, und `tests/HashTests.cpp` prüft die Asymmetrie jetzt direkt. Da noch keine Golden-Datei
eingefroren und kein Seed veröffentlicht ist, ist keine Versionserhöhung nötig — genau deshalb stand die
Mini-Golden-Datei vor dem Generator.

### D-33 · A · ENTSCHIEDEN 2026-09-10 · Seed-Parser erkennt das Versionspräfix über die Länge
**Betrifft:** DESIGN 4.1, `src/core/Seed.cpp`.
**Problem:** Der erste Parser suchte das Präfix, indem er ab dem `V` vorwärts Ziffern zählte. Seed-Körper
dürfen aber selbst mit Ziffern beginnen: `V1-0000-007` wurde als Version 10000007 gelesen und abgelehnt.
Umgekehrt ist `V` ein gültiges Crockford-Zeichen, ein blanker Körper darf also mit `V` anfangen.
**Entscheidung (2026-09-10):** Der Körper sind **immer die letzten 7 Zeichen**; alles davor ist das Präfix.
Ist das Präfix nicht `V` + Ziffern, lautet der Fehler `badLength`, weil dann fast immer der Körper die
falsche Länge hat. `V` ohne Ziffern bleibt `badVersion`. Beide Fälle sind in `tests/SeedTests.cpp` gepinnt.

---

## Phase 2 — Befunde aus der gezielten Durchsicht von DESIGN.md (2026-09-10)

Auftrag: nicht nur umsetzen, was dasteht, sondern nach Fehlern der Art D-32 suchen. Die folgenden Punkte
sind entweder unterbestimmt (der Generator könnte sie auf mehrere Arten umsetzen, alle seed-verändernd),
widersprüchlich, oder sachlich falsch. Alle blockieren das Einfrieren der großen Golden-Datei.

**A** = blockiert den Generator · **B** = blockiert eine spätere Phase · **C** = Empfehlung, gilt ohne Widerspruch.

### D-34 · A · ENTSCHIEDEN 2026-09-10 · „Beta" bezeichnet drei verschiedene Verteilungen
**Betrifft:** DESIGN 5.2 (alle Tabellen), D-29.7.
**Problem:** D-29.7 definiert „Beta-artig" als Mittel zweier Uniform-Züge, also symmetrisch dreieckig zur
Mitte. DESIGN 5.2 benutzt das Wort aber für drei verschiedene Formen:
- **zur Mitte** — Time Speed, Gate Depth, Gate Smooth, Character/Distortion Drive (implizit)
- **zur unteren Hälfte** — Filter Resonance („Q 0.7–2.5, zur unteren Hälfte")
- **zur oberen Hälfte** — Gate Mix („60–100 %, zur oberen Hälfte")

Dazu kommt „log, Beta" beim Filter-Cutoff: unklar, ob die Dreiecksverteilung im linearen oder im
logarithmischen Raum gezogen wird. Bei 800–8000 Hz liegt die lineare Mitte bei 4400 Hz, die logarithmische
bei 2530 Hz — hörbar verschieden, und der Unterschied betrifft jeden Seed.

**Vorschlag:** Drei benannte Formen, alle integer-basiert auf `nextBelow` (D-09):

| Name | Konstruktion | Ergebnis |
|---|---|---|
| `uniform` | ein Zug | flach |
| `centred` | Mittel aus zwei Zügen | Dreieck, Spitze in der Mitte |
| `lowBiased` | Minimum aus zwei Zügen | fallend, Spitze am unteren Rand |
| `highBiased` | Maximum aus zwei Zügen | steigend, Spitze am oberen Rand |

`log` ist keine eigene Verteilung, sondern ein Raum: die gewählte Form wird über dem Logarithmus der Range
gezogen und danach zurücktransformiert. „log, Beta" heißt also `centred` im Log-Raum. Minimum und Maximum
zweier Züge sind billiger und schärfer als eine echte Beta-Funktion und brauchen keine Gleitkommazahlen.

**Empfehlung:** Vorschlag übernehmen, Zuordnung pro Parameter in einer Tabelle im Code festhalten.

**Entscheidung (2026-09-10):** Empfehlung angenommen. Zusätzlicher Grundsatz, festgehalten: **wo ein Parameter eine logarithmische Skala
hat, wird auch im logarithmischen Raum gezogen.** Beim Filter-Cutoff 800–8000 Hz ist damit 2530 Hz die
Mitte, nicht 4400 Hz. Die drei Formen bekommen eigene Namen im Code (`uniform`, `centred`, `lowBiased`,
`highBiased`), und der Begriff „Beta" verschwindet aus DESIGN.md. → DESIGN 4.3, 5.2.

### D-35 · A · ENTSCHIEDEN 2026-09-10 · Shape-Bibliothek: keine Gewichte, Variationsparameter nicht im Recipe
**Betrifft:** DESIGN 6, 5.2 Gate/Filter/Space.
Drei Lücken auf einmal:

1. **Keine Gewichte.** Die Gate-Tabelle verweist auf „Gate-Gewichte", DESIGN 6 nennt aber nur eine Spalte
   „Bevorzugt in" ohne Zahlen. Ohne Gewichte kann der Generator keine Shape wählen.
2. **Variationsparameter fehlen im Recipe.** DESIGN 6 nennt Exponent 0.6–1.8, Smoothing und Duty als
   Variation pro Shape. In keiner Parameter-Tabelle in 5.2 taucht einer davon auf. Damit wären sie nicht
   Teil des Recipes, nicht reproduzierbar und nicht editierbar — ein Widerspruch zu 4.5 („alle
   Parameterwerte" kommen aus dem Seed).
3. **Zwei Verweise gehen ins Leere.** „Pulse → Gate, Character" und „Staircase → Filter, Distortion-Tone":
   Character und Distortion sind statische Module und haben in 5.2 überhaupt keinen Shape-Parameter.

**Vorschlag Gewichte** (Zeile = Modul, 0 = nie):

| Shape | Gate | Filter | Space |
|---|---|---|---|
| RampDown | 30 | 12 | 4 |
| RampUp | 8 | 18 | 4 |
| Pulse | 18 | 4 | 6 |
| Sine | 6 | 26 | 30 |
| Staircase | 4 | 14 | 4 |
| DoubleHit | 14 | 2 | 4 |
| Offbeat | 14 | 4 | 20 |
| Swing | 6 | 20 | 28 |

**Vorschlag Variation:** `curve` (Exponent 0.6–1.8, `centred`) für alle Shapes; `duty` (25–60 %,
`centred`) nur für Pulse; `steps` (3 oder 4, 50/50) nur für Staircase. Beide als Felder des Shape-Blocks
im Recipe, im Modul-Panel unter der Shape-Vorschau editierbar. Die Verweise auf Character und Distortion
in DESIGN 6 werden gestrichen.

**Empfehlung:** So übernehmen. Die Gewichte gehören zu den Zahlen, die nach den 20 recipe_dumps noch
wandern dürfen.

**Entscheidung (2026-09-10):** Vorschlagstabelle angenommen. Exponent, Duty und Stufenzahl werden **echte Recipe-Felder** und sind im
Modul-Panel editierbar. Character und Distortion fliegen aus der Shape-Liste, sie haben keinen
Shape-Parameter. → DESIGN 6.

### D-36 · A · ENTSCHIEDEN 2026-09-10 · Wo laufen die Kopplungen aus 7.4?
**Betrifft:** DESIGN 4.3, 7.4.
**Problem:** 4.3 legt sieben Schritte fest, nennt 7.4 aber in keinem davon. 7.4 enthält zwei Sorten Regeln,
die zu verschiedenen Zeitpunkten greifen müssen:
- **Einschränkungen beim Würfeln:** „TapeStop/Scratch → keine Rate kürzer als 1/8" muss gelten, *während*
  die Rate gezogen wird, sonst müsste man neu würfeln.
- **Korrekturen an fertigen Werten:** „Delay-Feedback > 35 % → Reverb-Mix × 0.7" braucht Delays Feedback,
  kann also erst laufen, wenn alle Parameter stehen.

Die Reihenfolge ist nicht neutral: „Time aktiv → Gate-Depth × 0.6" senkt Gates Intensität und entscheidet
damit mit, welches Modul die Kontrast-Regel in 7.6 trifft.

**Vorschlag:** 4.3 wird auf neun Schritte präzisiert:
1. Swing · 2. Time-Variante · 3. Modul-Auswahl · 4. Parameter je Modul, **Einschränkungen aus 7.4 wirken
als Filter auf die Wertemengen** · 5. Rate-Verwandtschaft (7.5) · 6. **Korrekturen aus 7.4** ·
7. Kettenreihenfolge (8) · 8. Wahrnehmungs-Dämpfung (7.7) · 9. Kontrast-Regel (7.6).

**Empfehlung:** So übernehmen. Begründung für 8 vor 9: Dämpfung senkt nur Intensitäten, kann die
Kontrast-Regel also nie brechen; umgekehrt könnte eine nach der Kontrast-Regel laufende Dämpfung deren
Ergebnis überflüssig machen. Die Kontrast-Regel muss das letzte Wort haben, gemessen an Endwerten.

**Entscheidung (2026-09-10):** Feste Reihenfolge, ein Durchlauf, keine Iteration:
Modulauswahl → Parameter würfeln → Kopplungen 7.4 → Dämpfung 7.7 → Kontrast-Regel 7.6.
Die Kontrast-Regel ist der letzte Schritt und wird nicht erneut geprüft. Würde ihre Skalierung theoretisch
7.7 neu auslösen, bleibt das ohne Folge — sie gewinnt. Die *Einschränkungen* aus 7.4 wirken weiterhin schon
beim Ziehen, nicht als eigener Schritt. → DESIGN 4.3.

### D-37 · A · ENTSCHIEDEN 2026-09-10 · Die Kontrast-Regel kann unerfüllbar sein
**Betrifft:** DESIGN 7.6, D-10.
**Problem:** 7.6 verlangt, dass das Modul mit der geringsten Intensität „auf 35 % skaliert" wird. Für Time
geht das nicht: laut D-10 ist Times Intensität `0.5 + 0.5 × Length`, der Mix liegt fest bei 100 %. Selbst
bei kürzester Length bleibt die Intensität bei 50 %. Ist Time das einzige aktive Modul außer Glue, ist die
Regel nicht erfüllbar — und der Test aus DESIGN 14 („10 000 Seeds: immer ≥ 1 Modul < 40 %") schlägt fehl,
ohne dass ein Fehler vorliegt.

**Optionen:**
1. Kandidat ist das Modul mit der geringsten Intensität, **das 35 % erreichen kann**. Kann keines es, gilt
   die Regel als erfüllt und das Recipe bleibt, wie es ist.
2. Times Intensitätsformel ändern, damit sie unter 35 % kommen kann.
3. Regel auf Recipes mit mindestens zwei Nicht-Glue-Modulen beschränken.

**Empfehlung:** Option 1, und der Test in DESIGN 14 wird entsprechend formuliert: „≥ 1 Modul < 40 %, außer
kein aktives Modul kann diese Schwelle erreichen". Dieser Fall ist zusätzlich zu zählen — tritt er öfter
als in etwa 1 % der Seeds auf, stimmen die Gewichte nicht.

**Entscheidung (2026-09-10):** Die Regel wird zur **Soll-Regel**. Kann kein Modul unter 40 % gebracht werden, wird sie übersprungen, und
das ist ein gültiges Ergebnis, kein Fehler. Zusätzlich greift sie nur, wenn mindestens **zwei**
Nicht-Glue-Module aktiv sind. Der Test in DESIGN 14 prüft „erfüllt oder nachweislich unerfüllbar", nicht
„immer erfüllt", und zählt den Anteil der übersprungenen Fälle mit. → DESIGN 7.6, 14.

### D-38 · A · ENTSCHIEDEN 2026-09-10 · Rate-Verwandtschaft bei drei Shapern
**Betrifft:** DESIGN 7.5, D-13.
**Status:** D-13 beantwortet den Kern bereits: „Erster" ist Gate → Filter → Space in Tabellenreihenfolge,
und *jeder* weitere Shaper bezieht sich auf den ersten. Offen bleibt eine Kleinigkeit: ob die 70/15/15-Züge
für Shaper 2 und 3 **unabhängig** sind.
**Empfehlung:** Ja, unabhängig, jeder mit eigenem `purpose`. Shaper 2 und 3 dürfen damit dieselbe Rate
haben oder auseinanderlaufen. Die Alternative — Shaper 3 bezieht sich auf Shaper 2 — würde Ketten aus
Verdopplungen erlauben (1/4 → 1/8 → 1/16) und der Absicht der Regel widersprechen.

**Entscheidung (2026-09-10):** Der dritte Shaper verhält sich zum ersten wie der zweite: 70 % gleiche Rate, 15 % doppelt, 15 % halb, mit
eigenem Zug. Kein Bezug auf den zweiten. → DESIGN 7.5.

### D-39 · A · ENTSCHIEDEN 2026-09-10 · Was kostet Time mit zwei Slots?
**Betrifft:** DESIGN 5, 5.2 Time, 7.2, D-07.
**Problem:** Die Kostentabelle ist pro *Variante* angegeben (Repeat 30, TapeStop 45), Time ist aber **ein**
Modul, das in Dirty/Chaos zwei Slots mit unterschiedlichen Modi haben darf. Kostet Repeat + TapeStop dann
30, 45 oder 75? Bei 75 passt Time in Dirty (Budget 100) fast nie neben etwas anderes.
**Empfehlung:** Kosten = **Maximum über die Slots**. Time belegt ein Kettenglied; der teuerste Modus
bestimmt, wie stark der Eingriff wirkt. Also Repeat + TapeStop = 45.

**Entscheidung (2026-09-10):** Der zweite Slot kostet **+15**. Time kostet mit zwei Slots also 45 bzw. 60 und passt in Dirty und Chaos nur,
wenn wenig anderes läuft. Das ist gewollt. → DESIGN 5, 5.2 Time.

### D-40 · A · ENTSCHIEDEN 2026-09-10 · „Zwei Slots überlappen nie" ist eine Forderung, kein Verfahren
**Betrifft:** DESIGN 5.2 Time.
**Problem:** Positionen werden aus einer Liste gezogen (3.0 … 4.75), die Slot-Dauer reicht bis Taktende
oder bis zum nächsten Slot. Zwei unabhängige Züge können dieselbe Position treffen. Was dann? Neu würfeln
verändert den Zufallsstrom abhängig vom Ergebnis, was schlecht reproduzierbar ist.
**Empfehlung:** Slot 1 wird normal gezogen. Slot 2 wird aus den Positionen gezogen, die **nach dem Ende von
Slot 1** liegen, mit denselben relativen Gewichten. Bleibt keine übrig, hat der Takt nur einen Slot. Ein Zug,
kein Verwerfen, deterministisch.

**Entscheidung (2026-09-10):** Erst Slot 1 würfeln, dann Slot 2 nur aus den Positionen, die nicht überlappen. Bleibt keine übrig, entfällt
Slot 2 und die +15 gehen ans Budget zurück. → DESIGN 5.2 Time.

### D-41 · A · ENTSCHIEDEN 2026-09-10 · RingMod-Frequenz darf nicht vom Host-Tempo abhängen
**Betrifft:** DESIGN 5.2 Distortion, 3.
**Problem:** „Freq (RingMod) | 40–400 Hz, bevorzugt harmonisch zu Host-Tempo-nahen Werten". Zwei Fehler:
1. Der `RecipeGenerator` „weiß nichts von Audio" (DESIGN 3) und kennt das Host-Tempo nicht. Er *kann* die
   Frequenz nicht daran ausrichten. Täte er es, hinge das Recipe vom BPM ab und derselbe Seed klänge in
   zwei Projekten verschieden — ein Bruch des Seed-Versprechens.
2. Musikalisch ergibt es nichts: 120 BPM sind 2 Hz, und die Harmonischen davon im Bereich 40–400 Hz sind
   die 20. bis 200. — das ist kein hörbarer Bezug, sondern ein beliebiges Raster.

**Optionen:** (1) Zusatz streichen, 40–400 Hz log-uniform ziehen. (2) An eine Tonhöhe binden statt an das
Tempo, etwa Halbtöne einer temperierten Skala über 40 Hz. (3) Frequenz taktsynchron modulieren.
**Empfehlung:** Option 1 für v1, Option 2 als Notiz für später. RingMod hat ohnehin nur 10 % Gewicht.

**Entscheidung (2026-09-10):** Zusatz gestrichen. Die RingMod-Frequenz ist ein reiner Zufallswert aus 40–400 Hz, logarithmisch gezogen.
→ DESIGN 5.2 Distortion.

### D-42 · A · ENTSCHIEDEN 2026-09-10 · Kettenregeln 3 bis 5 können mit gesperrten Positionen kollidieren
**Betrifft:** DESIGN 8, D-26.
**Problem:** Regel 2 pinnt gesperrte Module auf ihren Slot-Index, Regel 3 verlangt Time vor Delay und
Reverb. Ist Delay auf Index 0 gesperrt und Time ungesperrt, sind beide Regeln zusammen nicht erfüllbar.
Dasselbe gilt für `distPreFilter` und `delayPreReverb`, wenn eines der beiden Module gepinnt ist.
**Empfehlung:** **Locks gewinnen.** Regeln 3 bis 5 werden nur unter den ungesperrten Modulen erfüllt; ist
eine Regel wegen eines Locks unerfüllbar, entfällt sie für dieses Recipe. Begründung: die Sperre ist eine
ausdrückliche Nutzerentscheidung, die Reihenfolgeregel eine Vorliebe des Generators. Die Flags
`distPreFilter` und `delayPreReverb` werden trotzdem gewürfelt und gespeichert, damit sie beim Entsperren
wieder greifen.

**Entscheidung (2026-09-10):** **Locks gewinnen.** Die Kettenregeln 3 bis 5 werden nur auf ungesperrte Module angewandt; macht ein Lock
eine Regel unmöglich, wird sie für diesen Seed übersprungen. Einzige Ausnahme: Glue bleibt letztes Glied,
notfalls wird ein Lock auf seine Position ignoriert. → DESIGN 8.

> **Diese Entscheidung ist am 2026-09-13 umgekehrt worden (D-113).** Heute gilt das Gegenteil: die
> Reihenfolgeregeln schlagen das Lock, ein Lock hält seine Position nur, soweit die Regeln es zulassen.
> Wer hier aufhört zu lesen, hat den Stand von vor D-113. Die Ausnahme für Glue gilt unverändert.

### D-43 · B (Phase 6) · ENTSCHIEDEN 2026-09-10 · Loop-Wiedergabe bricht den Determinismus des Time-Moduls
**Betrifft:** DESIGN 11.1, 11.3.
**Problem:** 11.3 sagt, der Ringbuffer wird bei Loop-Sprüngen nicht geleert. Springt der Host von Takt 8
zurück auf Takt 1, enthält der Puffer Takt 8. Ein Repeat-Slot in Takt 1 liest also Material, das von der
Vorgeschichte abhängt. 11.1 verspricht aber „gleicher Seed, gleiche Samplerate, gleiche Songposition →
bitidentisch". Für das Time-Modul stimmt das bei Loop-Wiedergabe nicht.
**Anmerkung:** Das ist keine Schwäche der Umsetzung, sondern eine Eigenschaft jedes puffernden
Zeiteffekts; der Slot-Effekt verhält sich genauso. Beim Offline-Export tritt es nicht auf, weil linear
gerendert wird.
**Empfehlung:** Als Einschränkung in 11.1 notieren, parallel zur Noise-Einschränkung aus D-16, und im
Render-Determinismus-Test ausschließlich linear rendern.

**Entscheidung (2026-09-10):** Bis Phase 6 vertagt, wie vorgeschlagen.

### D-44 · B (Phase 5) · ENTSCHIEDEN 2026-09-10 · „Bypass = bitidentisch Dry" gilt für Distortion nicht
**Betrifft:** DESIGN 14 (Modul-Unit-Tests), 11.2.
**Problem:** 11.2 verlangt, dass die Distortion-Stufe **immer** durch den 4×-Oversampler läuft, im Bypass
mit Identitätsfunktion. Ein FIR-Up- und Downsampling ist aber nicht bitidentisch zum Eingang: die Filter
haben Durchlassbereichs-Welligkeit und ein Einschwingen. Das Testkriterium „Bypass = bitidentisch Dry" ist
für Distortion damit unerfüllbar.
**Empfehlung:** Kriterium zweistufig formulieren. Für alle Module außer Distortion bleibt es bitidentisch.
Für Distortion: Differenz zum Dry-Signal unter −80 dBFS nach Ablauf der Latenz. Das prüft dieselbe Sache
und ist erfüllbar.

**Entscheidung (2026-09-10):** Bis Phase 5 vertagt, Kriterium aber schon festgelegt: „Bypass = Dry innerhalb
−120 dBFS" statt bitidentisch.

**Vorbehalt, den ich in Phase 5 messen muss:** −120 dBFS könnte zu streng sein. Ein
Halbband-FIR-Equiripple hat Durchlassbereichs-Welligkeit; schon 0.01 dB Welligkeit entsprechen rund 0.1 %
Amplitudenfehler, also etwa −60 dBFS — sechzig dB über der Schwelle. Erreichbar wäre −120 dBFS nur mit
einem sehr langen Filter, was Latenz und CPU kostet. Ich messe den tatsächlichen Wert von
`juce::dsp::Oversampling` zu Beginn von Phase 5 und melde ihn, bevor die Schwelle in einen Test wandert.
Die Absicht des Kriteriums — der Oversampler darf im Bypass nicht hörbar färben — bleibt davon unberührt.

### D-45 · A · ENTSCHIEDEN 2026-09-10 · Die Klasse „Dreck" hat drei Mitglieder, also kann Dirty nie zwei davon haben
**Betrifft:** DESIGN 5 (Klassen-Spalte), 7.1, 7.3, D-05.
**Problem:** Character, Distortion und Noise teilen sich die Klasse „Dreck", und 7.3 lässt pro Klasse nur
ein Modul zu (Ausnahme nur Raum). Der Modus Dirty ist als „Character/Distortion hoch gewichtet"
beschrieben, kann aber konstruktionsbedingt immer nur **eines** von beiden enthalten. Die von mir in D-05
vorgeschlagenen Gewichte (Character 30, Distortion 30, Noise 22) konkurrieren damit um einen einzigen
Platz, und Dirty füllt die restlichen drei Plätze zwangsläufig mit Nicht-Dreck.

Dazu kommt, dass Noise in dieser Klasse sachlich schlecht sitzt: Character und Distortion formen den
vorhandenen Klang, Noise **addiert** eine Schicht (DESIGN 5.2: „Noise wird addiert, nicht gemischt").
Sie konkurrieren nicht um denselben Wahrnehmungsraum — 7.7 paart Noise folgerichtig auch mit Reverb, nicht
mit Distortion.

**Optionen:**
1. Noise bekommt eine eigene Klasse „Textur". Dreck behält Character und Distortion, weiter exklusiv.
   Dirty kann dann ein Sättigungsmodul **und** Noise haben, was dem Modus entspricht.
2. Dreck wird wie Raum zur Ausnahme: zwei Module erlaubt, mit gemeinsamem Drive-Budget.
3. So lassen.

**Empfehlung:** Option 1. Sie ist die kleinste Änderung, macht Dirty erst zu dem, was 7.1 beschreibt, und
lässt die Regel „ein Modul pro Klasse" unangetastet. Option 2 würde Character + Distortion stapeln, was
schnell over the top wird und dem Kernversprechen widerspricht.
**Achtung:** Diese Entscheidung ändert die Modulauswahl spürbar und muss vor der Golden-Datei fallen.

**Entscheidung (2026-09-10):** Angenommen, Noise bekommt die eigene Klasse **Textur**. Die beiden Prüfaufträge sind unten beantwortet.
→ DESIGN 5, 7.3, 7.7.

**Prüfauftrag 1: Weicht das Max-Module-Limit dadurch faktisch auf?** Nein. Die Klassen begrenzen die
Modulzahl auf höchstens ein Modul je Klasse, Raum ausgenommen — vorher 7 mögliche Module (Zeit, Dynamik,
Ton, Dreck, Bewegung, Raum × 2), jetzt 8. Das Limit war aber nie die bindende Schranke: `MaxModule` liegt
bei 3 bis 5, also weit darunter. Was sich ändert, ist die *Erreichbarkeit* der Obergrenze in Chaos: die
billigste Fünferkette kostet jetzt 95 statt 100 Punkte (Space 15 + Filter 20 + Character 20 + Noise 20 +
Delay 20), weil Character und Noise nicht mehr um denselben Platz konkurrieren. Bindend bleiben `MaxModule`
und das Budget. Wird empirisch mitgeprüft: in der Verteilungsstatistik darf die mittlere Modulanzahl pro
Modus nicht an die Obergrenze kleben.

**Prüfauftrag 2: Stimmen die Dämpfungspaare in 7.7 noch?** Nein, es fehlt eines. Noise kann jetzt neben
Distortion stehen, was vorher die gemeinsame Klasse ausschloss. Beide besetzen die oberen Mitten und Höhen:
Bitcrush und Foldback erzeugen breitbandigen Dreck, Vinyl und TapeHiss ebenso, und übereinander wird daraus
Matsch statt Charakter. **Neues Paar: Noise/Distortion.** Da Noise keinen Mix-Regler hat, greift wie in
D-11 festgelegt die Absenkung des Levels um 3 dB.

Nicht aufgenommen habe ich **Noise/Character**, obwohl auch diese Kombination neu möglich ist.
Bandsättigung mit Bandrauschen ist eine zusammengehörige Farbe und keine Konkurrenz, und beide sind per
Range mild (Character Drive 1–8 dB, Noise −40…−24 dBFS). Falls das beim Hören in Phase 5 doch stört, ist
es eine Zahl in einer Tabelle.

### D-46 · B (Phase 5) · ENTSCHIEDEN 2026-09-10 · Characters Downsample-Variante aliast außerhalb des Oversamplers
**Betrifft:** DESIGN 5.2 Character, 11.2.
**Problem:** Nur die Distortion-Stufe läuft laut 11.2 im Oversampler. Character hat aber eine Variante
„Downsample-mild" (10 % Gewicht), die per Definition Aliasing erzeugt, und Character kann durch die
gewürfelte Kettenreihenfolge irgendwo stehen.
**Optionen:** (1) Vor der Dezimierung ein Anti-Aliasing-Tiefpass, danach Halten — klingt trotzdem lo-fi,
aliast aber nicht. (2) Character in denselben Oversampler-Block wie Distortion legen. (3) Variante
streichen.
**Empfehlung:** Option 1. Sie kostet ein Filter, ändert die Latenz nicht und lässt die Kettenreihenfolge frei.

**Entscheidung (2026-09-10):** Bis Phase 5 vertagt, wie vorgeschlagen.

---

## Phase 2 — Befunde aus Generator, Dumps und Statistik (2026-09-10)

D-47 und D-48 sind Annahmen, die ich beim Bauen treffen musste. D-49 bis D-52 stammen aus dem Lesen der
20 Dumps und der Statistik über 10 000 Seeds pro Modus. Alle blockieren das Einfrieren.

### D-47 · A · ENTSCHIEDEN 2026-09-10 · Wie oft bekommt Time einen zweiten Slot?
**Betrifft:** DESIGN 5.2 Time.
**Problem:** „max. 2 Slots in Dirty/Chaos" sagt, wie viele erlaubt sind, nicht wie oft zwei vorkommen.
**Umgesetzt:** 50 % Chance auf einen Versuch, danach greift die Überlappungsregel aus D-40. Gemessen kommen
so in Dirty 33.8 % und in Chaos 40.7 % der Time-Recipes auf zwei Slots; die Differenz entsteht, weil zwei
Slots 45 bis 60 Punkte kosten und in Dirty öfter am Budget scheitern.
**Empfehlung:** 50 % beibehalten. Wirkt beim Lesen der Dumps nicht zu dicht.

**Entscheidung (2026-09-10):** Wahrscheinlichkeit fuer einen zweiten Time-Slot je Modus: **Subtle 0 %, Rhythmic 25 %, Dirty 25 %,
Chaos 40 %**. Das aendert die Regel aus DESIGN 5.2, die bisher „max. 1 Slot in Subtle/Rhythmic" sagte:
Rhythmic darf jetzt zwei Slots haben. DESIGN 5.2 ist entsprechend umformuliert.

### D-48 · A · ENTSCHIEDEN 2026-09-10 · Kopplungen wirken auf den Index, nicht auf den Wert
**Betrifft:** DESIGN 7.4, 7.7.
**Problem:** „Gate-Depth × 0.6" ist mehrdeutig. Depth liegt zwischen 35 und 85 %. Wörtlich genommen wäre
0.85 × 0.6 = 0.51, aber 0.35 × 0.6 = 0.21 — unterhalb des dokumentierten Minimums. Dasselbe gilt für jede
andere Kopplung und für „Noise-Level −4 dB".
**Optionen:** (1) Den **quantisierten Index** skalieren, also innerhalb der Range zum unteren Rand hin.
(2) Den Wert skalieren und unter das Range-Minimum laufen lassen. (3) Den Wert skalieren und am Minimum klemmen.
**Umgesetzt:** Option 1, einheitlich für alle Kopplungen und Dämpfungen; dB-Offsets werden in Indexschritte
umgerechnet (−4 dB auf einer 16-dB-Range sind ein Viertel der Schritte).
**Empfehlung:** Option 1 behalten. Sie bleibt in den dokumentierten Ranges, ist monoton und braucht kein
Klemmen. Nachteil: die Absenkung fällt schwächer aus als wörtlich gelesen.

**Entscheidung (2026-09-10):** Angenommen: Kopplungen skalieren den quantisierten Index, nicht den Wert. Der Wert darf nie unter das
dokumentierte Minimum fallen. Als Grundsatz in DESIGN 7.4 eingetragen, gilt fuer alle Kopplungen und
Daempfungen.

### D-49 · A · ENTSCHIEDEN 2026-09-10 · Jedes Recipe ist praktisch voll ausgereizt
**Betrifft:** DESIGN 7.2, 7.1.
**Befund aus der Statistik:** Die mittlere Modulzahl klebt an der Obergrenze.

| Modus | Obergrenze | Mittel | Anteil mit Maximum |
|---|---|---|---|
| Subtle | 3 | 2.98 | 98.0 % |
| Rhythmic | 4 | 3.93 | 92.9 % |
| Dirty | 4 | 3.90 | 90.6 % |
| Chaos | 5 | 5.00 | 99.7 % |

**Problem:** Der Auswahlalgorithmus aus 7.2 nimmt Module, bis MaxModule oder das Budget erschöpft ist. Ein
Abbruch vorher ist nicht vorgesehen, also gibt es ihn nicht. Ein Mensch benutzt aber auch mal nur zwei
Effekte. Das Budget bindet fast nie zuerst: in Chaos werden im Mittel 118 von 150 Punkten verbraucht, die
Modulzahl ist die einzige echte Schranke. Die Folge ist Gleichförmigkeit — die Sorte, die man in der
Statistik sofort sieht und beim Hören erst nach zwanzig Shuffles merkt.
**Optionen:**
1. Vor der Auswahl eine **Zielanzahl** ziehen, gewichtet je Modus, etwa Subtle 1×15 / 2×35 / 3×50,
   Rhythmic und Dirty 2×15 / 3×35 / 4×50, Chaos 3×10 / 4×30 / 5×60.
2. Nach jedem aufgenommenen Modul mit fester Wahrscheinlichkeit abbrechen.
3. So lassen.
**Empfehlung:** Option 1. Ein Zug mit eigenem `purpose`, ändert keine Regel und macht die Modi zusätzlich
dadurch unterscheidbar, wie voll sie typischerweise sind. Option 2 wäre schwerer zu steuern, weil die
Abbruchchance mit der Ziehreihenfolge interagiert.

**Entscheidung (2026-09-10):** Angenommen: Zielanzahl vorab ziehen, mit eigenem `purpose` direkt nach dem Swing und vor der Modulauswahl.
Verteilung: Subtle 1/2/3 = 15/45/40 %, Rhythmic und Dirty 2/3/4 = 25/45/30 %, Chaos 3/4/5 = 30/40/30 %.
Das Budget ist ab jetzt eine Obergrenze, kein Antrieb. Wird die Zielanzahl wegen Budget oder Klassen nicht
erreicht, ist das ein gueltiges Ergebnis; es wird nicht nachgefuellt. DESIGN 4.3 und 7.2 sind ergaenzt.

### D-50 · A · ENTSCHIEDEN 2026-09-10 · Noise ist im Modus Dirty das häufigste Modul
**Betrifft:** D-05 (Gewichte), D-45 (eigene Klasse).
**Befund:** In Dirty ist Noise mit 59.8 % aktiver als Character (44.6 %) und Distortion (44.5 %), obwohl es
mit 22 das kleinere Gewicht hat. Ursache ist die neue eigene Klasse: Character und Distortion teilen sich
mit zusammen 60 Gewicht **einen** Platz, Noise hat seinen eigenen. Das war der Zweck von D-45, aber die
Gewichte stammen aus der Zeit davor.
**Empfehlung:** Noise in Dirty von 22 auf **12** senken. Dann liegt es geschätzt bei rund 40 % und damit
unter den beiden Sättigungsmodulen, was der Beschreibung des Modus entspricht. Die anderen Modi sind nicht
betroffen (Subtle 6, Rhythmic 6, Chaos 20).

**Entscheidung (2026-09-10):** Angenommen: Noise in Dirty von 22 auf 12. Nachgemessen ueber 10 000 Seeds: Character 41.1 % und
Distortion 40.1 % gegen Noise 30.6 %. Die beiden Saettigungsmodule zusammen kommen damit auf 81 % gegenueber
31 % fuer Noise, das Ziel ist erreicht.

### D-51 · A · ENTSCHIEDEN 2026-09-10 · Ein Filter ohne Sweep wird als fast intensitätslos gemessen
**Betrifft:** DESIGN 7.6, D-10.
**Befund aus den Dumps:** `Filter Type LP · Cutoff 4018 Hz · Resonance 0.81 Q · Sweep 0 %` bekommt
Intensität **0.03**. Ein Tiefpass bei 1618 Hz kommt auf 0.05. Beide sind deutlich hörbar, teils das
auffälligste Glied der Kette.
**Problem:** D-10 misst Filter als Mittel aus Sweep und Resonance. Der Cutoff steht nicht in der Formel,
obwohl gerade er entscheidet, wie stark ein Filter eingreift. Ein Filter ohne Sweep erfüllt damit die
Kontrast-Regel immer und setzt sie außer Kraft, sobald ein Filter in der Kette ist — und Filter sind in
Subtle in 60.5 % der Recipes aktiv.
**Optionen:**
1. Cutoff aufnehmen: Intensität = Mittel aus Sweep, Resonance und **Cutoff-Eingriff**, wobei der Eingriff
   misst, wie weit der Cutoff ins Signal hineinragt (LP: je tiefer, desto stärker; HP: je höher, desto
   stärker; BP grundsätzlich hoch).
2. Filter aus der Kontrast-Regel herausnehmen, so wie Time.
3. So lassen.
**Empfehlung:** Option 1. Ohne sie misst die Regel etwas anderes als das, was sie verhindern soll.

**Entscheidung (2026-09-10):** Angenommen, es ist ein echter Fehler in D-10. Neue Formel: Intensitaet = 0.5 × Reichweite + 0.25 ×
Resonance + 0.25 × Sweep. Reichweite ist bei LP der Abstand des Cutoffs unter 20 kHz in Oktaven, bei HP der
Abstand ueber 20 Hz, beide durch 10 Oktaven normiert und auf 0 bis 1 begrenzt; BP liegt fest bei 0.6.

**Folgefehler, den die Aenderung aufgedeckt hat:** Die Kontrast-Regel skaliert Resonance und Sweep, kann die
Reichweite aber nicht skalieren — ein tieferer Tiefpass-Cutoff *verstaerkt* den Eingriff. Der Faktor
`0.35 / Intensitaet` traf das Ziel damit nicht mehr, und 2.5 % der Subtle-Recipes erfuellten die Regel weder
noch galten sie als uebersprungen. Behoben durch einen Sockelbegriff: ein Modul ist nur Kandidat, wenn sein
Sockel unter 0.35 liegt, und der Faktor rechnet ueber dem Sockel als
`(0.35 − Sockel) / (Intensitaet − Sockel)`. Danach sind Rhythmic, Dirty und Chaos zu 100 % erfuellt und
Subtle zu 85.4 % erfuellt plus 14.6 % uebersprungen, was genau dem Anteil der Ein-Modul-Recipes entspricht.

Die Antwort auf die Nachfrage nach weiteren Modulen mit demselben Problem steht in D-53.

### D-52 · A · ENTSCHIEDEN 2026-09-10 · Die Grain-Länge kann länger sein als der Slot
**Betrifft:** DESIGN 5.2 Time, D-15.
**Befund aus den Dumps:** `slot 1: Repeat at beat 4.75, length 1.000 beats`. Der Slot reicht von Beat 4.75
bis zum Taktende, dauert also eine Sechzehntel. Ein Ein-Beat-Grain passt da nicht hinein: es wird ein Sprung
zurück gespielt, aber nichts wiederholt sich. „Repeat 1/4" tut dann nicht, was der Name verspricht.
**Empfehlung:** Die Länge wird nur aus den Werten gezogen, die in die Slot-Dauer passen — aber nur für die
Modi, die **innerhalb** des Slots loopen: Repeat, Stutter, Scratch. Reverse, HalfSpeed und TapeStop lesen
den Puffer einmal durch; dass man dabei nur einen Teil eines längeren Segments hört, ist genau ihre Wirkung,
und TapeStop darf laut D-15 ohnehin in den nächsten Takt hineinlaufen.

Die erste Fassung des Fixes filterte alle Modi und war damit zu breit: Reverse und HalfSpeed haben als
kürzeste Länge eine Viertel, in einem Sechzehntel-Slot passt also nichts, und der Rückfall auf den kürzesten
Wert hätte 310 von 1955 geprüften Slots weiterhin überstehen lassen. Mit der Einschränkung auf die drei
loopenden Modi tritt der Fall nicht mehr auf, weil deren kürzeste Länge eine Sechzehntel ist und damit in
jeden möglichen Slot passt.

Beide Slot-Positionen werden jetzt vor den Längen gezogen, damit die Slot-Dauer feststeht. Da jedes Feld
seinen eigenen `purpose` hat, ändert die neue Ziehreihenfolge keinen Wert, der nicht absichtlich gefiltert
wird.
**Umgesetzt:** ja, weil es ein klarer Fehler ist und keine Geschmacksfrage. Rückgängig zu machen, falls du
anders entscheidest.

**Entscheidung (2026-09-10):** Als Fehlerbehebung angenommen, inklusive der Einschraenkung auf die drei loopenden Modi.

### D-53 · A · ERLEDIGT · Dieselbe Schwäche wie D-51 steckt in Distortion
**Betrifft:** DESIGN 7.6, D-10. Antwort auf die Nachfrage zu D-51: „Schau, ob andere Module dasselbe
Problem haben — überall dort, wo ein Modul über einen Frequenz- statt einen Mix-Parameter wirkt."

Ich habe alle zehn Module durchgesehen. Ein Fall ist so deutlich wie der Filter, drei sind Randfälle.

**Der deutliche Fall: Distortion mit Bitcrush.** Die Intensität misst Mix und Drive. Für Bitcrush ist Drive
aber fast bedeutungslos — zerstörerisch sind **Bits** (6–12) und **Rate** (Downsample 2–8), und beide stehen
nicht in der Formel. Ein Bitcrush mit 6 Bit und Faktor 8 bei niedrigem Drive wird als leise eingestuft und
kann so als das ruhige Element gelten, obwohl er das lauteste Glied der Kette ist. Dasselbe Muster wie beim
Filter: der Parameter, der die Stärke bestimmt, ist nicht der, der gemessen wird.
**Empfehlung:** Für Bitcrush die Intensität aus Mix und einem Zerstörungsmaß bilden, das Bits und Rate
zusammenfasst — etwa `0.5 × (1 − (Bits−6)/6) + 0.5 × (Rate−2)/6`. Für die übrigen vier Varianten bleibt
Drive der Kennwert. RingMod braucht nichts: seine Frequenz bestimmt die Klangfarbe, nicht die Stärke.

**Randfall Space.** Gemessen werden Mix und Pan amount. **Width** (100–140 %) ist ebenfalls hörbar, geht
aber nicht ein. Wirkung gering, weil beide Parameter meist zusammen groß oder klein ausfallen.

**Randfall Modulation.** Gemessen werden Mix und Depth. **Feedback** (0–30 %) macht Phaser und Flanger
deutlich schärfer und fehlt in der Formel.

**Randfall Reverb.** Gemessen werden Mix und Decay. **Size** fehlt, korreliert aber stark mit Decay.

**Kein Problem:** Gate (Depth ist die Stärke), Noise (Level ist die Stärke), Delay (Feedback ist die
Stärke), Character (Drive ist die Stärke für alle vier Varianten), Time (kann die Schwelle ohnehin nicht
erreichen), Glue (nicht Teil der Regel).

**Empfehlung insgesamt:** Nur den Distortion-Fall beheben. Die drei Randfälle würden die Formel
verkomplizieren, ohne dass die Statistik oder die Dumps darauf hindeuten, dass sie in der Praxis stören.
Wenn sie beim Hören in Phase 5 auffallen, sind es Zahlen in einer Tabelle.

### D-54 · B (Phase 5) · ERLEDIGT · Sind Bitcrush-Bits und Downsample-Rate ganzzahlig?
**Betrifft:** DESIGN 5.2 Distortion.
**Befund aus den Dumps:** `Type Bitcrush · Drive 11.1 dB · Bits 8.42 bit · Rate 2.68 x`. DESIGN gibt
„Bits 6–12" und „Rate Downsample-Faktor 2–8" an, ohne zu sagen, ob Zwischenwerte erlaubt sind. Beides ist
umsetzbar — gebrochene Bittiefe heißt einfach 2^8.42 Quantisierungsstufen, gebrochene Dezimierung braucht
Interpolation — aber es ist eine Entscheidung, keine Selbstverständlichkeit.
**Optionen:** (1) Beide ganzzahlig, also Bits 6…12 und Rate 2…8 als Auswahllisten. (2) Bits ganzzahlig,
Rate gebrochen. (3) Beide gebrochen wie jetzt.
**Empfehlung:** Option 1. Ganzzahlige Bittiefen klingen charakteristisch, gebrochene liegen klanglich
dazwischen, ohne etwas hinzuzufügen, und eine gebrochene Dezimierung kostet Interpolation im Audio-Pfad.
Betrifft nur die Anzeige und den Applier, nicht die Generator-Logik, kann also bis Phase 5 warten.

---

## Phase 2 — Befunde des Nutzers aus den 20 Rezepten (2026-09-10)

Der Nutzer hat F-1 bis F-7 gemeldet. Zwei davon sind keine Fehler, das Ergebnis der Messungen steht unten.

### D-55 · A · ENTSCHIEDEN 2026-09-10 · Chorus hat keinen Feedback-Parameter (F-1)
**Prüfung:** Der Wert wird gezogen und **nicht benutzt**. Er verschiebt nichts, weil jeder Parameter seinen
eigenen `purpose` hat; die anderen Werte sind mit und ohne diesen Zug identisch. Er stand aber im Listing,
und das war falsch.
**Entscheidung:** Feedback erscheint bei Chorus nicht mehr im Listing und wird auch im Panel nicht angezeigt.
Gezogen wird er weiterhin — aus demselben Grund, aus dem DESIGN 4.2 für jedes Modul immer eine Einstellung
bereithält: stellt der Nutzer den Typ per Override auf Phaser, liegt ein passender Wert schon bereit. Falls
du das anders willst, ist es eine Zeile: dann bleibt das Feld für Chorus auf 0.

### D-56 · A · ENTSCHIEDEN 2026-09-10 · TapeStop-Bremsdauer als Anteil der Slot-Dauer (F-3)
**Befund:** `TapeStop at beat 4.75, brake 452 ms` bei einer Slot-Dauer von 125 ms bei 120 BPM. D-15 sagte
zwar „Bremsdauer > Slot-Dauer wird geclampt", aber Clampen wirft Information weg und war ohnehin nicht
umgesetzt.
**Entscheidung:** Die Bremsdauer wird als **Anteil der Slot-Dauer, 0.25 bis 1.0**, gewürfelt, nicht in
Millisekunden. Damit passt sie bei jedem Tempo, und der Generator braucht das BPM nicht zu kennen. DESIGN 5.2
ist geändert, der Clamp aus D-15 entfällt.

**Durchsicht der übrigen Zeitparameter** (Nachfrage aus F-3): Nur dieser eine Fall lief gegen eine
Notenwert-Dauer.

| Parameter | Bewertung |
|---|---|
| Time Smooth 2–15 ms | unkritisch. Der kürzeste Slot ist eine Sechzehntel, bei 174 BPM noch 86 ms |
| Reverb Predelay 0–60 ms | absolut gemeint, an keine Notenlänge gebunden |
| Modulation Rate free 0.1–2 Hz | absolut gemeint |
| Noise Density 0.2–3 /s | absolut gemeint |
| Glue Lookahead 1 ms, Autogain 400 ms | absolut, feste Werte |
| Parameter-Glättung 20 ms | absolut, fester Wert |
| Gate/Filter/Space Smooth | schon als Anteil der Zykluslänge definiert, also das Muster, das F-3 verlangt |

### D-57 · A · ENTSCHIEDEN 2026-09-10 · F-2 ist kein Fehler, sondern Anzeigerundung
**Messung** über 12 000 Seeds, 2784 Modulation-Instanzen:

| Größe | Verschiedene Werte |
|---|---|
| Depth | 851 |
| Feedback | 842 |
| Spread | 849 |
| Mix | 826 |
| (Type, Rate, Depth, Feedback) | **2782 von 2784 Instanzen** |

Die häufigste Kombination kommt zweimal vor. Keine Purpose-Kollision, keine zu grobe Quantisierung.

Die beiden gemeldeten Rezepte hatten Depth-Indizes **666 und 676** und Feedback-Indizes **698 und 675** —
verschiedene Werte, die auf ganze Prozent gerundet beide als „38 %" und „20 %" erschienen. Die beiden Seeds
unterscheiden sich nur in den zwei Modus-Bits, weil das `sample`-Werkzeug absichtlich dieselben unteren
30 Bit über alle vier Modi wiederverwendet, damit man Modi vergleichen kann. Das machte die Kollision
wahrscheinlicher zu *sehen*, ohne dass eine vorlag.
**Entscheidung:** Kein Eingriff in den Generator. Das Listing zeigt Prozentwerte jetzt mit einer
Nachkommastelle, damit ein Unterschied von wenigen Indexschritten sichtbar bleibt.

### D-58 · A · ENTSCHIEDEN 2026-09-10 · F-4 ist kein Fehler
**Messung** über 12 000 Seeds, 4999 Filter-Instanzen: Sweep ist in **34.9 %** der Fälle exakt null, die
Spezifikation nennt 35 %. Die fünf von sechs in der Stichprobe waren Zufall.
**Entscheidung:** Kein Eingriff.

### D-59 · A · ENTSCHIEDEN 2026-09-10 · Noise-Obergrenze, Kettenposition und Space-Raten
Drei angenommene Befunde ohne offene Fragen, hier nur zur Nachvollziehbarkeit:
- **F-5:** Vinyl und StaticBurst enden bei −32 dBFS, TapeHiss, Pink und Radio bleiben bei −40…−24. Umgesetzt
  als typabhängige Range, wie schon beim Filter-Cutoff und beim Reverb-Decay.
- **F-6:** Noise steht nach Distortion und nach Character, in Chaos entfällt die Regel. Als Regel 3a in
  DESIGN 8 eingetragen.
- **F-7:** Space würfelt die Rate nur aus 1/2, 1/4, 1/8. Eine über 7.5 abgeleitete Rate wird per nächstem
  Periodenabstand in diese Menge zurückgeholt, sonst hätte die Verwandtschaftsregel die Einschränkung
  unterlaufen.

### D-60 · A · ENTSCHIEDEN 2026-09-10 · Zwei Fehler beim Umsetzen von F-6 und F-7
Beim Nachmessen über 20 000 Rezepte hielten die beiden gerade eingebauten Regeln nicht. Beide Ursachen sind
festgehalten, weil sie eine allgemeine Lehre enthalten.

**Kettenregel 4 hob Regel 3a wieder auf.** Die Reihenfolgeregeln wurden nacheinander je einmal angewandt.
Stand `distPreFilter` auf aus, tauschte die Regel „Filter vor Distortion" die beiden — und schob Distortion
damit hinter Noise, was Regel 3a gerade verboten hatte. 36 von 20 000 Rezepten waren betroffen, alle mit dem
Muster `filter > noise > distortion`. Behoben, indem alle Regeln als Menge gesammelt und **bis zum
Fixpunkt** angewandt werden. Die Regeln bilden einen gerichteten azyklischen Graphen, das Verfahren
terminiert also.

**Die TapeStop-Einschränkung ersetzte Spaces Rate-Menge statt sie zu schneiden.** Ist TapeStop oder Scratch
aktiv, dürfen Shaper keine Periode unter 1/8 haben. Der Code setzte dafür die Rate-Gewichte auf die
eingeschränkte Liste — und überschrieb damit die Einschränkung aus F-7, dass Space nur 1/2, 1/4 und 1/8
kennt. 21 Rezepte kamen so auf 1/8D oder 1/4T. Behoben durch Schnittmenge statt Ersetzung.

**Lehre:** Eine Einschränkung, die eine Wertemenge *ersetzt*, löscht jede andere Einschränkung auf derselben
Menge. Und eine Reihenfolgeregel, die einmal angewandt wird, gilt nur, wenn keine spätere Regel dieselben
Module berührt. Beides fiel erst in der Messung über 20 000 Rezepte auf, nicht in den 20 Dumps.

---

## Phase 3 — Amount-Neutralwerte und Filter (2026-09-10)

### D-61 · A · ERLEDIGT · Die Neutralwert-Tabelle in 9.1 ist unvollständig, und einer der Einträge kippt
**Betrifft:** DESIGN 9.1. Antwort auf die Fragen A und C.

**Frage A: Amount 0 bei einem Modul, dessen Mix schon 0 ist.** Kein Problem, und aus dem Generator heraus
tritt der Fall nicht auf. `lerp(0, 0, amount) = 0` für jedes Amount. Wichtiger ist, dass kein gewürfelter
Mix je 0 wird: die Kontrast-Regel skaliert den **Index** auf 0, und Index 0 ist das Range-*Minimum*, bei
Delay also 12 % und nicht 0 %. Ein Mix von 0 kann nur aus einem Override kommen, und dort ist er stabil.

**Frage C: Neutralwert für Tone.** Er fehlt, und er ist **0**, nicht die Range-Mitte. Tone ist ein Tilt um
1 kHz; 0 heißt flach. Character −3…+3 und Distortion −6…+3 sind beide asymmetrisch, die Mitte wäre also
sogar eine Absenkung bzw. Anhebung. Dasselbe gilt für Noise-Tone (−6…+6).

**Der Eintrag, der kippt: Space Width.** 9.1 listet „Depth, Sweep, Pan amount → 0" und schweigt zu Width.
Width 0 bedeutet **Mono** — das ist nicht neutral, sondern der stärkste Eingriff, den das Modul kann. Der
Neutralwert ist **100 %**. Wörtlich nach Tabelle wäre Amount 0 bei aktivem Space also ein Mono-Schalter.

**Vollständige Einteilung.** Jeder Parameter fällt in genau eine von drei Klassen:

| Klasse | Verhalten bei Amount → 0 | Parameter |
|---|---|---|
| **skaliert zum Neutralwert** | interpoliert | Mix (alle, Neutral 0) · Gate Depth 0 · Filter Cutoff LP→20 kHz, HP→20 Hz · Filter Resonance→0.7 · Filter Sweep 0 · Character/Distortion Drive 0 dB · Character Age 0 · Tone 0 (alle drei Module) · Noise Level →−80 dB (D-27) · Space Pan amt 0 · **Space Width 100 %** · Modulation Depth 0 · Modulation Feedback 0 · Delay Feedback 0 · Reverb Mix 0 |
| **unverändert** | bleibt stehen | alle Zeit- und Raumgrößen: Rate, Time, Position, Length, Every, Size, Decay, Predelay, Density, Freq, Rate free, Swing |
| **wirkungslos bei Neutral** | braucht keinen Neutralwert | Shape, Curve, Duty, Steps, Phase, Smooth (der modulierte Parameter ist schon 0) · Modulation Spread, Type, Sync · Delay Lo/Hi cut, Ping pong (nur mit Feedback hörbar) · Reverb Type, Damping · Distortion Bits, Rate, Pre/Post · Noise Type, Follow · Character Type · Time Speed, Smooth, Mode |

**Glue** hat keinen Seed-Parameter (D-08); Amount berührt es nicht. Limiter und Autogain laufen bei jedem
Amount, auch bei 0. Das ist Absicht: der Limiter ist ein Sicherheitsnetz, kein Effekt.

**Empfehlung:** Tabelle in 9.1 durch die Einteilung oben ersetzen. Die dritte Klasse ausdrücklich benennen,
sonst sucht man später Neutralwerte für Parameter, die keine brauchen.

### D-62 · A · ERLEDIGT · Ein Bandpass wird durch Verschieben des Cutoffs nie neutral
**Betrifft:** DESIGN 9.1, 9.3. Antwort auf Frage B.

**Befund:** Die Tabelle sagt für BP „Cutoff unverändert, Q → 0.7". Das ist kein neutraler Zustand. Ein
Bandpass mit Q 0.7 bei 1 kHz dämpft eine Oktave daneben immer noch um etwa 5 dB und zwei Oktaven daneben um
über 10 dB. Bei Amount 0 wäre ein BP-Filter also weiter deutlich hörbar, während jedes andere Modul stumm
ist. Für LP und HP funktioniert der Trick, weil 20 kHz bzw. 20 Hz außerhalb des Nutzbereichs liegen; ein
Bandpass hat keine solche Position, denn er ist an *jedem* Cutoff ein Bandpass.

**Ein Parallelpfad ist keine Lösung.** Genau deshalb hat der Filter laut 9.3 keinen Mix: dry gegen gefiltert
zu mischen erzeugt Kammfilter-Färbung.

**Es gibt aber einen phasenkohärenten Weg.** Der TPT-SVF berechnet Hoch-, Band- und Tiefpass gleichzeitig,
und für `R = 1/(2Q)` gilt exakt

```
HP + 2R · BP + LP = Eingang
```

Der Eingang ist also eine **Linearkombination der Filterausgänge selbst**. Mischt man die Ausgänge mit
`(a_HP, a_BP, a_LP)`, dann ist `(0,1,0)` der reine Bandpass und `(1, 2R, 1)` bitgenau der Eingang. Amount
interpoliert zwischen beiden. Das ist kein zweiter Signalpfad, sondern eine andere Gewichtung derselben
Zustandsvariablen — es gibt nichts, was kammfiltern könnte.

**Optionen:**
1. Nur für BP: Ausgangsgewichte von `(0,1,0)` nach `(1,2R,1)` interpolieren, Cutoff unverändert wie in der
   Tabelle. LP und HP behalten die Cutoff-Interpolation.
2. Für alle drei Typen: Cutoff-Interpolation **und** Gewichts-Interpolation. Dann ist Amount 0 bei jedem
   Typ bitgenau der Eingang, nicht nur „praktisch neutral".
3. BP aus der Amount-Skalierung herausnehmen und stattdessen bei Amount 0 hart auf Bypass schalten.

**Empfehlung:** Option 2. Ein Mechanismus für alle drei Typen ist einfacher zu erklären als zwei, Amount 0
ist damit exakt neutral statt nur fast, und die Cutoff-Interpolation bleibt als das, was musikalisch
„weniger Filter" bedeutet. Option 3 würde bei Amount 0.01 auf 0 springen.

**Nebenbefund:** Auch LP bei 20 kHz ist nicht exakt neutral. Bei 44.1 kHz Samplerate liegt 20 kHz kurz
unter Nyquist; der TPT-Präwarp `g = tan(π·fc/fs)` wird dort sehr groß, und die Dämpfung bei 15 kHz liegt
noch bei etwa 0.3 dB. Hörbar ist das nicht, messbar schon. Mit Option 2 verschwindet auch das.

### D-63 · A · ERLEDIGT · Die acht Shape-Archetypen brauchen konkrete Formeln
**Betrifft:** DESIGN 6. Das Filter braucht die Kurve für den Sweep, also muss die Bibliothek jetzt stehen.
DESIGN 6 beschreibt die acht Archetypen in Prosa („Sidechain-Pump", „zwei kurze Dips"), gibt aber keine
Formeln. Da die Kurve mitbestimmt, wie ein Seed klingt, gehört sie festgeschrieben.

Alle Kurven auf der Phase `p ∈ [0,1)`, Ergebnis in `[0,1]`, `c` = Curve 0.6–1.8, `d` = Duty 0.25–0.60,
`n` = Steps 3 oder 4:

| Shape | Formel | Bemerkung |
|---|---|---|
| RampDown | `pow(1 − p, c)` | beginnt offen, fällt ab — der Sidechain-Pump |
| RampUp | `pow(p, c)` | Swell |
| Pulse | `p < d ? 1 : 0` | harter Block, Duty steuert die Breite |
| Sine | `0.5 + 0.5·cos(2πp)` | beginnt bei 1, Minimum bei 0.5 |
| Staircase | `1 − floor(p·n)/(n−1)` | fällt in `n` gleichen Stufen |
| DoubleHit | `1` minus zwei erhobene Kosinus-Dips bei 0.25 und 0.75, Breite `d/2` | zwei kurze Dips |
| Offbeat | `frac(2p) ≥ 0.5 ? 1 : 0` | zwei Pulse pro Zyklus, auf den Achtel-Offbeats |
| Swing | `0.5 + 0.5·cos(2π(p − 1/3))` | Sine mit ungerader Phasenlage |

Gebaked als 256-Punkt-Tabelle mit linearer Interpolation (DESIGN 6). Der Exponent `c` wirkt nur auf die
beiden Rampen; bei den übrigen Archetypen wäre er entweder wirkungslos (Pulse, Offbeat) oder würde die
Form unkenntlich machen (Sine, Swing).
**Entscheidung (2026-09-10):** Freigegeben mit zwei Änderungen:
- **Offbeat war invertiert.** `frac(2p) ≥ 0.5` legte den Puls auf die Offbeats, also genau dorthin, wo ein
  Offbeat-Gate schließen soll. Richtig ist `frac(2p) < 0.5`: offen auf dem Beat, geschlossen dazwischen.
- **Swing bei einem Sechstel statt einem Drittel.** Ein Drittel ist eine volle Triole und liest sich als
  Taktverschiebung, nicht als Groove. `0.5 + 0.5·cos(2π(p − 1/6))` liegt auf der Höhe eines leichten
  Shuffle und passt zum globalen Swing-Bereich von 0–18 %.

Alles Übrige übernommen, einschließlich der Festlegung, dass Curve nur auf die beiden Rampen wirkt. Die
Rücksprungflanke der nicht-zyklischen Shapes bleibt, sie gehört zu einem LFO. → DESIGN 6.

### D-64 · A · ENTSCHIEDEN 2026-09-10 · Sweep ist symmetrisch mit voller Tiefe je Seite
**Betrifft:** DESIGN 5.2 Filter, D-29.1, D-51.
**Entscheidung des Nutzers:** symmetrisch um den gewürfelten Cutoff, damit der gewürfelte Wert der
Mittelwert bleibt und die Intensitätsformel aus D-51 weiter stimmt.

**Achtung, das ändert die Spanne:** Die vom Nutzer genannten Zahlen (1258 Hz mit vollem Sweep →
545–2900 Hz) entsprechen **±1.2 Oktaven**, also einer Spanne von 2.4 Oktaven. D-29.1 hatte
„bipolar, ±halbe Sweep-Tiefe" notiert, also ±0.6 Oktaven und eine Spanne von 1.2 Oktaven. Umgesetzt sind
die genannten Zahlen, ±volle Tiefe; D-29.1 ist damit überholt. Falls doch ±0.6 gemeint war, ist es eine
Konstante.

Die Shape liefert `[0,1]`; die Modulation ist `fc = base · 2^((shape·2 − 1) · depthOctaves)`. Der gewürfelte
Cutoff entspricht damit Shape 0.5.

### D-65 · A · ENTSCHIEDEN 2026-09-10 · Cutoff-Klemme nach der Modulation, Koeffizienten alle 16 Samples
**Betrifft:** DESIGN 5.2 Filter.
**Entscheidung des Nutzers:** Klemme auf 20 Hz bis 0.45 × Samplerate, **nach** der Modulation. Klemmte man
den Basis-Cutoff davor, verschöbe die Samplerate die gesamte Sweep-Range; so wird nur der Extremwert
begrenzt und die musikalische Absicht bleibt erhalten.

**Nachgerechnet:** Mit den dokumentierten Ranges und ±1.2 Oktaven greift die Klemme bei 44.1 kHz **nie**.

| Typ | Basis-Range | moduliert | Klemme 20 Hz … 19845 Hz |
|---|---|---|---|
| LP | 800–8000 Hz | 348–18379 Hz | innerhalb |
| HP | 60–600 Hz | 26–1378 Hz | innerhalb |
| BP | 300–3000 Hz | 131–6892 Hz | innerhalb |

Derselbe Seed klingt damit bei 44.1, 48 und 96 kHz gleich; die Klemme ist ein Sicherheitsnetz gegen
Overrides und wird als solches getestet.

Koeffizientenrate: `g` alle 16 Samples neu, dazwischen linear interpoliert, wie vorgeschlagen.

### D-66 · A · ENTSCHIEDEN 2026-09-10 · Delayzeit wird gezogen, aber höchstens 15 % pro Sekunde
**Betrifft:** DESIGN 5.2 Delay. Steht nirgends.
**Entscheidung des Nutzers:** Bei Tempowechsel wird die Delayzeit geglättet, nicht hart umgesetzt — der
Tape-artige Pitch-Effekt ist gewollt. Begrenzt auf **maximal 15 % Zeitänderung pro Sekunde**; darüber wird
umgeschaltet statt gezogen. Sonst dauerte ein Sprung von 90 auf 174 BPM eine halbe Minute.

Umsetzung: die Zielzeit wird pro Block aus dem BPM berechnet, die tatsächliche Zeit folgt ihr mit einer
Rampe, deren Steigung auf 15 % der aktuellen Zeit pro Sekunde begrenzt ist. Ist die Abweichung so groß, dass
die Rampe länger als 2 Sekunden bräuchte, wird direkt umgeschaltet — dann ist es ohnehin ein Sprung und kein
Ziehen.

### D-67 · A · ENTSCHIEDEN 2026-09-10 · DC-Blocker im Rückkopplungszweig, vor den Filtern
**Betrifft:** DESIGN 5.2 Delay. Steht nirgends.
**Entscheidung des Nutzers:** DC-Blocker vor Lo cut und Hi cut, damit sich Gleichspannung nicht über die
Wiederholungen aufsummiert.

**Gemessen.** Kurzer Gleichspannungsstoß von 0.5, danach Stille, Feedback 0.9, gemessen als Mittelwert der
zweiten Hälfte des Ausgangs — also nur, was mehrfach durch die Schleife gelaufen ist:

| Konfiguration | Rest-Gleichspannung |
|---|---|
| weder Blocker noch Lo cut | **0.1156** |
| nur DC-Blocker | −0.0143 |
| nur Lo cut | 2.4 · 10⁻⁷ |
| beide | ≈ 0 |

**Ergebnis:** Der DC-Blocker funktioniert und senkt die Rest-Gleichspannung um den Faktor 8. Der Lo cut
senkt sie um den Faktor 500.000. In der Auslieferungskonfiguration ist der Blocker damit Versicherung,
keine Notwendigkeit — die Begründung „sonst summiert sich das über zwanzig Wiederholungen auf" trifft nur
zu, wenn der Lo cut fehlt. Er bleibt eingebaut, weil er nichts kostet und die Absicht klar ist.

**Zwei Fehler in der Probe, bevor sie das gemessen hat.** Zuerst maß sie den Mittelwert des Ausgangs bei
dauerhaftem Offset am Eingang — aber der Ausgang trägt den Eingangs-Offset einmal durch die Linie,
unabhängig davon, was im Rückkopplungszweig steht; beide Konfigurationen lasen 0.100. Und sie versuchte
den Lo cut durch Verschieben auf 1 Hz abzuschalten, was ihn nur langsamer macht: ein einpoliger Hochpass
hat bei Gleichspannung bei *jeder* Grenzfrequenz die Verstärkung null. Der Lo cut braucht dafür einen
eigenen Schalter, den es jetzt gibt.

### D-68 · A · ENTSCHIEDEN 2026-09-10 · Delay-Puffer auf 4 Sekunden dimensioniert
**Betrifft:** DESIGN 5.2 Delay.
Der längste Notenwert ist 1/2, also zwei Viertel. Bei 30 BPM sind das 4 Sekunden, bei 20 BPM 6. Ein Puffer
für jedes vom Host erlaubte Tempo ist nicht dimensionierbar, weil die Clock BPM bis 1 zulässt.
**Entscheidung:** Puffer auf **4 Sekunden** je Kanal, Zeit darauf geklemmt. Unter etwa 30 BPM greift die
Klemme bei der Einstellung 1/2, bei kürzeren Notenwerten entsprechend später. Bei 96 kHz und Stereo sind das
rund 3 MB, alles in `prepare` belegt.

### D-69 · A · ENTSCHIEDEN 2026-09-10 · Reihenfolge im Glue: Width, Autogain, Limiter
**Betrifft:** DESIGN 5.2 Glue. Stand nirgends.
**Entscheidung des Nutzers:** **Width → Autogain → Limiter.** Käme Width nach dem Limiter, könnte die
M/S-Verbreiterung den Ceiling wieder überschreiten: Width verstärkt das Seitensignal, und die Summe aus
Mitte und verstärkter Seite kann den Spitzenwert über die Grenze heben, die der Limiter gerade
durchgesetzt hat. Der Autogain steht dazwischen, weil er den Pegel angleicht, den der Limiter dann
begrenzt — umgekehrt würde er gegen ein bereits begrenztes Signal messen und die Korrektur wäre
systematisch zu klein. In DESIGN 5.2 eingetragen.

### D-70 · A · ERGEBNIS · Die Autogain-Anhebung stößt schon jetzt in 9.5 % der Seeds an die Grenze
**Betrifft:** DESIGN 5.2 Glue, D-18. Ergebnis der Messung aus TASKS Phase 3.

Gemessen über die 200 Golden-Seeds, 20 Sekunden je Seed, transientenreiches Signal aus Kicks,
Snare-Bursts und einem Pad. **Nur Filter, Delay und Glue sind gebaut**, also enthalten 121 der 200 Recipes
überhaupt ein wirksames Modul; die übrigen 79 laufen praktisch trocken durch.

| Größe | Wert |
|---|---|
| Korrektur, Minimum | −3.82 dB |
| Korrektur, 5. Perzentil | −0.04 dB |
| Korrektur, Median | **+0.36 dB** |
| Korrektur, 95. Perzentil | +6.00 dB |
| Korrektur, Maximum | +6.00 dB |
| **an der +6-dB-Grenze** | **19 von 200 = 9.5 %** |
| innerhalb 0.5 dB der Grenze | 22 von 200 = 11 % |
| an der −9-dB-Grenze | 0 von 200 = 0 % |

**Befund:** Der Median liegt bei +0.36 dB, die Kette ist also im Normalfall pegelneutral. Aber die
**Anhebung** sättigt bereits in fast jedem zehnten Seed, die **Absenkung** in keinem einzigen. Die Ursache
ist der Filter: ein Tiefpass bei 800 Hz nimmt einem Drumloop den größten Teil der Energie, der Autogain
will mehr als +6 dB und bleibt an der Grenze stehen.

**Warum das jetzt zählt:** Von den elf Modulen sind drei gebaut, und ausgerechnet die, die den Pegel am
stärksten senken, fehlen noch. Das Gate senkt den Effektivwert per Definition (Depth 35–85 % als dB-Tiefe),
Time schneidet Material heraus, Noise addiert nur. Mit dem Gate wird die Anhebung deutlich häufiger
sättigen als in 9.5 % der Fälle.

**Optionen:**
1. So lassen. Die Grenze ist ein Sicherheitsnetz, und dass sie greift, heißt nur, dass die Kette leiser ist
   als das Dry — was bei einem starken Tiefpass richtig ist.
2. Die Anhebungsgrenze erhöhen, etwa auf +9 dB, damit ein Filter vollständig kompensiert wird.
3. Den Filter aus dem Autogain-Vergleich herausnehmen, also den Effektivwert bandbegrenzt messen.
4. Nach dem Bau von Gate und Time erneut messen und dann entscheiden.

**Empfehlung:** Option 4, mit Neigung zu Option 1. Dass ein Tiefpass leiser macht, ist kein Fehler, und
+6 dB zurückzugeben ist schon viel. Aber die Entscheidung sollte auf der vollständigen Kette fallen, nicht
auf einem Drittel davon. Die Messung ist als Test hinterlegt und wird nach jedem weiteren Modul wiederholt.

**Nebenbefund Limiter:** Die harte Sicherungsklemme hinter dem Limiter griff 50-mal über alle 200 Seeds,
und die größte Überschreitung betrug 2.2 · 10⁻¹⁶ des Ceilings — ein Double-Epsilon. Das ist Rundung, kein
Regelfehler; der Regelweg hält den Ceiling. Der Test prüft deshalb die Größe der Überschreitung und nicht
mehr die Anzahl.

### D-71 · A · OFFEN · Der Reverb erfüllt zwei von drei Kriterien, der dritte fehlt knapp
**Betrifft:** DESIGN 5.2 Reverb, D-19, TASKS Phase 3.

Die drei Kriterien standen vor dem ersten Anlauf fest (DSP_NOTES 5.5), damit „klingt nicht sauber"
entscheidbar ist. Gemessen an der Impulsantwort bei 48 kHz, Size 0.6, Decay 2 s, Damping 0.5:

| Anlauf | Topologie | Scheitelfaktor nach 80 ms (Ziel < 6) | Spektrale Flachheit (Ziel > 0.15) | Ausklang |
|---|---|---|---|---|
| 1 | Dattorro-Plate, 4 Abgriffe | 9.13 | 0.458 | 3 s eingestellt → 1.24 s gemessen |
| 2 | Dattorro, Decay korrigiert, 7 Abgriffe | 11.05 | 0.542 | 3 s → 4.41 s |
| 3 (Notlösung) | Schroeder-Moorer, 8 Kämme + 4 Allpässe | **6.52** | 0.275 | 3 s → 4.00 s |

**Was in Anlauf 1 und 2 falsch war und behoben wurde:** Der Decay-Faktor wurde zweimal je Hälfte
angewandt, die Schleifenverstärkung war also `decay⁴` statt `decay²` — daher der viel zu kurze Ausklang.
Nach der Korrektur war er zu lang, weil meine Schätzung der Schleifendauer die Allpass-Verzögerungen nicht
mitzählte. Mehr Abgriffe machten die Dichte nicht besser, sondern schlechter: dieselbe Energie zirkuliert
und wird von jedem Abgriff periodisch erneut abgetastet.

**Stand nach der Notlösung:** Der Scheitelfaktor liegt bei 6.52 gegen eine Grenze von 6 — deutlich besser
als beide Dattorro-Anläufe, aber knapp darüber. Flachheit und Nachhallzeit sind in Ordnung.

**Zwei Befunde über meine eigenen Messungen, die vor einer Entscheidung geklärt gehören:**
1. **Die Grenze von 6 ist nicht geeicht.** Ich hatte sie mit „weißes Rauschen liegt bei etwa 4" begründet.
   Nachgemessen liest abklingendes **gleichverteiltes** Rauschen 1.85, weil dessen Scheitelfaktor bei √3
   liegt. Gaußsches Rauschen, dem eine echte Fahne ähnelt, läge bei etwa 4. Die Grenze müsste an
   gaußschem Rauschen geeicht werden, bevor 6.52 als Durchfall gilt.
2. **Die Mutationsprobe unterscheidet nicht.** Mit allen Verzögerungslängen auf einem gemeinsamen Vielfachen
   misst die spektrale Flachheit 0.370 gegen 0.275 bei teilerfremden Längen — also *besser* statt
   schlechter. Die Flachheit über das gesamte Band reagiert offenbar stärker auf die Dichte der Fahne als
   auf eine Kammstruktur. Nach CLAUDE.md 1.3 heißt das: die Probe ist wertlos, nicht die Implementierung.
   Ein Kammabstand ist besser über die Autokorrelation der Impulsantwort oder über die Varianz des
   Spektrums in schmalen Bändern zu messen.

**Optionen:**
1. Grenze an gaußschem Rauschen eichen, Probe auf Autokorrelation umstellen, dann neu bewerten. Gut
   möglich, dass die Notlösung damit besteht.
2. Notlösung so nehmen und das Kriterium als knapp verfehlt vermerken.
3. Einen dritten Anlauf an einer dichteren Topologie, etwa mehr Kämme oder eine FDN.

**Entscheidung (2026-09-11):** Option 1, wie empfohlen. Erst die Messung reparieren, dann urteilen.
Ergebnis:

**Eichung.** Die Regel stand vor der Messung fest: *Grenze = Scheitelfaktor von abklingendem gaußschem
Rauschen × 1.4*. Der Faktor lässt Spielraum dafür, dass eine Fahne in ihren ersten Momenten weniger diffus
ist als Rauschen, schließt aber beide Plate-Anläufe (9.13 und 11.05) klar aus. Analytisch vorhergesagt
hatte ich rund 4.9, weil das Maß das schlechteste von etwa 195 Fenstern à 960 Samples nimmt und das
Maximum von N gaußschen Werten wie √(2 ln N) wächst. **Gemessen: 4.62**, Grenze also **6.47**.
Gleichverteiltes Rauschen las 1.85 — es hat den Scheitelfaktor √3 und war der falsche Maßstab.

**Probe auf Autokorrelation umgestellt.** Sie unterscheidet jetzt: stärkste Wiederholung 0.131 bei
teilerfremden Längen gegen **0.414** bei gemeinsamem Vielfachen, Faktor 3.2. Die spektrale Flachheit
reagierte auf die Dichte der Fahne, nicht auf Wiederholung, und las für den entarteten Fall sogar besser.

**Reverb verbessert statt Grenze angepasst.** Mit vier Allpässen las er 6.52, also 0.7 % über der Grenze.
Zwei zusätzliche Allpässe mit teilerfremden Längen (191, 131) glätten den Anfang der Fahne, wo das
schlechteste Fenster lag: **4.81**, damit deutlich innerhalb der Grenze und nahe am Rauschwert von 4.62.
Die Grenze wurde nicht angefasst.

**Testlage:** Die `[!mayfail]`-Markierungen sind entfernt, beide Tests laufen scharf. Das Kriterium im Test
ist jetzt an die Eichung gebunden (6.47) und keine von Hand gesetzte Zahl mehr.

### D-72 · A · ENTSCHIEDEN 2026-09-11 · Eine Kammbank muss auf ihre Anzahl normiert werden
**Betrifft:** DESIGN 5.2 Reverb. Eigener Eintrag, weil der Fehler nicht reverb-spezifisch ist.

Ein Kammfilter mit Rückkopplung `f` hat im eingeschwungenen Zustand die Verstärkung `1/(1−f)`. Acht davon
parallel ergeben `8/(1−f)`. Ohne Normierung erreichte das Modul bei Dauervollpegel einen Ausgangspegel von
**12**. Mein erster Fix teilte nur durch `(1−f)` und ließ die Anzahl weg — die Dauerverstärkung lag danach
bei 7.2 statt bei 1, und der Test schlug bei 96 kHz erneut an, nur knapp.

Richtig ist `Eingangsskalierung = (1 − f) / Anzahl der Kämme`. Dann liegt die Dauerverstärkung bei 1.

**Warum das über den Reverb hinausgeht:** Dieselbe Falle hätte die Dattorro-Anläufe getroffen, sobald deren
Schleifenverstärkung gestimmt hätte, und sie trifft jede parallele Rückkopplungsstruktur. Ein Modul, das
einen Pegel von 12 weitergibt, verlässt sich darauf, dass der Limiter im Glue es auffängt — das ist keine
Arbeitsteilung, sondern eine versteckte Abhängigkeit. Aufgefallen ist es nur, weil der Stabilitätstest eine
absolute Obergrenze prüft und nicht bloß auf NaN.

### D-73 · A · ENTSCHIEDEN 2026-09-12 · Die Autogain-Sättigung kommt vom Bandpass, nicht von der Gewichtung
**Betrifft:** D-70, DESIGN 5.2 Filter, 9.3.

**K-Gewichtung eingebaut und gemessen.** Zwei Biquads nach ITU-R BS.1770, aus den analogen Prototypen bei
der tatsächlichen Samplerate entworfen: Hochregal 1681.97 Hz / Q 0.707 / +4 dB, Hochpass 38.14 Hz / Q 0.5.
Sie wirkt nur auf die Messung, nicht auf das Audio.

**Ergebnis: kein Unterschied.** Vorher 19 von 200 Rezepten an der +6-dB-Grenze, nachher 20. Sättigungsdauer
unverändert über 90 %. Die vermutete Ursache ist damit ausgeschlossen.

**Die tatsächliche Ursache, gemessen:** Von den 20 sättigenden Rezepten haben **18 einen Bandpass** und
nur 2 einen Tiefpass. Kein einziges kommt ohne Filter aus.

Das ist derselbe strukturelle Befund wie in D-62: **ein Bandpass kann nicht mild sein.** Ein Tiefpass bei
8 kHz tut fast nichts, ein Hochpass bei 60 Hz ebenso — ihre Grenzfrequenz erlaubt eine sanfte Einstellung.
Ein Bandpass mit 12 dB/Okt. entfernt bei jeder Grenzfrequenz fast alles außer einem schmalen Band. Und weil
der Filter laut 9.3 keinen Mix hat, steht er immer zu 100 % im Pfad. Bei 20 % Gewicht in der Typwahl ist
also jeder fünfte Filter ein Eingriff, gegen den +6 dB nicht ankommen.

**Optionen:**
1. **Bandpass-Gewicht senken**, etwa von 20 auf 8. Kleinste Änderung, ändert aber nur die Häufigkeit.
2. **Bandpass über die Ausgangsgewichte mildern.** Die Maschinerie aus D-62 existiert schon: das Recipe
   würfelt einen Anteil zwischen reinem Bandpass und Eingangs-Rekonstruktion. Ein Bandpass wäre dann
   einstellbar stark, ohne Kammfilter, und die Kontrast-Regel bekäme endlich einen Griff an ihm.
3. **Resonanz-Untergrenze für BP anheben**, sodass er als Betonung statt als Trennung wirkt.
4. Grenze auf +9 dB anheben.

**Empfehlung:** Option 2, ergänzt um Option 1. Sie behebt die Ursache statt des Symptoms, benutzt vorhandene
Maschinerie und macht den Bandpass zu dem, was die anderen beiden Typen schon sind: ein Effekt mit einer
milden und einer starken Einstellung. Option 4 wäre das Anheben der Grenze, das du ausdrücklich nicht
wolltest.

**Nicht umgesetzt** — das ändert, wie jeder Seed mit Bandpass klingt, und gehört entschieden, nicht
angenommen. Die K-Gewichtung bleibt drin: sie schadet nicht, ist die richtige Art, Lautheit zu messen, und
kostet vier Biquads.

**Entscheidung (2026-09-12):** Option 2, ohne Option 1. Der Bandpass bekommt die Ausgangsgewichte aus D-62
als regulären Parameter, nicht nur als Amount-Mechanik:

- Neuer Recipe-Parameter **`BP blend`**, Filter-Index 9, Range 0.35 bis 1.00, Verteilung `centred`,
  Mapping `logarithmic` (Verteilung zur geometrischen Mitte bei 0.59).
- 1.0 ist der reine Bandpass. 0.35 mischt anteilig den **rekonstruierten** Eingang zurück — nicht eine
  parallele Trockenkopie, sondern `hp + 2R·bp + lp` aus den Ausgängen desselben Filters, weshalb nichts
  kammfiltern kann (D-62).
- Der Generator würfelt ihn für jeden Filtertyp mit; gelesen wird er nur vom Bandpass. Im Panel ist er
  editierbar (Phase 4; bei LP und HP gehört er ausgegraut).
- Amount interpoliert ihn zusätzlich gegen 0. Er steht damit in der Neutral-Tabelle 9.1 als `scaled`
  mit Neutralwert 0 — der einzige Griff, den Amount an einem Typ ohne neutrale Grenzfrequenz hat.
- **Das Typgewicht für BP bleibt bei 20 %.** Der Bandpass soll nicht seltener werden, sondern zahmer.

**Intensitätsformel (D-51) angepasst:** Der feste Term `reach = 0.6` für BP wird zu `reach = 0.6 · BP blend`.
Sonst zählte ein zahmer Bandpass in der Kontrast-Regel genauso stark wie ein voller. Bei blend 0.35 ergibt
das 0.21 statt 0.6, bei blend 1.0 unverändert 0.6. Nebeneffekt: die Kontrast-Untergrenze für den Filter
sinkt entsprechend, ein milder Bandpass ist also erstmals ein Kandidat für das leise Modul.

**Abnahmekriterium, vor der Messung gesetzt:** Die Autogain-Sättigung über die 200 Golden-Seeds muss unter
etwa 5 % fallen. Tut sie das nicht, ist die Ursache erneut woanders, und dann wird gemeldet statt
weitergebaut.

---

### D-74 · B · ENTSCHIEDEN 2026-09-12 · Generator-Version 1 wird stillgelegt, nicht bewahrt
**Betrifft:** DESIGN 4.1, `src/core/Seed.h`, `tools/reference/check_golden.py`.

D-73 ändert Ranges und Regeln so, dass ein alter Seed anders klingt. Damit greift DESIGN 4.1: die
Generator-Version wird erhöht, von 1 auf **2**. Das ist der erste bewusste Versionssprung; der Vorgang ist
als Vorlage in `docs/GOLDEN_REGEN.md` beschrieben.

**Das Problem dabei:** DESIGN 4.1 sagt „Das Plugin muss alle Versionen rendern können, die je releast
wurden." Es gibt keinen versionierten Generator-Pfad — `RecipeGenerator::generate` kennt nur die aktuellen
Regeln. Ein `V1-`-String parst weiterhin (die Prüfung lässt jede Version bis zur aktuellen zu), rendert aber
nach Version-2-Regeln, also anders als er es unter Version 1 getan hätte.

**Optionen:**
1. **Version 1 stilllegen.** Das Plugin war nie releast, es existiert kein V1-Seed außerhalb dieses Repos.
   Die Zusage in 4.1 gilt ab dem ersten Release, nicht ab dem ersten Commit.
2. **Versionierten Generator bauen**, also die Regeln von Version 1 als eigenen Codepfad konservieren.
   Kostet ab jetzt bei jeder Änderung eine zweite Implementierung, für null existierende Seeds.
3. `V1-`-Strings ablehnen. Ehrlich, aber unbequem: die Seeds in meinen eigenen Notizen und in den
   Dump-Dateien wären ungültig.

**Empfehlung und Umsetzung: Option 1.** In DESIGN 4.1 wird präzisiert, dass die Zusage für releaste
Versionen gilt. Version 1 gilt als zurückgezogen. Ab dem ersten Release ist Option 2 Pflicht, und dann ist
sie auch bezahlbar, weil dann feststeht, welche Version bewahrt werden muss.

**Nebenbefund beim Versionssprung:** Die Versionsprüfung in `check_golden.py` konnte nie anschlagen. Sie
stand als `if data[...] != gen.CURRENT_GENERATOR_VERSION if hasattr(gen, "CURRENT_GENERATOR_VERSION") else
False:` — die Konstante liegt aber in `shufflefx_reference`, nicht im Generator-Spiegel, also war der
`hasattr` immer falsch und die Prüfung immer `False`. Genau die eine Prüfung, die eine veraltete
Golden-Datei erkennen soll, war stumm. Korrigiert und gegen den richtigen Modul geprüft. Das ist dieselbe
Klasse Fehler wie die Messfehler aus Phase 3: eine Prüfung, die nur so aussieht, als prüfe sie etwas.

---

### D-75 · A · ENTSCHIEDEN 2026-09-12 · Der Blend hilft, aber die lineare Überblendung kostet zu viel Pegel
**Betrifft:** D-73, DESIGN 5.2 Filter, `docs/DSP_NOTES.md` 2.7.

Das Abnahmekriterium aus D-73 ist **nicht erreicht**. Gemessen mit dem eingefrorenen Signal über die 200
Golden-Seeds, „sitzt mehr als 90 % des Laufs an der +6-dB-Grenze":

| Stand | von 200 |
|---|---|
| vor D-73 | 20 (10 %) |
| mit Blend, linear 0.35–1.00 | **15 (7.5 %)** |
| Kriterium | 10 (5 %) |

**Die Ursache ist trotzdem nicht woanders.** Sie ist bestätigt: von den 15 haben 13 einen Bandpass und 2
einen Tiefpass, und **kein einziges** der sättigenden Rezepte hat einen Blend unter 0.56. Unterhalb davon
sättigt kein Bandpass mehr. Der Mechanismus wirkt in die richtige Richtung, die **Dosis** stimmt nicht.

**Warum, mit einer Zeile Rechnung.** Bei Blend `b` steht am Ausgang `(1 − b) · Eingang + b · Bandpass`. Ein
Bandpass trägt kaum Breitbandenergie bei, der Pegel folgt also `1 − b`: bei 0.5 sind das −6 dB, bei 0.67
schon −9.6 dB. Der Verlust kommt nicht vom Filtern, sondern von der **linearen Überblendung selbst**. Eine
lineare Überblendung zwischen einem Breitband- und einem Schmalbandsignal hat in der Mitte immer diese
Senke — genau dafür gibt es Crossfades mit konstanter Leistung. Das ist ein Fehler in meiner Umsetzung,
nicht in deiner Vorgabe: die Range 0.35–1.00 ist vernünftig, das Überblendgesetz dazu war es nicht.

**Gemessene Varianten** (gleicher Aufbau, gleiche Seeds, gleiches Signal):

| Variante | von 200 | Kriterium erfüllt |
|---|---|---|
| A linear, 0.35–1.00 (umgesetzt) | 15 | nein |
| B konstante Leistung, 0.35–1.00 | **7** | ja |
| C linear, 0.15–0.60 | 5 | ja |
| D linear, 0.05–0.35 | 2 | ja |

Variante D ist der Boden: die zwei verbleibenden Rezepte haben einen **Tiefpass** und wären auch ohne
Bandpass da. Unter etwa 1 % kommt keine Blend-Variante.

**Optionen:**
1. **Konstante Leistung über die Range 0.35–1.00** (Variante B). Rekonstruktion mit `cos(b·π/2)`, Bandpass
   mit `sin(b·π/2)`. Beide Endpunkte bleiben exakt: `b = 0` ist bitgenau der Eingang, `b = 1` der reine
   Bandpass. Deine Vorgabe bleibt unangetastet, geändert wird nur das Gesetz dazwischen.
   **Nebenwirkung, die gehört wird:** bei mittlerem Blend liegt das Band dann *über* dem vollen Signal statt
   anteilig darin — ein milder Bandpass klingt nach Band-**Betonung**, nicht nach halbem Bandpass. Ob das
   besser oder schlechter ist, ist eine Hörfrage, keine Messfrage.
2. **Range senken auf 0.15–0.60** (Variante C), lineares Gesetz behalten. Milde Einstellungen bleiben ein
   echter Teil-Bandpass ohne Betonung. Preis: der **reine** Bandpass kommt nicht mehr vor, und den hattest
   du ausdrücklich als `1.0` gewollt.
3. Beides: konstante Leistung **und** Range 0.20–0.85. Läge deutlich unter dem Kriterium, ändert aber zwei
   Dinge gleichzeitig, von denen eines vielleicht gereicht hätte.
4. Kriterium auf 7.5 % anheben. Das wäre das Anheben der Grenze statt der Ursachenbehebung.

**Empfehlung: Option 1.** Sie behebt einen Fehler in meiner Umsetzung statt in deiner Vorgabe, hält beide
Endpunkte exakt und erfüllt das Kriterium mit 3.5 %. Option 2 nähme dir den reinen Bandpass weg, den du
benannt hast; Option 4 ist das, was du bei D-70 ausdrücklich nicht wolltest.

**Kosten der Entscheidung:** Option 1 ändert **keinen** Recipe-Wert — das Gesetz sitzt im Applier, nicht im
Generator. Kein weiterer Versionssprung, keine neue Golden-Datei. Option 2 oder 3 ändern die Range und damit
jedes gewürfelte Rezept: dann Version 3 und `docs/GOLDEN_REGEN.md` noch einmal von vorn.

**Bis dahin** trägt `tests/AutogainStatisticsTests.cpp` ein `[!mayfail]` mit genau dieser Begründung, wie es
der Reverb-Scheitelfaktor vor D-71 auch tat. Alles andere in dem Test bleibt harte Anforderung.

**Entscheidung (2026-09-12): Variante B, konstante Leistung.** Rekonstruktion mit `cos(b·π/2)`, Bandpass
mit `sin(b·π/2)`. Range 0.35–1.00 unverändert, beide Endpunkte exakt. Gemessen: **7 von 200** sitzen noch
an der Grenze, das Kriterium von 10 ist erfüllt. **D-70 ist damit erledigt.**

**Die Bandbetonung ist gewollt, nicht geduldet.** Bei `b = 0.5` summieren sich die Gewichte auf 1.41, und
weil der Bandpass ein Bestandteil der Rekonstruktion ist, hebt das sein eigenes Band an. Am Mittelpunkt
gilt `Verstärkung = cos(b·π/2) + sin(b·π/2)·Q`, also genau 3.01 dB mehr als die lineare Überblendung an
derselben Stelle:

| Q | linear bei b = 0.5 | konstante Leistung bei b = 0.5 |
|---|---|---|
| 0.7 | −1.4 dB | +1.6 dB |
| 1.4 | +1.6 dB | +4.6 dB |
| 2.5 | +4.9 dB | +7.9 dB |

Ein milder Bandpass, der sein Band leicht anhebt, ist ein brauchbarer Klang — das ist eine Färbung, kein
Fehler. Festgehalten in `tests/FilterTests.cpp` gegen die Formel, damit sie eine gewählte Eigenschaft bleibt
und nicht mit der nächsten Änderung wegdriftet. **Das Hörurteil dazu steht aus** und kommt, sobald die Kette
im Plugin hängt.

**Kosten:** keine. Das Gesetz sitzt im Applier, kein Recipe-Wert ändert sich, kein weiterer
Versionssprung, keine neue Golden-Datei.

---

### D-76 · B · ENTSCHIEDEN 2026-09-12 · Woher ein Shuffle den nächsten Seed nimmt
**Betrifft:** DESIGN 4.1, `src/PluginProcessor.cpp`.

Der Shuffle-Knopf braucht einen neuen Seed, und CLAUDE.md verbietet jede Zufallsquelle — `std::rand`,
`random_device`, `time()`, `juce::Random` mit Default-Seed — ausdrücklich „nirgends". Damit ist die Frage
nicht, welche Quelle, sondern woraus abgeleitet wird.

**Optionen:**
1. **Vom aktuellen Seed ableiten:** `nächster = splitmix64(aktueller) >> 32`. Deterministisch,
   reproduzierbar, fühlt sich beim Drücken zufällig an. Preis: zwei frische Instanzen, die auf demselben
   Start-Seed stehen, laufen dieselbe Kette von Shuffles durch.
2. Aus der Songposition oder der Systemzeit — verboten.
3. Einen Zähler im Projekt-State mitführen und daraus ableiten. Wie 1, nur mit mehr Zustand.

**Entscheidung: Option 1**, dazu ein fester Start-Seed `0x2A6B1D07` für eine frische Instanz. Die
Wiederholbarkeit ist kein Preis, sondern passt zum Versprechen des Plugins: dasselbe leere Projekt klingt
beim zweiten Öffnen gleich. Wer eine andere Kette will, tippt einen Seed ein.

Das ist die provisorische Lösung für den Phase-3-Knopf. Sobald es History und Favoriten gibt (Phase 7),
gehört die Frage noch einmal angesehen — dann ist „derselbe Weg wie letztes Mal" vielleicht störend.

---

### D-77 · A · ENTSCHIEDEN 2026-09-12 · Drei Blockgrößen-Abhängigkeiten, vom Render-Test gefunden
**Betrifft:** CLAUDE.md „Nichts darf von der Blockgröße abhängen", DESIGN 14, `dsp/Clock.h`.

Der Render-Determinismus-Test aus Phase 3 hat beim ersten Lauf **nicht** bestanden, und zwar aus drei
verschiedenen Gründen. Alle drei waren vorher da und von keinem Modultest gesehen worden.

**1. Der Autogain verglich zeitversetzt.** Die Kette reicht das Trockensignal einmal pro Block an Glue
weiter (`setDryReference`), die Nass-Seite läuft pro Sample. Glue hielt nur den laufenden Mittelwert des
Trockenen — also stand bei Sample i des Nassen der Trockenwert vom **Blockende** gegenüber. Bei 64 Samples
pro Block ist der Versatz klein, bei 4096 eine Zwölftelsekunde. Behoben: der Trockenwert wird pro Sample
mitgeschrieben und der Autogain liest den, der zu seinem Sample gehört. Die Sättigungsstatistik ändert sich
dadurch nicht (7 von 200 vorher wie nachher), der Fehler war ein Versatz, kein Pegel.

**2. Das Koeffizientenraster hing am Blockanfang.** Filter (alle 16 Samples), Delay und Reverb rechneten
ihre Koeffizienten ab Blockanfang statt ab Songposition. Bei 64 und 4096 fiel das nicht auf, weil beide
Vielfache von 16 sind — bei 100 gegen 333 sofort. Behoben mit `gridCellAt` in `dsp/Clock.h`.

**3. Eine Blockgrenze zerschnitt eine Rasterzelle.** Auch mit Ausrichtung an der Songposition endet eine
Zelle dort, wo der Block endet. Die zweite Hälfte rechnete dann neue Koeffizienten aus einem Glättungswert,
der nur um die halbe Zelle weitergelaufen war. Behoben: Koeffizienten werden **nur am Zellanfang** neu
berechnet und über die Blockgrenze hinweg gehalten; die geglätteten Werte rücken einmal pro Zelle um eine
ganze Zelle vor. Eine zerschnittene Zelle verhält sich damit wie eine ganze.

**Warum das zusammengehört:** alle drei sind dieselbe Denkfigur — „einmal pro Block" als Abkürzung für
„oft genug". Sie ist überall dort falsch, wo der Block keine musikalische Größe ist, und das ist er nie.
Die Regel, die daraus folgt und in `dsp/Clock.h` steht: **wer nicht pro Sample rechnet, rechnet auf einem
Raster, das an der Songposition hängt und dessen Zellen Blockgrenzen überleben.**

**Nachtrag zur Übergabe an den Audio-Thread.** Die erste Fassung benutzte eine lock-freie FIFO. Das ist die
falsche Struktur: gewollt ist immer nur die *neueste* Konfiguration, und eine Warteschlange verfehlt das an
beiden Enden — voll wirft sie die neueste weg und lässt die Kette auf einem alten Rezept stehen, nicht voll
lässt sie den Audio-Thread Konfigurationen anwenden, die niemand hört. Ersetzt durch drei Puffer mit einem
`exchange`: jede Seite besitzt einen, der dritte ist der veröffentlichte, und die drei Indizes sind immer
eine Permutation von 0, 1, 2. Aufgefallen ist es beim Durchdenken von `setStateInformation`, das ein Host
mehrfach hintereinander aufrufen darf, ohne dazwischen Audio zu verarbeiten.

Die erste Fassung davon hatte zwei Atomics, einen Index und ein „ist neu"-Flag. Auch das ist falsch: wird
zwischen den beiden Operationen des Lesers veröffentlicht, wendet er beim nächsten Block eine
Konfiguration an, die er schon hatte. Index und Flag liegen jetzt im **selben** Wort — drei Slots brauchen
zwei Bit, das dritte ist das Frische-Bit — und eine Veröffentlichung ist genau ein `exchange`. Ein Wort,
eine Operation, kein Fenster.

**Was der Test jetzt prüft:** 64 gegen 4096 über zwölf Golden-Seeds, 100 gegen 333 über sechs, und dass
zwei Seeds nicht versehentlich denselben Render ergeben. Die letzte Prüfung entstand, weil die erste
Fassung über Seeds lief, die gar kein gebautes Modul enthalten — 79 der 200 Rezepte sind das —, und
deshalb bestanden hätte, ohne irgendetwas zu zeigen.

---

### D-78 · B · ERGEBNIS · „Pegel innerhalb ±1.5 dB" — gemessen womit?
**Betrifft:** TASKS Phase 3 Abnahme, D-18, D-70, `tests/AutogainStatisticsTests.cpp`.

Die Abnahmebedingung von Phase 3 lautet „Autogain hält Pegel innerhalb ±1.5 dB". Sie war bis jetzt nie
gemessen worden — gemessen wurde nur, **wie weit der Autogain greift**, nicht, was hinten herauskommt. Das
sind zwei verschiedene Fragen: eine Korrektur, die an ihrer Grenze sitzt, sagt, dass der Autogain aufgegeben
hat, aber nicht, um wie viel das Ergebnis danebenliegt.

Jetzt gemessen, über die 200 Golden-Seeds auf der **echten** Kette durch `ShuffleEngine`:

| | min | 5. | Median | 95. | max |
|---|---|---|---|---|---|
| Autogain-Korrektur | −2.80 | −0.28 | 1.26 | 5.81 | 6.00 dB |
| Ausgang gegen trocken, **ungewichtet** | −5.94 | −1.81 | −0.18 | 0.60 | 1.09 dB |
| Ausgang gegen trocken, **K-gewichtet** | −6.00 | −1.03 | −0.33 | −0.11 | −0.03 dB |

Von den Rezepten, die **nicht** an der Grenze sitzen, liegen **0 K-gewichtet** außerhalb von ±1.5 dB und
**7 ungewichtet**. Und alle sieben sind **Hochpässe**, keiner davon am Limit — der Autogain hätte Reserve
(Korrekturen 0.9 bis 5.07 dB), greift aber nicht:

| Seed | ungewichtet | K-gewichtet | Korrektur |
|---|---|---|---|
| V2-0FRA-KD4 | −2.66 dB | −0.22 dB | 5.07 dB |
| V2-DHBX-BZ6 | −3.40 dB | −0.03 dB | 2.68 dB |
| V2-ECAA-CQJ | −3.36 dB | −0.17 dB | 3.90 dB |
| V2-DRT0-A49 | −2.61 dB | −0.15 dB | 3.16 dB |
| V2-1393-MCQ | −2.21 dB | −0.14 dB | 3.49 dB |
| V2-Y927-GVM | −1.90 dB | −0.24 dB | 3.15 dB |
| V2-32T8-TM6 | −1.65 dB | −0.45 dB | 0.90 dB |

**Warum:** Ein Hochpass nimmt Tiefton weg. Die K-Gewichtung nach BS.1770 senkt genau diesen Bereich ab —
bei 55 Hz um rund 14 dB. Der Autogain sieht also fast keine Lautheitsänderung und korrigiert nicht, während
ein gewöhnlicher RMS-Meter bis zu 3.4 dB weniger anzeigt. Beide messen richtig, sie messen nur
Verschiedenes.

**Offenlegung:** Ich habe die ungewichtete Messung zuerst gebaut, sie ist durchgefallen, und **danach** die
K-gewichtete ergänzt. Die Grenze von 1.5 dB habe ich nicht angefasst — aber das Maß gewechselt, und das ist
dieselbe Art Bewegung. Deshalb steht es hier zur Entscheidung und nicht als erledigt.

**Optionen:**
1. **K-gewichtet messen**, so wie der Autogain regelt. Kriterium heute erfüllt, 0 von 200 daneben.
   Preis: ein Hochpass-Seed kommt auf dem Meter bis zu 3.4 dB leiser heraus. Das ist korrekt, wenn die
   Zusage „gleiche **Lautheit**" heißt, und überraschend, wenn jemand auf den Pegelmesser sieht.
2. **Ungewichtet messen.** Dann müsste die K-Gewichtung aus dem Autogain wieder heraus, die D-70
   ausdrücklich hineingebracht hat. Ein Hochpass bei 200 Hz bekäme dann ~3 dB Anhebung auf das, was von ihm
   übrig ist — lauter, aber vermutlich härter.
3. **Beides:** K-gewichtet regeln, zusätzlich eine Schranke, wie weit der ungewichtete Pegel wegdriften
   darf. Ehrlichste Variante, aber zwei Regler, die sich widersprechen können.

**Empfehlung: Option 1**, und der Befund gehört in die DSP-Notes, damit niemand vom Meter überrascht wird.
Sie ist die einzige, die zu D-70 passt; Option 2 würde eine Entscheidung rückgängig machen, die aus einem
anderen Grund getroffen wurde. **Das Hörurteil entscheidet es besser als ich:** wenn ein Hochpass-Seed im
Vergleich zum Bypass hörbar leiser ist, ist Option 1 falsch, und das hörst du an `V2-DHBX-BZ6` (−3.40 dB
ungewichtet, −0.03 dB K-gewichtet) am deutlichsten.

**Im Test festgehalten** ist bis dahin nicht eine erfundene Zahl, sondern die **Form** des Befunds: die
ungewichteten Ausreißer müssen alle Hochpässe sein. Taucht dort ein Tief- oder Bandpass auf, hat sich etwas
anderes verändert.

**Nachweis, dass die drei neuen Prüfungen rot werden** (CLAUDE.md 1.3, neue Regel): mit einer verstellten
BS.1770-Ecke im Autogain — Hochpass bei 500 Hz statt 38.14 Hz, der naheliegendste Zahlendreher — schlagen
alle drei an: die Sättigung steigt auf 44 von 200, `missedLoudness` ist nicht mehr leer, und in der
ungewichteten Liste steht ein Rezept **ohne Filter**, was die Formprüfung fasst. Der lineare Crossfade aus
D-75 lässt zusätzlich die beiden Blend-Tests und die Sättigungsregel fallen.

**Der Hörtest ist vorbereitet und blind** (`docs/LISTENING_SEEDS.md`). Zwölf Seeds, nummeriert, ohne
Angabe, welcher wofür steht; die Auflösung liegt in `docs/LISTENING_SEEDS_KEY.md` und ist vor dem Urteil
geschrieben. Darin stehen neben den beiden Kandidaten (−3.40 und −3.36 dB ungewichtet) auch eine Attrappe
(Hochpass bei −1.44 dB, knapp innerhalb), ein in **beiden** Maßen 6 dB leiser Seed und einer, der nur
K-gewichtet leise ist. Welche davon als leiser gemeldet werden, entscheidet zwischen Option 1 und 2 —
das steht im Key, damit die Auswertung nicht nachträglich passend gemacht werden kann.

**Nebenbefund:** Die Sättigungszahl steigt von 7 auf **9 von 200**, weil die alte Messung die Kette von Hand
verdrahtet hat — mit Filter, Delay und Glue, **ohne Reverb**. Die neue läuft durch `ShuffleEngine` und damit
durch dieselbe Kette wie das Plugin. Das Kriterium von 10 gilt weiter. Dass eine von Hand nachgebaute Kette
von der echten abweicht, ist dieselbe Fehlerklasse wie D-77: ein Test, der etwas anderes prüft als das, was
läuft.

---

### D-79 · B · ENTSCHIEDEN 2026-09-12 · Was AU neben VST3 kosten würde
**Betrifft:** DESIGN 2, CLAUDE.md 4, `CMakeLists.txt`. Vorarbeit zu deiner Formatfrage.

Geprüft an der JUCE-Fassung, gegen die wir bauen (8.0.15, `build-debug/_deps/juce-src`), nicht aus dem
Gedächtnis.

**Der State-Chunk ist unkritisch.** `juce_audio_plugin_client_AU_1.mm` legt den Block aus
`getStateInformation` unter einem eigenen Schlüssel in das AU-ClassInfo-Dictionary. Beim Laden entfernt der
Wrapper diesen Schlüssel aus einer Kopie, lässt die Basisklasse ihre Parameter wiederherstellen und spielt
**danach** unseren Block ein — unser Zustand gewinnt also, was genau die Reihenfolge ist, die wir brauchen.
Schema-Version, atomare Dateischreibvorgänge, unbekannte Felder: alles unverändert gültig. Kein Aufwand.

**Die Parameter sind das Thema — und es ist kein AU-Thema.** DESIGN 4.5 sagt über Amount, Global Mix,
In/Out Gain und Width: „Alle sind Projektwerte, kein Seed-Anteil, **automatisierbar**." Das Plugin
registriert heute **null** `AudioProcessorParameter`. Diese Zusage ist also in **jedem** Format unerfüllt,
nicht nur in AU. In VST3 fällt es als leere Automationsliste auf, in AU zusätzlich dadurch, dass Logics
Smart Controls nichts anzuzeigen haben und `auval` eine parameterlose Unit meldet.

Was daraus folgt, unabhängig von der Formatfrage: **Phase 4 muss fünf Parameter registrieren**, oder
DESIGN 4.5 ist falsch und muss geändert werden. Das gehört entschieden, bevor die GUI gebaut wird, weil
die Regler dann an die Parameter gehängt werden statt an rohe Felder im `ChainState`.

**Was AU konkret zusätzlich kostet:**

| Punkt | Aufwand |
|---|---|
| CMake | eine Zeile: `AU` in `FORMATS`. `AU_MAIN_TYPE` wird von JUCE für einen Nicht-Synth automatisch auf `kAudioUnitType_Effect` gesetzt |
| Codes | `Mipe` / `Shfx` erfüllen die Vier-Zeichen-Regel bereits |
| Kanal-Layouts | AU verhandelt strenger als VST3, und `auval` probiert Kombinationen durch, nach denen VST3 nie fragt. Unser `isBusesLayoutSupported` lässt Mono→Stereo zu; genau das wird `auval` testen |
| Validierung | eine zweite Prüfung pro Release: `pluginval` für VST3, `auval -v aufx Shfx Mipe` für AU |
| Parameter-IDs | AU leitet eine 32-Bit-ID aus dem Hash der Parameter-ID ab; JUCE assertet bei Kollision. Bei fünf Parametern kein Risiko |
| Cache | Logic merkt sich Validierungsergebnisse; nach jedem Versionswechsel ein Rescan |

**Empfehlung, abhängig von der DAW:**
- **Logic** → AU ist Pflicht, VST3 kann trotzdem mitlaufen und kostet nichts.
- **FL Studio für macOS oder Ableton Live** → VST3 allein genügt. AU später nachzurüsten kostet die eine
  CMake-Zeile plus einen `auval`-Lauf; es gibt keinen Grund, jetzt zwei Wrapper zu pflegen, von denen einer
  nie geladen wird.

Meine Empfehlung ist damit: **das Format der DAW folgen lassen**, nicht umgekehrt. Zwei Formate von Anfang
an sind zwei Validierungsläufe pro Phase, und der zweite fängt nur dann etwas, wenn er auch benutzt wird.

**Entscheidung (2026-09-12):** DAW ist **FL Studio für macOS**, Format ist **nur VST3**. AU wird nicht
gebaut. Nachrüsten kostet später die eine CMake-Zeile plus einen `auval`-Lauf; solange kein Host danach
fragt, wäre es ein zweiter Prüflauf, der nichts fängt. DESIGN 2 ist entsprechend geändert.

Die Parameterfrage bleibt davon unberührt und steht jetzt als eigener Eintrag D-80.

---

### D-80 · A · ENTSCHIEDEN 2026-09-12 · Das Plugin registriert keine Parameter, DESIGN 4.5 verspricht das Gegenteil
**Betrifft:** DESIGN 4.5, 9.2, 10.1, TASKS Phase 4.

DESIGN 4.5 sagt über Amount, Global Mix, In Gain, Out Gain und Width: „Alle sind Projektwerte, kein
Seed-Anteil, **automatisierbar**." Das Plugin registriert heute **null** `AudioProcessorParameter`. Die
fünf Werte leben als rohe Felder im `ChainState` und gehen nur über den State-Chunk ins Projekt. Ein Host
sieht sie nicht, kann sie nicht automatisieren und nicht fernsteuern.

Aufgefallen bei der AU-Prüfung (D-79), aber es ist **kein AU-Problem**: die Zusage ist in jedem Format
unerfüllt. AU hätte es nur schneller sichtbar gemacht.

**Warum das vor Phase 4 entschieden gehört:** die GUI hängt ihre Regler entweder an Parameter oder an
Felder. Das nachträglich umzubauen heißt, jeden der fünf Regler, die Undo-History und den State-Chunk
anzufassen.

**Optionen:**
1. **Fünf `AudioProcessorParameter` anlegen** und den `ChainState` daraus speisen. DESIGN 4.5 wird wahr.
   Kosten: die Werte existieren dann zweimal — im Parameter (maßgeblich) und im `ChainState`
   (serialisiert) — und die beiden dürfen nicht auseinanderlaufen. Der übliche Weg ist, den `ChainState`
   beim Speichern aus den Parametern zu füllen und nicht umgekehrt.
2. **DESIGN 4.5 korrigieren**: die fünf sind Projektwerte, nicht automatisierbar. Ehrlich und billig, nimmt
   aber eine Fähigkeit weg, die bei einem Effekt dieser Art erwartet wird — ein Amount-Regler, den man über
   einen Takt aufziehen kann, ist ein naheliegender Griff.
3. Nur **Amount und Global Mix** als Parameter, die drei Pegelregler nicht. Willkürliche Grenze, die man
   später wieder verschieben müsste.

**Empfehlung: Option 1.** Sie ist das, was im Design steht, und der Mehraufwand fällt genau einmal an —
jetzt, bevor die GUI daran hängt. Option 2 wäre vertretbar, aber dann muss 4.5 geändert werden, bevor die
GUI gebaut wird, nicht danach.

**Entscheidung (2026-09-12): Option 1**, umgesetzt vor Phase 4, mit vier Vorgaben:

1. **Einfache `AudioParameterFloat`, kein APVTS.** Der APVTS bringt einen eigenen ValueTree-State mit, und
   es gibt bereits einen kanonischen JSON-Chunk. Zwei Serialisierungswege nebeneinander sind die Kopplung,
   die später beißt.
2. **Einzige Quelle der Wahrheit sind die Parameter.** Die fünf Felder sind aus `ChainState` **entfernt**
   und aus dem JSON-Chunk ebenfalls. Grund: der Host speichert und stellt Parameterwerte selbst wieder her;
   stünden sie zusätzlich im Chunk, hinge das Ergebnis davon ab, ob ein Host erst die Parameter oder erst
   den Chunk einspielt — und das ist pro Host verschieden.

   **Die Prüfung auf übrig gebliebene Leser hat der Compiler übernommen.** Die Felder wurden nicht auf
   „unbenutzt" gesetzt, sondern gelöscht; jede verbliebene Lesestelle war danach ein Übersetzungsfehler.
   Das ist die einzige Form dieser Prüfung, die nichts übersehen kann. Betroffen waren vier Stellen:
   `ShuffleEngine::setRecipe`, `StateChunk` in beide Richtungen und die zugehörigen Tests.
3. **Ranges nach D-24**, mit Einheit: In/Out Gain −24…+12 dB in 0.1er Schritten mit Label „dB", Width
   0–200 % mit Label „%", Amount und Global Mix 0–1. Schema-Version des State-Chunks auf **2** erhöht;
   ein Chunk der Version 1 lädt weiter, seine fünf Werte werden wie jedes unbekannte Feld ignoriert.
4. **Pro Block atomar gelesen, geglättet über dieselben 20 ms.** `AudioParameterFloat::get()` liest ein
   `std::atomic<float>`; das ist der eine Lesevorgang pro Block, den der Audio-Thread machen darf.

**Was dabei auffiel und ohne Punkt 4 stillschweigend falsch geblieben wäre:** Der **Mix pro Modul** wurde
einmal pro Block gesetzt und blockweise konstant angewendet. Das war harmlos, solange er sich nur auf
Knopfdruck ändern konnte — Amount skaliert ihn aber, und Amount ist jetzt automatisierbar. Eine
Automationsfahrt wäre als Treppe in Blockrate angekommen. Der Mix pro Modul wird jetzt pro Sample geglättet,
wie der globale Mix es schon war.

**Amount braucht mehr als Glätten.** Er skaliert *jeden* Modulparameter, also wird das Rezept neu aufgelöst,
wenn er sich bewegt hat — Arithmetik ohne Allokation, ein paar Transzendente pro Modul, und nur wenn der
Wert sich tatsächlich geändert hat. Die Config, die zwischen den Threads wandert, enthält deshalb jetzt das
**Recipe selbst** statt fertig aufgelöster Werte; aufgelöst wird auf dem Audio-Thread mit dem aktuellen
Amount. Das Backen der Shape-Tabelle (257 Auswertungen) bleibt am Konfigurationswechsel hängen, weil es von
Amount nicht abhängt.

**Mutationsprobe**, wie verlangt: Glättung abgeschaltet, 5-Hz-Dreieck auf Global Mix, 3-kHz-Träger,
64-Sample-Blöcke (Blockrate 750 Hz). Seitenbandenergie **−66.2 dB mit Glättung gegen −47.9 dB ohne**, also
18.2 dB Unterschied; die vorher gesetzte Grenze war 12 dB. Der erste Anlauf der Probe maß **nichts**, weil
das Pass-Through-Modul auf Verstärkung 1 stand und das Nasse damit eine exakte Kopie des Trockenen war —
derselbe Fehler wie bei der Glue-Probe in Phase 3. Mit Verstärkung 0.5 moduliert der Mix wirklich etwas.

**Zur Frage nach Latenz und pluginval, gemessen statt geschätzt:**

- **Latenz: unverändert.** Sie wird in `prepareToPlay` aus der Kette gesetzt und ist der Limiter-Lookahead,
  48 Samples bei 48 kHz, 44 bei 44.1 kHz. Parameter berühren sie nicht. `pluginval` zeigt „Reported
  latency: 0", weil dieser Abschnitt **vor** `prepareToPlay` läuft; das war vorher genauso.
- **pluginval: kein Unterschied.** Gegengeprüft, indem die Parameterregistrierung testweise entfernt und
  derselbe Lauf wiederholt wurde: die beiden Protokolle sind **Zeile für Zeile identisch** bis auf den
  Zufalls-Seed der Session. Die Abschnitte „Automation", „Editor Automation" und „Automatable Parameters"
  liefen auch vorher schon durch, nur ohne etwas zu iterieren. Zusätzlich **Stufe 10 grün**, was TASKS erst
  für Phase 7 verlangt.

---

### D-81 · B · ENTSCHIEDEN 2026-09-12 · „Smooth 5–40 % der Zykluslänge" — 40 % wovon?
**Betrifft:** DESIGN 5.2 Gate, `docs/DSP_NOTES.md` 6.3.

Die Spezifikation nennt die Range, aber nicht die Größe. „40 % der Zykluslänge" kann drei verschiedene
Dinge heißen, und sie klingen verschieden.

**Optionen:**
1. **Zentrierter, zirkulärer Mittelwert über die gebackene Tabelle**, Fensterbreite `Smooth × Zyklus`.
   Rundet die Kanten, ohne sie zu verschieben; maßstabsfrei; kostet zur Laufzeit nichts.
2. **Tiefpass im Zeitbereich** mit Zeitkonstante `Smooth × Zyklus`. Der naheliegende Weg — und bei 40 %
   zerstört er die Kurve: das Gate erreicht in 40 % des Zyklus erst 63 % des Weges, ein Pulse mit Duty 0.5
   schließt also nie ganz. Dazu läuft er der Kante hinterher, und bei einem rhythmischen Modul ist zu spät
   schlimmer als zu hart.
3. **Flankenbegrenzung**: eine volle Flanke dauert `Smooth × Zyklus`. Musikalisch gut gedacht, aber
   ebenfalls nachlaufend, und die erreichte Tiefe hängt dann von der Plateaulänge ab.

**Entscheidung: Option 1.** Der einzige der drei ohne Nachlauf, und der einzige, der bei 60 BPM mit 1/2
dieselbe Kurvenform liefert wie bei 174 BPM mit 1/16.

**Mit einer Folge, die benannt gehört:** ein Mittelwert dämpft. Für Sine um `sinc(w) = sin(πw)/(πw)`, bei
`w = 0.4` also auf 0.76. Für Pulse mit `Duty < Smooth` erreicht die Kurve den offenen Zustand gar nicht
mehr, ihr Maximum ist `Duty/Smooth` — bei Duty 0.25 und Smooth 0.4 sind das 0.625, das Gate dämpft dann
auch „offen" dauerhaft um `0.375 · Depth · 36 dB`. Das ist kein Fehler, sondern was ein weit geglättetes
kurzes Pulse ist. Es senkt aber den Effektivwert spürbar, und die Messung direkt nach diesem Modul schaut
genau darauf.

---

### D-82 · B · ENTSCHIEDEN 2026-09-12 · Mit dem Gate sitzen 56 % der betroffenen Rezepte am Autogain-Limit
**Betrifft:** D-18, D-73, DESIGN 5.2 Gate und Glue.

Gemessen direkt nach dem Gate und vor allen weiteren Modulen, genau dafür war die Reihenfolge geändert.

| | ohne Gate-Modul | mit Gate-Modul |
|---|---|---|
| Rezepte mit Gate | 68 von 200 (nur im Rezept) | 68 von 200 (hörbar) |
| davon > 90 % des Laufs am Limit | — | **38 von 68 (56 %)** |
| Rezepte **ohne** Gate am Limit | 9 von 200 (4.5 %) | **6 von 132 (4.5 %)** |
| Ausgang gegen trocken, K-gewichtet, min | −6.00 dB | **−11.43 dB** |
| Median-Korrektur | 1.26 dB | 2.39 dB |

**Die Zunahme ist vollständig dem Gate zuzuordnen.** Die Population ohne Gate liegt bei 4.5 %, exakt dort,
wo sie vorher lag — dieselben Rezepte, dasselbe Verhalten. Nichts an Filter, Delay, Reverb oder Glue hat
sich bewegt.

**Und sie ist rechnerisch zu erwarten.** Ein RampDown-Gate mit Depth 0.85 läuft über den Zyklus linear von
0 dB auf −30.6 dB. Die mittlere Leistung ist

```
∫₀¹ 10^((s−1)·0.85·3.6) ds = (1 − 10^(−3.06)) / (3.06 · ln 10) = 0.142  →  −8.5 dB
```

Der Autogain darf höchstens **+6 dB** geben (D-18). 8.5 sind mehr als 6, also sitzt er am Anschlag. Das ist
keine Fehlfunktion, sondern die Entscheidung von D-18 in Zahlen: „Ein Gate senkt den RMS absichtlich; der
Autogain soll das nicht zurückholen, sonst werden die Peaks lauter, obwohl das Gate genau das wollte."

**Was ich deshalb umgesetzt habe, ohne zu fragen:** D-18 legt ausdrücklich fest, dass das ±1.5-dB-Kriterium
an einer **Kette ohne Gate** gemessen wird. Das war seit dem 10.09. entschieden und nur nie umgesetzt, weil
es kein Gate gab. Die Pegelregeln im Test schließen Gate-Rezepte jetzt aus, und die 5-%-Regel aus D-73 gilt
über die Population ohne Gate. Das ist die Umsetzung einer alten Entscheidung, keine neue Ausnahme.

**Was offen bleibt, und wofür ich dich brauche:** 56 % ist hoch genug, dass der Autogain bei diesen Rezepten
*festsitzt* — er kann auf nichts anderes mehr reagieren, weil er schon am Anschlag steht. Das ist ein
anderer Zustand als „er hebt weniger an, als er könnte".

**Optionen:**
1. **So lassen.** Ein gegatetes Rezept ist leiser, das ist der Effekt. Die Zahlen stehen in den DSP-Notes,
   damit niemand vom Pegelmesser überrascht wird.
2. **Depth-Range senken**, etwa auf 35–70 %. Bei 0.70 kostet das Gate 7.0 dB statt 8.5 — immer noch mehr
   als 6, also verschiebt es die Quote, ohne das Problem aufzulösen.
3. **Mix-Untergrenze anheben** hilft in die falsche Richtung: mehr Mix heißt mehr Gate heißt mehr Verlust.
   Eine *Obergrenze* unter 100 % würde helfen, nimmt aber das voll durchgreifende Gate weg.
4. **Boost-Grenze für Gate-Rezepte anheben.** Holt genau das Pumpen zurück, das D-18 vermeiden wollte.

**Empfehlung: Option 1**, und die Frage beim Hörtest mitnehmen. Ob 8.5 dB Pegelverlust bei einer
Sidechain-Pumpe störend oder gewollt sind, ist eine Hörfrage; die Zahl allein sagt es nicht. Sobald Gate-
Rezepte in einer Hörliste sind, weiß ich mehr — heute gibt es keinen einzigen in den zwölf, weil das Gate
beim Zusammenstellen noch nicht gebaut war.

**Entscheidung (2026-09-12): Option 1, so lassen.** Begründung des Nutzers, fürs Protokoll:

> Der Autogain darf bei einem Gate an der Grenze festsitzen, weil das genau das ist, was D-18 wollte. Ein
> Gate, dessen Pegelverlust vollständig zurückgeholt wird, ist kein Gate mehr, sondern eine
> Hüllkurvenverformung bei konstanter Lautheit.

Die Frage geht in den Hörtest. Die Liste hat dafür drei Gate-Seeds bekommen — zwei mit hoher Tiefe (0.76
und 0.64), einen mit niedriger (0.39) —, blind wie die übrigen, Auflösung in
`docs/LISTENING_SEEDS_KEY.md`. Dabei fiel auf, dass drei der ursprünglichen zwölf inzwischen ein hörbares
Gate haben, das beim Zusammenstellen nur im Rezept stand; ihre „gebaut"-Angabe war damit falsch und ist
korrigiert.

**Ergänzung zu D-81 (Nutzer, 2026-09-12):** Die Nebenwirkung beim Pulse mit Duty < Smooth bleibt so. Sollte
sie sich beim Hören als störend erweisen, ist die Lösung eine **Kopplung im Generator** — Smooth an Duty
begrenzen —, nicht eine Änderung am Glättungsverfahren.

---

### D-83 · C · ENTSCHIEDEN 2026-09-12 · Space bei Mono-Eingang, und in welcher Reihenfolge
**Betrifft:** DESIGN 5.2 Space, `docs/DSP_NOTES.md` 7.3.

Ein M/S-Prozessor braucht ein Seitensignal. Bei Mono-Eingang — in FL der Normalfall — ist `L = R`, also
`S = 0`, und Width multipliziert null mit einer Zahl. Harmlos, aber ungeprüft, und deshalb jetzt getestet.

**Der interessantere Teil ist die Reihenfolge.** Das Panning wirkt auch auf Mono, es *erzeugt* die Breite.
Damit entscheidet die Reihenfolge, ob Width bei Mono etwas zu tun bekommt:

- **Width zuerst, Panning danach** (umgesetzt): bei Mono tut Width nichts, das Panning macht das Stereobild.
- Panning zuerst, Width danach: Width dehnt die frisch gepannte Bewegung zusätzlich und macht aus 45 %
  Pan-Auslenkung bis zu 63 % — die dokumentierte Range wird still verlassen.

**Entscheidung: Width zuerst.** Der zweite Weg ändert einen Range, ohne dass es irgendwo steht.

Geprüft ist beides: Mono mit Width 140 % und Pan 0 kommt unverändert heraus; Mono mit Pan 45 % wird
messbar stereo. Dazu ein dritter Fall, der in der Kette nicht vorkommt, aber nichts kaputt machen darf:
ein einzelner Kanal — weder Seite noch Panorama, also unverändert und kein Schreibzugriff auf einen
Puffer, den es nicht gibt.

**Nebenbefund zur Panning-Kennlinie:** DESIGN 5.2 nennt „Pan amount", aber kein Panning-Gesetz. Umgesetzt
ist gleiche Leistung (`cos`/`sin`), auf die Mitte normiert, damit Pan amount 0 exakt neutral ist — sonst
wäre Amount 0 es auch nicht. Lineares Panning hätte in der Mitte 3 dB weniger Leistung als außen, und bei
einer Bewegung über den Takt hört man diese Delle als Pumpen im Rhythmus der Shape. Die Mutationsprobe
misst genau das: Pegelschwankung über einen Zyklus, **0.08 dB bei gleicher Leistung gegen 3.08 dB
linear** — also praktisch die vollen 3 dB, die die Theorie vorhersagt. Grenze war vorher auf 2 dB gesetzt.

---

### D-84 · B · ENTSCHIEDEN 2026-09-12 · Characters vier Kennlinien stehen nirgends
**Betrifft:** DESIGN 5.2 Character, `docs/DSP_NOTES.md` 8.

Die Tabelle nennt Tape, Tube, SoftClip und Downsample-mild mit Gewichten, aber keine Formeln. Vier Namen
sind keine Spezifikation — „Tape" ist ein Marketingwort, solange nicht dasteht, welche Krümmung gemeint ist.
Festgelegt, mit der Begründung, warum gerade diese:

| Typ | Kennlinie | warum |
|---|---|---|
| Tape | `tanh(g·x)/tanh(g)` | weiche Knie, **ungerade** Harmonische, symmetrisch. Das ist der Bandsättigungs-Klang, und die Normierung hält den Vollausschlag bei 1 |
| Tube | `(tanh(g·x + b) − tanh(b)) / (tanh(g + b) − tanh(b))`, `b = 0.3` | asymmetrisch, also **gerade** Harmonische, vor allem die zweite. Genau das unterscheidet Röhre von Band. Der abgezogene Term entfernt den Gleichanteil, den die Asymmetrie sonst erzeugt |
| SoftClip | `x − x³/3`, außerhalb ±1 konstant ±2/3, normiert | die klassische kubische Kennlinie: bis etwa halbem Ausschlag fast linear, dann schnell weich begrenzend |
| Downsample-mild | Butterworth 4. Ordnung bei **3.5 kHz**, dann Halten über 4 Samples | **D-46, Option 1**, dort auf Phase 5 vertagt und hier umgesetzt: der Tiefpass vor der Dezimierung nimmt das Aliasing, das Halten den Lo-Fi-Klang. Kostet keine Latenz und lässt die Kettenreihenfolge frei |

**Drive** ist in dB gewürfelt (1–8 dB) und wird als Vorverstärkung `g` vor die Kennlinie gelegt; danach
wird auf den Pegel bei Vollausschlag zurücknormiert, damit Drive den **Klang** ändert und nicht die
Lautstärke — sonst tut Drive dasselbe wie Mix, und der Autogain arbeitet gegen beides.

**Tone** ist ein Tilt um 1 kHz, Range −3…+3, und die Einheit stand nicht dabei: es sind **dB**, an den
Enden des Bandes. Umgesetzt als Paar aus Tief- und Hochregal mit entgegengesetztem Vorzeichen, beide bei
1 kHz. Bei 0 ist es exakt die Identität, was die Neutral-Tabelle in 9.1 ohnehin verlangt.

---

### D-85 · A · ENTSCHIEDEN 2026-09-13 · Wow/Flutter braucht eine Latenz, die DESIGN 9.4 ausschließt
**Betrifft:** DESIGN 5.2 Character (Age), DESIGN 9.4, `dsp/ModuleChain`.

DESIGN 5.2 bündelt unter „Age (Tape) 0–40 %" **zwei** Effekte: Höhenverlust und Wow/Flutter. Der erste ist
ein Tiefpass und kostet nichts. Der zweite ist eine Tonhöhenmodulation, und die geht nur über eine
Delayline mit moduliertem Lesepunkt — also mit einer **Grundverzögerung**, mindestens so groß wie der
Modulationshub.

**Und da beißt es sich mit DESIGN 9.4, wörtlich:**

> „Modul-interne Dry/Wet-Mischung braucht keine Kompensation, weil kein Modul intern Latenz erzeugt."

Character hat einen Mix (30–70 %). Die Kette mischt das Modulergebnis gegen den **unverzögerten** Eingang.
Mit einer Grundverzögerung von zum Beispiel 5 ms ist das ein Kammfilter mit 200 Hz Zinkenabstand, mitten im
Signal, bei jedem Tape-Rezept mit Age > 0. Das ist kein Detail, das ist der Unterschied zwischen „warm" und
„hohl".

**Die gemeldete Plugin-Latenz löst es nicht.** Sie kompensiert den **globalen** Dry-Pfad (9.4), nicht die
Mischung um ein einzelnes Modul.

**Optionen:**
1. **Pro-Modul-Dry verzögern.** Die Kette hält für jedes Modul mit Latenz einen verzögerten Dry. Löst es
   grundsätzlich und wäre auch für alles Spätere richtig. Kostet einen Ringpuffer pro Modul mit Latenz und
   eine Änderung an 9.4, die dann nicht mehr behaupten darf, kein Modul erzeuge Latenz.
2. **Wow/Flutter streichen**, Age ist dann nur Höhenverlust. Billig, und ein Teil der Spezifikation fällt
   weg.
3. **Wow ohne Grundverzögerung**, also nur in eine Richtung ziehen. Geht nicht: ein Lesepunkt, der vor den
   Schreibpunkt läuft, liest Samples, die es noch nicht gibt.

**Empfehlung: Option 1**, aber **nicht heute nebenbei**. Sie ändert die Kette, die gerade sieben Module
tragen soll, und sie gehört gemessen (ein Kammfilter-Test, der vorher rot ist). Deshalb ist Character
vorerst **ohne Wow/Flutter** gebaut: Age ist der Höhenverlust, der Rest wartet auf diese Entscheidung.

Der Zeitpunkt ist ohnehin günstig: **Distortion bringt als nächstes den Oversampler** und damit das zweite
Modul mit interner Latenz. 9.4 sagt für den Fall schon, die Kette solle „innerhalb des oversampelten
Pfads" mischen — eine Sonderlösung für genau ein Modul. Option 1 macht daraus die allgemeine Regel und
räumt beide Fälle zusammen ab.

---

### D-86 · A · ENTSCHIEDEN 2026-09-12 · Chorus-Stimmen und Phaser-Stufen gehören ins Recipe
**Betrifft:** DESIGN 5.2 Modulation, `src/core/Recipe.h`, Generator-Version.

DESIGN 5.2 schreibt „Chorus: 2–3 Stimmen" und „Phaser: 4–8 Allpass-Stufen", ohne zu sagen, ob die Zahl
gewürfelt wird oder fest ist. Beides sind hörbare Unterschiede — zwei Stimmen klingen klarer als drei,
vier Kerben ruhiger als acht.

**Entscheidung: gewürfelt, und damit ins Recipe.** Was variiert und nicht im Recipe steht, ist weder aus
dem Seed reproduzierbar noch im Panel editierbar. Zwei neue Auswahlparameter:

- **Voices**: 2 oder 3, gleichgewichtet.
- **Stages**: 4, 6 oder 8, Gewichte 40/35/25. Nur gerade Zahlen: eine ungerade setzt eine Kerbe dorthin,
  wo ihr Partner sein sollte. Die Gewichtung bevorzugt die ruhigeren, weil das Plugin zurückhaltend sein
  soll — mehr Stufen heißt mehr Kerben heißt offensichtlicher Effekt.

**Generator-Version 2 → 3**, Golden-Dateien neu nach `docs/GOLDEN_REGEN.md`. Der Diff ist so sauber, wie er
nur sein kann: **kein einziges Rezept** ändert sich über die beiden angehängten Werte hinaus, weil ein
angehängter Auswahlparameter seine eigene `purpose` bekommt und keinen bestehenden Zug verschiebt. In
`hashes_v1.json` haben sich nur die Seed-Strings bewegt. Beide Kreuzvergleiche stimmen zu.

---

### D-87 · B · ENTSCHIEDEN 2026-09-13 · Der Chorus kostet 3 dB, weil er seine Stimmen durch ihre Anzahl teilt
**Betrifft:** DESIGN 5.2 Modulation, D-73, `docs/DSP_NOTES.md` 9.

Gemessen nach Space, Character und Modulation, über die 200 Golden-Seeds. Die Sättigung **ohne Gate** steigt
von 6 auf **10 von 132** (7.6 %) und reißt damit das 5-%-Kriterium aus D-73. Zugeordnet:

| Seed | aktive Module |
|---|---|
| V3-RD4Z-CBK | character **modulation** noise filter |
| V3-29VB-4YQ | filter **modulation** reverb |
| V3-R69W-B4Z | delay filter reverb **modulation** |
| V3-68VY-MAQ | **modulation** reverb |
| V3-DANF-Z46 | **modulation** time filter |
| V3-1H4H-NQR | **modulation** filter |
| V3-AWK6-V01 | filter **modulation** |
| V3-987M-6AG | delay character noise filter |
| V3-ZN0G-5W7 | distortion delay reverb filter |
| V3-0KTX-KQD | delay filter |

**Sieben der zehn haben Modulation**, und die letzten beiden saßen schon vorher an der Grenze. Der Zuwachs
ist also im Wesentlichen ein Modul.

**Die Ursache ist eine Zeile.** Der Chorus summiert zwei oder drei verzögerte Kopien und teilt durch ihre
**Anzahl**. Das ist richtig für Signale, die identisch sind, und falsch für Signale, die es nicht ganz sind:
zwei Kopien mit verschiedener Verzögerung sind bei tiefen Frequenzen gleichphasig und bei hohen nicht, und
im Mittel verliert die Summe durch `1/n` rund 3 dB. Für unkorrelierte Summanden wäre `1/√n` richtig.

**Optionen:**
1. **Durch `√n` teilen.** Der übliche Weg für teilweise korrelierte Summen, holt die 3 dB zurück und ändert
   am Klang nichts außer dem Pegel. Bei tiefen Frequenzen, wo die Stimmen wirklich gleichphasig sind, wird
   der Chorus dadurch um bis zu 3 dB lauter als der Eingang — der Limiter fängt es, aber es ist ein Effekt,
   der lauter macht, was er nicht soll.
2. **Durch `n` teilen lassen**, wie jetzt, und die Sättigung hinnehmen. Ein Chorus *ist* ein Kammfilter und
   darf leiser sein.
3. **Nach Pegel normieren**, also den Effektivwert des Ergebnisses auf den des Eingangs ziehen. Wäre exakt,
   ist aber ein zweiter Autogain im Modul, und den will die Architektur genau einmal geben (Glue).

**Empfehlung: Option 1.** Sie ist die übliche Wahl, sie ist eine Zeile, und die 3 dB, die sie zurückholt,
sind genau die, die dem Autogain jetzt fehlen. Option 3 verstößt gegen die Arbeitsteilung, Option 2 lässt
ein Kriterium reißen, das wir gerade erst mühsam erfüllt hatten.

**Nicht umgesetzt** — es ändert, wie jeder Seed mit Chorus klingt, und das gehört entschieden. Bis dahin
tragen die beiden Pegeltests ein `[!mayfail]` mit dieser Begründung.

**Nebenbefund:** Die K-gewichtete Regel reißt jetzt bei **5** Rezepten statt bei 0. Ob das dieselbe Ursache
ist, sagt die Messung nach der Entscheidung — wenn die 3 dB zurückkommen, sollten die meisten davon
verschwinden.

---

### Entscheidungen vom 2026-09-13

**D-85: Option 1, allgemeine Lösung.** Jedes Modul meldet seine interne Latenz, die Kette verzögert den
modul-eigenen Dry-Pfad um genau diesen Betrag. Die Sonderlösung für Distortion in DESIGN 9.4 entfällt und
wird zum Regelfall. Drei Vorgaben des Nutzers, alle umgesetzt:

1. **Die Modul-Latenz ist konstant.** Characters Tape-Delayline läuft bei jedem Typ und bei Age 0 — sonst
   schwankte die gemeldete Plugin-Latenz mit dem Seed. Bei Age 0 sitzt der Lesepunkt genau auf der
   Grundverzögerung, die Linie ist dann ein reines Delay und die Kette gleicht es aus.
2. **Die Summe geht in `getLatencySamples()`**, über alle registrierten Module. Der Latenz-Konstanz-Test
   prüfte bisher nur „größer als null" — er prüft jetzt zusätzlich, dass die Summe mindestens Glue-Lookahead
   plus Character-Grundverzögerung ist, sonst könnte ein Modul aufhören, seine Latenz zu melden, ohne dass
   es auffällt.
3. **Mutationsprobe:** Kompensation abgeschaltet, Character-Ersatz mit 144 Samples Latenz, Mix 50 %.
   Spektrumspreizung **240 dB gegen 2.6·10⁻⁶ dB**. Der Kammfilter ist unübersehbar.

**Ein Fund dabei, der größer ist als die Probe:** `PassThroughModule` — das Test-Double, an dem die
Kette seit Phase 3 geprüft wird — **meldete eine Latenz, die es nicht hatte**. Es gab `latencySamples`
zurück und reichte das Signal unverzögert durch. Damit haben alle Latenztests seit Phase 3 Buchhaltung
geprüft und keine Ausrichtung: die Kette durfte den Dry-Pfad falsch verzögern, ohne dass irgendetwas
anschlug. Das Double verzögert jetzt wirklich. Alle bestehenden Tests bleiben grün, die Lücke war also
glücklicherweise nur eine Lücke und kein Fehler — aber gefunden wurde sie nur, weil die neue Probe ein
Ergebnis lieferte, das genau verkehrt herum war.

**D-87: 1/√n, angenommen.** Umgesetzt, keine Versionserhöhung (das sitzt im Modul, nicht im Generator).

**reset()-Audit, wie verlangt:** Das Muster `= {}` auf einer Struktur mit Koeffizienten **und** Zustand kommt
an vier Stellen vor. Drei davon sind harmlos, weil die Struktur nur Zustand enthält:
`FilterModule::ChannelState` (zwei Integratoren), `ModulationModule`s `Allpass` (ein Zustand, der
Koeffizient kommt pro Aufruf) und `ModuleParams`. Die vierte war der gefundene Fehler in
`CharacterModule::AntiAlias`. **Kein weiterer Fund.**

Drei Strukturen tragen die Form aber weiterhin — `GlueModule::Biquad`, `CharacterModule::Tilt`,
`CharacterModule::AntiAlias::Section` —, und alle drei haben ein korrektes `reset()`, das nur den Zustand
löscht. Die strukturelle Trennung wäre trotzdem richtig, und es gibt einen zweiten Grund dafür: **es gibt
inzwischen drei unabhängige Biquad-Implementierungen** im Projekt. Das gehört zusammengelegt, ist aber ein
Aufräumschritt und keine Korrektur — als eigener Punkt notiert, nicht nebenbei erledigt.

---

### D-88 · A · ERLEDIGT 2026-09-13 · Der Pegelverlust liegt nicht im Glue — und mein letzter Bericht war an einer Stelle falsch
**Betrifft:** D-70, D-73, D-18, D-69.

**Zuerst die Richtigstellung.** Ich hatte gemeldet, einer der fünf K-gewichteten Ausreißer habe „kein
einziges gebautes Modul" und das deute auf Glue. Das war falsch: die Ausgabe meiner Diagnosezeile war
abgeschnitten. `V3-KDWT-HA1` ist **Distortion > Modulation > Glue**, also ein Flanger-Rezept. **Alle fünf
Ausreißer haben Modulation.**

**Glue verliert keinen Pegel.** In der vom Nutzer vorgegebenen Reihenfolge geprüft:

| Aufbau | Pegel gegen trocken | Autogain-Korrektur |
|---|---|---|
| Glue allein, eingefrorenes Signal | −0.10 dB | **0.00 dB** |
| Kette mit nur Glue in der Reihenfolge | −0.10 dB | **0.00 dB** |
| Ganze Engine, leeres Rezept | −0.10 dB | **0.00 dB** |
| Ganze Engine, V3-KDWT-HA1 | −0.83 dB | 2.36 dB |

Die ersten drei sind identisch. Der Unterschied kommt vom Rezept, nicht von Glue.

**Damit zur Frage, die du ausdrücklich gestellt hast: Nein.** D-70 und D-73 stehen **nicht** auf
verschobenen Zahlen. Glue war bei beiden Messungen transparent, und das ist jetzt als Test festgehalten
(`tests/GlueTransparencyTests.cpp`), damit die Frage nicht noch einmal offen ist. Die beiden Messungen
müssen nicht wiederholt werden.

**Dein Punkt 3 war trotzdem halb richtig.** Der Autogain misst gegen das richtige Dry — das Signal vor der
Kette, nicht nach Glue; sonst wären die ersten drei Zeilen oben nicht 0.00 dB. Aber er regelt **gegen etwas,
das er nicht sieht**, und das ist strukturell dasselbe Problem:

1. **Die asymmetrische Glättung verzerrt nach unten.** D-18 gibt 2 s nach oben und 250 ms nach unten. Wenn
   sich das Ziel bewegt — und die wandernden Kerben eines Flangers bewegen es —, steigt die Korrektur
   langsam und fällt schnell, verbringt also mehr Zeit unterhalb des Mittels. Gemessen an demselben Seed:
   **2.36 dB mit Glättung gegen 3.49 dB ohne**, also rund 1.1 dB Verlust allein daraus.
2. **Der Limiter nimmt Effektivwert, den der Autogain nie sieht.** Die Reihenfolge ist Width → Autogain →
   Limiter (D-69), der Autogain gleicht also auf den Pegel **vor** dem Limiter ab. Wo die angehobene Kette
   an die Decke stößt — bei diesem Seed dreimal — nimmt der Limiter danach wieder etwas weg, und das
   Ergebnis liegt unter dem Ziel. Bei Rezepten ohne Limiter-Eingriff (Klemmzähler 0) stimmt der Abgleich
   exakt.

**Optionen:**
1. **So lassen.** Beide Effekte sind klein (zusammen rund 1.5 dB im schlechtesten der 200 Rezepte) und
   beide folgen aus Entscheidungen, die aus guten Gründen getroffen wurden.
2. **Die Glättung symmetrisch machen.** Holt rund 1 dB. Preis: D-18 hat die Asymmetrie eingeführt, damit
   der Autogain einem Gate nicht hinterherläuft — symmetrisch würde er das wieder tun.
3. **Den Autogain nach dem Limiter messen lassen**, also die Regelschleife über den Limiter schließen.
   Löst Punkt 2 exakt, macht aber aus zwei unabhängigen Stufen eine Schleife mit zwei Zeitkonstanten. Das
   ist die Art Kopplung, die schwer zu beherrschen ist.
4. **Nur den Limiter-Eingriff zurückgeben**: der Limiter meldet, wie viel er genommen hat, der Autogain
   rechnet es in sein Ziel ein. Kein Regelkreis, nur eine Information mehr.

**Entscheidung (2026-09-13): Option 1 für jetzt.** Und **Option 4 ist die festgelegte Richtung** für das
Wiederaufgreifen — der Limiter meldet, wie viel er genommen hat, der Autogain rechnet es in sein Ziel ein.
Begründung, damit sie beim nächsten Mal nicht neu diskutiert wird: das ist **eine Information mehr statt
einer Schleife mit zwei Zeitkonstanten**. Option 3 würde aus zwei unabhängigen Stufen einen Regelkreis
machen, und zwei ineinander greifende Zeitkonstanten sind schwer zu beherrschen.

**Entschieden wird nach Noise**, im selben Durchgang wie die 5.3 % und die fünf K-gewichteten Ausreißer.
Dann ist die Kette bis auf Time vollständig, und alle drei Zahlen bewegen sich zum letzten Mal aus derselben
Ursache.

Ursprüngliche Empfehlung, zur Nachvollziehbarkeit: Option 1 für jetzt, Option 4 als Kandidat, falls sich
nach Distortion und Noise zeigt, dass mehr Rezepte den Limiter erreichen. Beide Effekte sind heute klein und gut verstanden; sie zu beheben, bevor
die letzten zwei Module da sind, hieße auf eine Kette zu optimieren, die es noch nicht gibt.

**Die 5.3 % bleiben stehen**, wie du gesagt hast.

---

### D-89 · B · ENTSCHIEDEN 2026-09-13 · Distortions fünf Kennlinien stehen nirgends
**Betrifft:** DESIGN 5.2 Distortion, `docs/DSP_NOTES.md` 10. Dieselbe Lücke wie D-84 bei Character.

Fünf Namen und Gewichte, keine Formeln. Festgelegt, mit dem Unterscheidungsmerkmal, das jede von den
anderen trennt — sonst sind es fünf Namen für dieselbe Sättigung:

| Typ | Kennlinie | was sie von den anderen unterscheidet |
|---|---|---|
| HardClip | `clamp(g·x, −1, 1)` | die **Ecke**. Eine Unstetigkeit in der Ableitung erzeugt Harmonische bis hinauf, die nur mit `1/n` abfallen — das ist der Grund, warum dieses Modul überhaupt einen Oversampler braucht |
| Foldback | über ±1 hinaus **zurückgefaltet** statt begrenzt, mehrfach | **nicht monoton**. Bei steigendem Eingang fällt der Ausgang wieder, was Harmonische erzeugt, die mit dem Pegel *springen* statt zu wachsen. Klingt metallisch, fast ringmoduliert |
| Waveshaper | `sin(π/2 · g · x)`, Argument auf ±π/2 geklemmt | weiche Knie **ohne** Ecke und **mit** Begrenzung: die Ableitung geht am Rand stetig auf null. Zwischen HardClip und Character, und dort, wo Foldback umkehrt, hält dieser |
| Bitcrush | Quantisierung auf `2^bits` Stufen, danach Halten über `rate` Samples | die einzige Kennlinie mit **Speicher**. Bits und Rate sind ganzzahlig (D-54): Zwischenwerte liegen zwischen den charakteristischen Stufen und bringen nichts, und gebrochene Dezimierung bräuchte Interpolation im Audiopfad |
| RingMod | `x · sin(2π·f·t)` | **keine Kennlinie**, sondern eine Multiplikation mit einem zweiten Signal. Erzeugt Summen- und Differenztöne statt Harmonischer, also unharmonische Partialtöne. `f` hat laut D-41 keinen Bezug zum Tempo |

**Drive** (4–18 dB) geht als Vorverstärkung vor die Kennlinie; danach wird auf den Pegel bei Vollausschlag
zurücknormiert, aus demselben Grund wie bei Character (D-84): sonst macht Drive leiser und tut dasselbe wie
Mix. RingMod und Bitcrush werden nicht rücknormiert — die eine ist keine Sättigung, die andere quantisiert
und ihre Amplitude ändert sich durch Drive nicht.

**Tone** (−6…+3) ist derselbe Tilt wie bei Character, und **Filter pre/post** entscheidet, ob er vor oder
nach der Kennlinie sitzt. Davor formt er, was verzerrt wird; danach, was die Verzerrung übrig lässt.

---

### D-90 · A · ENTSCHIEDEN 2026-09-13 · Die −120 dBFS aus D-44 sind mit einem Float-Oversampler nicht erreichbar
**Betrifft:** D-44, DESIGN 14, `docs/DSP_NOTES.md` 10.

D-44 legt fest: Distortion ist bypassed nicht bitgleich zum Trockensignal, weil der Oversampler weiterläuft,
und die Differenz muss unter **−120 dBFS** liegen. Ich hatte damals angemerkt, dass JUCEs
Equiripple-FIR das möglicherweise nicht schafft. Jetzt gemessen — und es ist schlimmer und interessanter als
gedacht.

**Zuerst ein Messfehler, der beinahe zur falschen Schlussfolgerung geführt hätte.** Die erste Messung las
**−45.6 dBFS** und sah nach einem schlechten Filter aus. Sie war es nicht: die echte Latenz des
Oversamplers ist **59.5 Samples**, also exakt ein halbes Sample gebrochen. Verglichen gegen das um die
*gerundete* Latenz verschobene Original misst man diese Rundung. Ein halbes Sample bei 160 Hz sind 0.6°
Phasenfehler, und 0.6° auf einem Sinus sind rund −46 dB. Der Messwert war also zu 100 % die Rundung und zu
0 % das Filter. Gegen die **exakte** Latenz gemessen sind es −80.9 dBFS.

**Dann der eigentliche Befund.** JUCEs Oversampling lässt eine eigene Auslegung zu, also durchprobiert:

| Auslegung | Latenz | Differenz bei Bypass |
|---|---|---|
| Standard-Equiripple | 59.5 Samples | **−80.9 dBFS** |
| Übergang 0.05, Sperrdämpfung −150 dB | 148.5 Samples | **−100.0 dBFS** |
| Übergang 0.02, Sperrdämpfung −190 dB | 472.5 Samples | **−100.0 dBFS** |

Die letzte Zeile ist die Antwort: **die dreifache Latenz bringt exakt nichts.** −100 dBFS ist der Boden der
**einfachen Genauigkeit**, nicht des Filterentwurfs. `juce::dsp::Oversampling<float>` rechnet in `float`, und
ein langer FIR verliert beim Akkumulieren genug Stellen, dass darunter nichts mehr geht. Die −120 dBFS sind
mit diesem Werkzeug **zu keinem Preis** erreichbar.

**Optionen:**
1. **Kriterium auf −80 dBFS setzen**, Standardauslegung behalten. −81 dBFS sind 13.5 Bit unter Vollausschlag
   und in jedem denkbaren Kontext unhörbar. Latenz 59.5 Samples, also 1.25 ms bei 48 kHz.
2. **Kriterium auf −100 dBFS**, schärfere Auslegung. Kostet **2.5-fache Latenz** (148.5 statt 59.5 Samples,
   3.1 statt 1.25 ms) für 19 dB, die unter einem Wert liegen, der schon unhörbar war. Und die Latenz zahlt
   **jeder** Seed, auch die ohne Distortion, weil der Oversampler immer läuft.
3. **In `double` rechnen.** Die Kette ist `float`; das hieße Umwandeln vor und nach jedem Block. Erreichte
   wahrscheinlich die −120, kostet aber Rechenzeit und eine Sonderbehandlung für genau ein Modul.

**Empfehlung: Option 1.** Der Unterschied zwischen −81 und −100 dBFS ist in beiden Fällen nichts, was ein
Ohr findet; der Unterschied zwischen 1.25 und 3.1 ms Latenz für das ganze Plugin ist real und wird von jedem
Seed bezahlt. Die Zahl −120 stammt aus der Überlegung „so nah an bitgleich wie möglich", und die richtige
Antwort darauf ist nicht ein teureres Filter, sondern die Feststellung, dass bitgleich mit einem
Oversampler im Pfad nicht zu haben ist.

**Nicht entschieden** — es ist deine Zahl aus D-44, und ich habe sie nur gemessen. Bis dahin trägt der
Bypass-Test ein `[!mayfail]` mit dieser Begründung.

**Nebenbefund, der bleibt:** Die gemeldete Latenz ist ganzzahlig, die echte nicht. Der halbe Sample
Unterschied erzeugt **keinen** Kammfilter — die erste Auslöschung läge bei der Samplerate selbst — sondern
eine leichte Höhenneigung in der modul-eigenen Mischung: rund −0.5 dB bei 10 kHz und −2 dB bei 20 kHz.
Beheben ließe sich das mit einem Allpass für ein halbes Sample, der aber selbst oben Phasenfehler macht.
Nicht umgesetzt, weil es ein kleineres Problem gegen ein anderes tauscht.

---

### D-91 · A · GEKLÄRT 2026-09-13 · Die Kette verliert 0.8 dB, seit der Oversampler immer läuft
**Betrifft:** D-17, D-44, D-88, DESIGN 9.4, 14.

Aufgefallen, als der Transparenz-Test aus D-88 nach dem Einbau von Distortion riss. Eine Kette mit **nichts
aktivem** misst jetzt:

| | vorher | jetzt |
|---|---|---|
| Pegel gegen trocken | −0.10 dB | **−0.79 dB** |
| Autogain-Korrektur | 0.00 dB | −0.01 dB |
| Sicherheitsklemmen des Limiters | 0 | **2** |

Der Autogain ist weiterhin bei null — er hat nichts zu korrigieren. Der Verlust kommt vom **Limiter**.

**Warum.** Der Oversampler läuft immer, auch bypassed (D-17, D-44), und ein linearphasiger FIR überschwingt
an steilen Flanken. Das eingefrorene Testsignal läuft bis an den Vollausschlag; das Überschwingen schiebt es
über die Decke des Limiters, und der nimmt es zurück. Vor Distortion fasste der Limiter nichts an, jetzt
arbeitet er auf **jedem** Rezept.

**Das ist kein Fehler in einem Modul, sondern der Preis einer Entscheidung**, die aus einem anderen Grund
richtig ist: Latenz konstant halten heißt, den Oversampler immer laufen zu lassen; ihn immer laufen zu
lassen heißt, sein Überschwingen immer zu haben.

**Optionen:**
1. **So lassen.** 0.8 dB, und der Limiter tut genau, wofür er da ist. Preis: alle Pegelzahlen des Projekts
   verschieben sich um diesen Betrag, und der Limiter hat auf jedem Rezept schon etwas getan, bevor der
   eigentliche Effekt anfängt.
2. **Kopfraum vor dem Oversampler**, etwa −1 dB, und danach zurück. Nimmt das Überschwingen von der Decke
   weg, ohne den Pegel zu ändern. Kostet eine Multiplikation und verschiebt das Problem exakt um den
   Betrag, den man wählt — was reicht, weil das Überschwingen eines Halbband-FIR beschränkt ist.
3. **Die Decke des Limiters senken.** Löst dasselbe, aber am falschen Ende: dann ist das ganze Plugin
   leiser, weil ein Modul überschwingt.
4. **Testsignal entschärfen.** Das eingefrorene Signal läuft bis ±1. Ein Signal mit 3 dB Kopfraum wäre
   realistischer — aber es ist eingefroren, und es zu ändern hieße, jede bisherige Messung zu entwerten.

**Empfehlung: Option 2.** Sie behebt die Ursache an der Stelle, an der sie entsteht, kostet nichts Hörbares
und lässt sowohl die Decke als auch das Testsignal in Ruhe. Der Kopfraum gehört dabei **in das Modul**,
nicht in die Kette, weil nur das Modul weiß, wie viel sein Filter überschwingt.

**Nicht umgesetzt** — es verschiebt wieder alle Pegelzahlen, und du hast festgelegt, dass die sich nach
Noise zum letzten Mal bewegen sollen. Der Transparenz-Test trägt bis dahin die neue Zahl mit dieser
Begründung statt der alten.

---

### Entscheidungen vom 2026-09-13, zweiter Satz

**D-90: Kriterium auf −80 dBFS, Standardauslegung.** Begründung des Nutzers: „Meine −120 waren eine Zahl
ohne Grundlage; du hast nachgewiesen, dass sie mit float nicht erreichbar ist und der Unterschied unhörbar."
Die Messreihe steht oben im Eintrag; **die dritte Zeile ist die tragende** — 472.5 Samples Latenz liefern
dasselbe Ergebnis wie 148.5, und das schließt den Filterentwurf als Ursache aus. D-44 ist damit in diesem
Punkt überholt.

**D-91: Kopfraum im Modul, aber nicht jetzt.** Umgesetzt wird er zusammen mit D-87, D-88 und den 5.3 %
**nach Noise**, damit sich alle Pegelzahlen einmal und aus nachvollziehbaren Ursachen bewegen.

---

### D-92 · B · ENTSCHIEDEN 2026-09-13 · Noise: fünf Typen und das fehlende Ereignismodell
**Betrifft:** DESIGN 5.2 Noise, `docs/DSP_NOTES.md` 11.

Dieselbe Lücke wie bei Character und Distortion, plus eine zusätzliche: **Density ist in Ereignissen pro
Sekunde angegeben und sagt damit die Rate, aber nicht die Form.** Wie lang ein Knacken ist, wie es abklingt
und wie die Ereignisse über die Zeit verteilt sind, stand nirgends.

| Typ | Klangquelle | Ereignisse |
|---|---|---|
| TapeHiss | weißes Rauschen, über Tone geneigt | keine, dauerhaft |
| Pink | rosa Rauschen (−3 dB/Oktave), aus weißem über ein Filternetzwerk | keine, dauerhaft |
| Radio | schmalbandiges Rauschen, Bandpass um 1.6 kHz mit Q 2 | keine, dauerhaft |
| Vinyl | leiser Grundteppich **plus** Knackser | ja |
| StaticBurst | nur Ereignisse, kein Teppich | ja |

**Das Ereignismodell**, für Vinyl und StaticBurst dasselbe mit anderen Zahlen:

- **Verteilung: Poisson.** An jedem Sample beginnt ein Ereignis mit der Wahrscheinlichkeit `Density / fs`,
  gezogen aus `hash(seed, "noise", sampleIndex, channel)`. Poisson und nicht ein fester Abstand, weil ein
  fester Abstand ein Metronom ist und Plattenknistern keins hat. Der Hash macht es trotzdem reproduzierbar:
  dieselbe Sampleposition, dasselbe Ereignis.
- **Länge:** Vinyl 0.5–3 ms, StaticBurst 10–60 ms. Die Länge wird pro Ereignis aus demselben Hash gezogen,
  mit einer anderen `purpose`.
- **Form:** sofortiger Anstieg, exponentieller Abfall über die Ereignislänge. Ein Knacken hat keine
  Einschwingzeit — der Anstieg ist der Klang.
- **Amplitude:** pro Ereignis zwischen 0.3 und 1.0 des Pegels gezogen. Gleich laute Ereignisse klingen
  künstlich, weil eine Platte keine gleich tiefen Kratzer hat.
- **Vorzeichen:** ebenfalls gezogen. Ein Knacken, das immer in dieselbe Richtung geht, erzeugt einen
  Gleichanteil.

**Die Pegelkopplung (Follow) — und warum die naheliegende Formel falsch ist.** Follow läuft von 0.5 bis 1.0
und koppelt den Rauschpegel an die Hüllkurve des Eingangs. Die naheliegende Lesart wäre

```
Gain = Pegel · ((1 − Follow) + Follow · Hüllkurve)
```

also „zu Follow-Anteil gekoppelt". Die ist **falsch**, weil bei Stille ein Rest stehen bleibt: bei
Follow 0.5 die Hälfte. Genau das soll die Kopplung verhindern — in den Pausen darf nichts rauschen.
Umgesetzt ist deshalb

```
Gain = Pegel · Hüllkurve^Follow
```

Bei Hüllkurve 0 ist das für jedes Follow > 0 exakt null. Follow steuert dann nicht *ob*, sondern *wie
schnell* das Rauschen dem Signal folgt: bei 0.5 hält es sich länger oben (Wurzel), bei 1.0 folgt es linear.
Das ist die musikalisch sinnvollere Bedeutung und die einzige, die die Zusage einhält.

---

### D-93 · A · ERLEDIGT 2026-09-13 · Das Ereignismodell kostet das Sechsfache an Rechenzeit
**Aufgelöst unten: „D-93, Auflösung".** Die Schätzung im Titel war zu hoch gegriffen — es war das
Eineinhalbfache, nicht das Sechsfache.
**Betrifft:** D-92, DESIGN 5.2 Noise.

Die volle Pegelerhebung über 200 Seeds brauchte vor Noise **12 Sekunden**, jetzt **71**. Die Ursache ist die
Zustandslosigkeit, die das Ereignismodell überhaupt erst reproduzierbar macht: um zu wissen, ob ein Sample
in einem Knacken liegt, schaut es **bei jedem Sample** bis zur längsten möglichen Ereignislänge zurück —
2881 Samples bei StaticBurst, mal zwei Kanäle. Das sind bis zu 5762 Hash-Berechnungen pro Sample.

**Die Zustandslosigkeit ist nicht verhandelbar** — sie ist der Grund, warum ein Loop-Sprung dieselben
Knackser liefert, und der Test dafür ist gerade grün geworden. Die Rückschau pro **Sample** ist es schon.

**Der Weg heraus:** die Rückschau einmal pro **Block** machen statt pro Sample. Am Blockanfang einmal über
die maximale Ereignislänge zurückschauen, die dabei gefundenen aktiven Ereignisse in einer kleinen Liste
halten und im Block nur noch fortschreiben. Das ist immer noch eine reine Funktion der absoluten Position —
die Liste wird aus ihr abgeleitet und nicht mitgeschleppt —, kostet aber den Faktor Blockgröße weniger,
also rund 512-mal weniger bei den üblichen Blöcken.

**Nicht umgesetzt**, weil es den Ereignispfad umbaut und die Sitzung am Ende ihres Kontingents ist. Es
gehört in denselben Durchgang wie D-87, D-88, D-91 und die 5.3 %, und es ist von den fünf der einzige
Punkt, der nichts am **Klang** ändert — nur an der Rechenzeit.

**Was die CPU-Messung heute sagt:** die Zahl aus Phase 3 (0.78 % eines Kerns für vier Module) ist überholt
und muss nach diesem Umbau neu erhoben werden, zusammen mit dem Ziel „unter 3 %" aus Phase 7.

---

### D-91, Nachtrag vom 2026-09-13 · Meine Erklärung war falsch, und die Korrektur ändert nichts

Ich hatte empfohlen, Kopfraum um den Oversampler zu legen, mit der Begründung: der FIR überschwingt, das
eingefrorene Signal läuft bis Vollausschlag, das Überschwingen trifft die Decke des Limiters. Der Nutzer hat
das angenommen. **Es war falsch.**

Umgesetzt — 1 dB vor den Filtern weg, danach zurück — und gemessen:

| | Pegel der leeren Kette |
|---|---|
| ohne Kopfraum | **−0.787761 dB** |
| mit 1 dB Kopfraum | **−0.787761 dB** |

Bitgenau derselbe Wert. Im Nachhinein ist klar, warum: ein Faktor vor den Filtern und sein Kehrwert danach
skalieren das Überschwingen mit. Der Ausgangsspitzenwert ist unverändert, also ändert sich am Limiter
nichts. Das war vorhersagbar und ich habe es nicht vorhergesagt.

**Und die Gleichheit sagt mehr als das:** sie schließt **jede** Ursache aus, die mit dem Pegel skaliert. Was
auch immer die 0.8 dB nimmt, es ist nicht das Überschwingen an einer festen Decke.

**Damit ist D-91 wieder offen, und zwar weiter unten als vorher.** Bekannt ist:

- Der Autogain korrigiert dabei um −0.006 dB, tut also nichts. Es ist nicht der Autogain.
- Der Limiter meldet zwei Sicherheitsklemmen, was für 0.8 dB Effektivwert nicht reicht.
- Der Verlust erschien exakt mit dem Einbau von Distortion und verschwindet nicht mit Kopfraum.

Nicht geprüft — und das wäre der nächste Schritt: den Limiter einzeln umgehen, so wie Glue in D-88
umgangen wurde. Das ist dieselbe Methode, die dort funktioniert hat, und sie hätte hier vor der Empfehlung
stehen müssen statt danach.

Der Kopfraum ist wieder entfernt. Ein Eingriff, der nichts bewirkt, aber erklärt aussieht, ist schlimmer als
keiner.

---

### D-94 · B · ERLEDIGT 2026-09-14 · Spezifiziert und nie gebaut — Bestandsaufnahme
**Betrifft:** DESIGN, CLAUDE.md 3. Auf Wunsch des Nutzers eine **Liste**, keine Umsetzung.

Anlass: der Laufzeit-Hash aus CLAUDE.md war seit Phase 0 spezifiziert und existierte nicht. Er fiel erst
auf, als Noise ihn brauchte — also fünf Phasen später. Dieselbe Frage für alles andere.

**Fehlt und wird erst später gebraucht (erwartbar, kein Befund):** `gui/StageView`, `ChainBar`,
`ModulePanel`, `SeedMenu`, `Widgets` (Phase 4), `persist/Favorites`, `persist/History` (Phase 7),
`docs/SEED_FORMAT.md` (Phase 7).

**Fehlt und ist nicht offensichtlich später:**

1. **`dsp/TailManager`** — steht in CLAUDE.md 3 als Teil der Sollstruktur und in DESIGN als das, was beim
   Umschalten der Kette die Fahnen von Delay und Reverb überblendet. Beide Module melden bereits
   `hasTail() == true`, und **niemand liest das**. Heute heißt das: ein Shuffle schneidet eine Reverbfahne
   hart ab. Das ist hörbar und es gibt keinen Eintrag dazu.
2. **`dsp/Analyzer`** — ebenfalls in CLAUDE.md 3. Wofür genau, steht nirgends; vermutlich die Anzeige in
   der GUI. Braucht eine Entscheidung, bevor Phase 4 ihn voraussetzt.
3. **`core/Overrides`** — CLAUDE.md 3 nennt eine eigene Datei; die Struktur lebt heute in `ChainState.h`.
   Kosmetisch, aber die Sollstruktur stimmt dann nicht.
4. **Zwei komplette A/B-Ketten** (DESIGN 12.2, „alle Module inklusive Oversampler"). Das ist eine Aussage
   über Speicher und CPU, die bisher nirgends eingerechnet ist — mit elf Modülen doppelt.
5. **Der Modified Seed** (DESIGN 4.1: Seed plus Base32-kodiertes Delta). Das Delta-Format ist beschrieben,
   `Recipe.h` verweist an mehreren Stellen darauf („gleiche Quantisierung wie später das
   Modified-Seed-Delta"), gebaut ist nichts. Phase 7, aber die Quantisierung hängt davon ab.

**Die Lehre daraus, die über die Liste hinausgeht:** Der Laufzeit-Hash fiel auf, weil ein Modul ihn
brauchte. TailManager fällt nicht auf, weil `hasTail()` niemandem weh tut, wenn es niemand liest. Eine
Zusage, die nur in einem Dokument steht und von keinem Test berührt wird, ist nicht überprüfbar — und das
ist derselbe Befund wie bei der Versionsprüfung in `check_golden.py` und beim Test-Double mit der erlogenen
Latenz.

---

### D-94, Abschluss vom 2026-09-14 · Die Liste ist leer, und der erste Punkt wurde anders geschlossen

Alle fünf Punkte sind erledigt. Vier davon so, wie man es erwartet — indem das Fehlende gebaut wurde:

| | |
|---|---|
| `dsp/TailManager` | Phase 6, 300-ms-Equal-Power-Crossfade (D-100) |
| `dsp/Analyzer` | Phase 6, drei Bandpässe, sechs Atomics (D-28, D-103) |
| Zwei komplette A/B-Ketten | gemessen: eine Instanz hält beide, das Verhältnis steht in D-97 und D-120 |
| Der Modified Seed | Phase 7, `docs/SEED_FORMAT.md`, Encode und Decode mit Rundfahrt-Tests (D-117) |
| `core/Overrides` als eigene Datei | 2026-09-14 getrennt; die Regeln bleiben in `OverrideRules.h` |

**Der erste Punkt der Liste wurde nicht durch einen Aufrufer geschlossen, sondern durch die Entscheidung,
die ihn überflüssig gemacht hat.** `IEffectModule::hasTail()` war der Fall, mit dem diese ganze
Bestandsaufnahme begann: elf Module beantworteten ihn, niemand las ihn. Der TailManager, für den er gedacht
war, ist längst gebaut — und liest ihn trotzdem nicht, weil **D-21 entschieden hat, die ganze Kette zu
überblenden** statt nur Delay und Reverb. Damit muss der Crossfade nie wissen, welches Modul nachklingt.
Ein Aufrufer wird nicht mehr kommen.

`hasTail()` ist deshalb am 2026-09-14 **entfernt** worden, aus der Schnittstelle, aus allen elf Modulen und
aus dem Test-Double. An seiner Stelle steht ein Kommentar mit diesem Grund — denn ohne ihn baut jemand die
Methode aus derselben Überlegung wieder ein, aus der sie ursprünglich entstand: „der TailManager muss doch
wissen, was nachklingt". Muss er nicht, seit D-21.

**Das ist der zweite Weg, eine solche Zusage aufzulösen, und er gehört genauso dokumentiert wie der erste.**
Eine Schnittstelle, die elf Klassen pflegen und niemand liest, ist Ballast, den das zwölfte Modul
mitpflegen würde. „Nie gebaut" hat zwei Ausgänge: bauen, oder begründet streichen.

---

### D-91, Auflösung · Der Oversampler überschwingt um 2.35 dB, der Limiter holt es zurück

Bisektion nach der Methode aus D-88, Stufen einzeln umgangen, **Effektivwert und Spitzenwert getrennt**
gemessen — die Trennung war der entscheidende Hinweis des Nutzers:

| Aufbau | RMS | Spitzenwert |
|---|---|---|
| Vollbild | **−0.788 dB** | −0.300 dB |
| Limiter umgangen | −0.007 dB | **+2.351 dB** |
| Oversampler umgangen | −0.100 dB | −0.300 dB |
| beide umgangen | 0.000 dB | 0.000 dB |

Die zweite Zeile ist die Antwort. Ohne Limiter ist der **Effektivwert unverändert** und der **Spitzenwert
2.35 dB zu hoch**. Der Oversampler nimmt also keine Energie weg, er fügt Spitzen hinzu — und der Limiter
nimmt genau die zurück, was breitbandig 0.8 dB Effektivwert kostet.

**Der Mechanismus meiner ursprünglichen Erklärung war damit richtig, die Schlussfolgerung falsch.** Der
Kopfraum konnte nicht helfen, weil das Überschwingen **proportional** ist: 2.35 dB über dem Eingangspitzenwert,
egal auf welchem Pegel der steht. Ein Faktor davor und sein Kehrwert danach ändern daran nichts. Das hätte
ich vor der Empfehlung ausrechnen können.

**Warum 2.35 dB so viel ist:** Das eingefrorene Testsignal ist auf ±1 **geklemmt** — `drumLoop` endet auf
`jlimit(-1, 1, …)`. Geklemmte Spitzen sind Ecken, und Ecken sind der schlechteste Fall für einen
linearphasigen FIR: das Gibbs-Überschwingen sitzt genau dort. Mit unbeschnittenem Material wäre es
deutlich kleiner.

**Damit ist es kein Fehler.** Der Limiter tut genau, wofür er da ist, an einem Signal, das ihm den härtesten
denkbaren Fall vorlegt.

**Optionen, falls die 0.8 dB trotzdem stören:**
1. **So lassen.** Der Wert gilt für ein geklemmtes Vollpegelsignal und ist der Worst Case, nicht der
   Normalfall.
2. **Polyphase-IIR statt FIR.** Kein Gibbs-Überschwingen, und die Latenz fiele von 59.5 auf **4.4 Samples** —
   das ist nebenbei ein Zehntel. Preis: nicht linearphasig, also Phasenverzerrung im Hochton. Für eine
   Verzerrungsstufe ist das vertretbar; für ein Modul, das auch bypassed im Pfad liegt, gehört es gehört.
3. **Testsignal entschärfen.** Nein — es ist eingefroren, und jede bisherige Messung hinge daran.

**Empfehlung: Option 1 jetzt, Option 2 zur Prüfung beim Hörtest.** Die 4.4 statt 59.5 Samples sind das
eigentlich Interessante an Option 2: sie würden die Plugin-Latenz fast halbieren.

Festgehalten ist die Bisektion als Test (`tests/LevelBisectionTests.cpp`), damit die vier Zahlen nicht
unbemerkt wandern.

---

### D-95 · A · ENTSCHIEDEN 2026-09-13 · Der ganze Pegelverlust hängt am Clip des Testsignals
**Betrifft:** D-91, D-73, `tests/TestSignal.h`.

Das eingefrorene Signal endet auf `jlimit(-1, 1, …)`, misst also gegen den härtesten denkbaren Eingang. Auf
Wunsch des Nutzers eine zweite Variante ergänzt: **dieselbe Schleife, um 3 dB leiser, ohne Clip**
(`drumLoopWithHeadroom`). Beide gemessen:

| Signal | Limiter | RMS | Spitzenwert |
|---|---|---|---|
| geklemmt | aus | −0.007 dB | **+2.351 dB** |
| geklemmt | an | **−0.788 dB** | −0.300 dB |
| 3 dB Kopfraum | aus | −0.007 dB | +1.983 dB |
| 3 dB Kopfraum | an | **−0.007 dB** | +1.983 dB |

**Mit Kopfraum tut der Limiter gar nichts.** Der Verlust ist exakt null, und die letzten beiden Zeilen sind
identisch — der Limiter greift nicht ein Mal ein.

Das Überschwingen bleibt: 1.98 dB statt 2.35, der FIR klingelt also auch an ungeklemmten Transienten. Aber
es erreicht die Decke nicht mehr, weil das Signal 3 dB darunter startet.

**Die Antwort auf die Frage lautet damit: alles.** Die 0.8 dB hängen vollständig am Clip. Mit Material, wie
es aus einem Mixer-Kanal kommt, ist die Kette transparent.

**Was daraus folgt, und was nicht:**

- **D-91 ist erledigt.** Kein Fehler, kein Eingriff nötig, und der Kopfraum-Versuch war doppelt vergeblich —
  er konnte nicht wirken, und es gab nichts zu beheben.
- **Die 5-%-Grenze steht auf dem Stresssignal.** Das ist als Absicherung sinnvoll, aber die Zahl ist
  pessimistisch. Ob die Grenze weiter am geklemmten Signal gemessen wird oder am realistischen, ist eine
  eigene Entscheidung — und sie gehört in die Neumessung nach D-88, nicht davor.
- **Beide Signale bleiben.** Das geklemmte ist der Stresstest, das andere der Normalfall. Keines ersetzt
  das andere, und beide sind eingefroren.

---

### D-96 · C · OFFEN · Polyphase-IIR statt FIR im Oversampler
**Betrifft:** D-90, D-91, DESIGN 9.4.

Beim Vermessen des Oversamplers nebenbei gemessen, hier festgehalten, damit es nicht verlorengeht:

| | FIR Equiripple, 2 Stufen | Polyphase-IIR, 2 Stufen |
|---|---|---|
| Latenz | **59.5 Samples** | **4.4 Samples** |
| Gibbs-Überschwingen | ja, 2.0–2.4 dB | keines |
| Phase | linear | nicht linear |

Die Latenz ist der eigentliche Punkt: 4.4 statt 59.5 Samples würde die gemeldete Plugin-Latenz **fast
halbieren** (heute Glue 48 + Character 144 + Distortion 60 bei 48 kHz). Dazu verschwände das Überschwingen
aus D-91 ganz.

Preis ist die nicht lineare Phase. Für eine Verzerrungsstufe ist das üblich und vertretbar; für ein Modul,
das auch **bypassed** im Pfad liegt, ist es eine Hörfrage — jedes Rezept ohne Distortion bekäme dann eine
Phasenverzerrung im Hochton geschenkt.

**Entscheidung vertagt bis zum Hörtest**, wie vom Nutzer festgelegt: bis dahin bleibt der FIR. Baubar sind
beide Varianten mit einer Zeile Unterschied.

---

### D-97 · A · ENTSCHIEDEN 2026-09-13 · Zwei komplette Ketten kosten 6.9 % eines Kerns — und eine allein schon 3.4 %
**Betrifft:** DESIGN 12.2, TASKS Phase 7 (Ziel unter 3 %), D-93.

Gemessen, bevor der Crossfade darauf gebaut wird: alle elf Module aktiv, 48 kHz, **64 Samples pro Block**,
zehn Sekunden Audio.

| | CPU (ein Kern) | dominante Puffer |
|---|---|---|
| eine Kette | **3.43 %** | **2022 kB** |
| zwei Ketten | **6.92 %** | 4044 kB |
| Faktor | 2.02 | 2.00 |

**Der Faktor ist sauber zwei.** Eine zweite Kette kostet eine zweite Kette und nichts Schlimmeres — das ist
die architektonische Aussage, und sie ist als Test festgehalten.

**Die absoluten Zahlen sind das Problem.** Das Ziel aus TASKS Phase 7 lautet „unter 3 % auf einem aktuellen
Desktop-Kern", und **eine** Kette liegt schon darüber. Zwei wären mehr als das Doppelte des Ziels.

**Aber die Zahl ist nicht die endgültige.** Der größte Einzelposten ist mit hoher Wahrscheinlichkeit das
Ereignismodell aus D-93, das bei **jedem Sample** bis zu 2881 Samples zurückschaut, mal zwei Kanäle. Der
Umbau auf blockweise Rückschau ist der Faktor Blockgröße — bei 64 Samples also rund 64-mal weniger für
diesen Anteil. Wie viel vom Gesamtbild das ist, sagt erst die Messung danach.

**Die Reihenfolge, die sich daraus ergibt:** erst D-93, dann diese Messung wiederholen, **dann** über
DESIGN 12.2 entscheiden. Eine Architekturentscheidung auf einer Zahl zu treffen, von der ein bekannter
Posten noch abzuziehen ist, wäre derselbe Fehler wie das Entscheiden gegen einen Zwischenstand.

**Zum Speicher:** 2 MB pro Kette, davon **1.5 MB allein die Delayline** — vier Sekunden Stereo bei 48 kHz,
und sie ist auf die längste Zeit ausgelegt, die das Rezept würfeln kann (D-68). Vier Megabyte für zwei
Ketten sind für ein Plugin unauffällig; die Delayline wäre trotzdem der erste Ort, an dem man spart, wenn
es je knapp wird.

**Noch nicht bekannt, weil der TailManager nicht gebaut ist:** ob die zweite Kette überhaupt dauerhaft
laufen muss oder nur während der 300 ms des Crossfades. Läuft sie nur dann, ist die Spitzenlast das
Doppelte und die Dauerlast unverändert — und dann ist die ganze Frage klein. DESIGN 12.2 sagt dazu nichts,
und das ist die eigentliche Lücke.

**Entscheidung (2026-09-13): Die zweite Kette läuft nur während des Crossfades.** Begründung des Nutzers:
die alte Kette wird nicht mehr gebraucht, sobald sie ausgeblendet ist; sie 300 ms weiterlaufen zu lassen,
damit Fahnen ausklingen, ist der ganze Zweck. Dauerhafte Doppelrechnung wäre eine Verdopplung der Grundlast
für einen Nutzen, den es nur beim Umschalten gibt.

Damit ist die **Dauerlast unverändert** und die Spitzenlast für 300 ms doppelt. Die Kostenfrage für
DESIGN 12.2 ist damit weitgehend erledigt, und 12.2 ist entsprechend ergänzt.

Zwei Festlegungen zur Bauform, ebenfalls in 12.2 eingetragen: **Zeigertausch statt Zustandskopie** (die
auslaufende Kette *ist* die alte), und **Allokation in `prepareToPlay`** für beide Ketten, nicht beim
Shuffle — Speicher ist billig, Allokation im Audio-Thread verboten.

Offen bleibt nur noch die **absolute** Zahl: 3.43 % für eine Kette liegt über dem Phase-7-Ziel von 3 %. Sie
wird nach D-93 neu erhoben, bevor daraus etwas gefolgert wird.


---

### D-93, Auflösung · Blockweise Rückschau: 3.43 % auf 1.98 %, und die Sechs war eine Eins-Komma-Fünf

Umgebaut wie beschrieben: die klingenden Ereignisse stehen in einer festen Liste (64 Plätze, im Mittel gut
einer belegt), die im Block fortgeschrieben und nur dann aus der absoluten Position **neu hergeleitet**
wird, wenn sie nicht fortgeschrieben werden darf — bei einem Sprung in der Songposition, bei einem
Typwechsel und bei einer Änderung der Ereignisrate. Die Zustandslosigkeit bleibt damit erhalten: die Liste
ist hergeleitet, nicht mitgeschleppt.

**Die Messung, A/B auf demselben Binary** (beide Pfade stehen im Code, umschaltbar über `EventMode`):

| | Rückschau pro Sample | Ereignisliste | Verhältnis |
|---|---|---|---|
| eine volle Kette, 48 kHz, 64 Samples/Block | 3.45 % eines Kerns | 1.98 % | **1.74×** |
| zwei Ketten | 6.89 % | 3.61 % | 1.91× |
| volle Pegelerhebung, 200 Seeds | 71.7 s | 47.9 s | 1.50× |

**Nachtrag (D-101): von dieser Tabelle gilt nur die rechte Spalte.** Die absoluten Prozentzahlen stammen
aus Einzelmessungen ohne Wiederholung; dieselbe Kette maß später am Tag 3.54 % statt 1.84 %, ohne
Codeänderung. Die Verhältnisse wurden rücken an rücken gemessen und stehen.

**Die Folgerung „damit liegt eine Kette unter dem Phase-7-Ziel von 3 %" ist zurückgezogen.** Sie stand auf
einer einzelnen Messung. Was das Ziel angeht, entscheidet eine Messung auf der Zielmaschine unter
Hörbedingungen. Zwei Ketten liegen mit 3.61 % darüber, aber die laufen nach der Entscheidung in D-97 nur
während der 300 ms des Crossfades — die Dauerlast ist 1.98 %.

**Meine Schätzung war zu hoch, und das ist der Teil, der festgehalten gehört.** D-93 stand unter der
Überschrift „kostet das Sechsfache", hergeleitet aus 12 s vor Noise gegen 71 s danach. Diese Zuordnung war
falsch: zwischen den beiden Messungen sind nicht nur Noise, sondern auch Space, Character, Modulation und
vor allem der **immer laufende 4×-FIR-Oversampler** in Distortion dazugekommen. Das Ereignismodell hat
1.47 % eines Kerns gekostet, nicht 2.9 % — real, messbar und den Umbau wert, aber eben nicht der Löwenanteil.
Der Löwenanteil ist jetzt woanders, und wo, ist nicht gemessen. **Wer eine Zahl aus einer Differenz zweier
Messungen herleitet, muss sagen, was sich zwischen ihnen sonst noch geändert hat.**

**Eine Nebenentscheidung, die aus dem Umbau folgt: Density wird nicht mehr geglättet.** Sie war es vorher,
und die Glättung hätte den Umbau unmöglich gemacht — eine Wahrscheinlichkeit, die sich bei jedem Sample
einer 20-ms-Rampe ändert, zwingt zur Neuherleitung bei jedem Sample. Begründung, warum das unschädlich
ist: Density ist eine **Rate**, keine Verstärkung. Ein Sprung ändert, wie oft der nächste Knackser beginnt,
und lässt die schon klingenden unangetastet; es gibt keine Unstetigkeit im Signal, also nichts zu zippern.
Die anderen vier Parameter des Moduls bleiben geglättet. Eingetragen in DSP_NOTES 11.6.

**Die Prüfung:** die alte Formulierung bleibt als `EventMode::perSampleLookback` im Code stehen — sie ist
die Definition, die Liste ist die Optimierung. Ein neuer Test rendert beide und vergleicht **bitgenau**,
bei voller Dichte (20 Ereignisse pro Sekunde, so dass ständig mehrere gleichzeitig klingen), bei drei
Blockgrößen und nach einem Rücksprung.

**Mutationsproben, zwei Stück:**

1. **Nie neu herleiten bei einem Positionssprung** (die naheliegende Fehlimplementierung: einfach immer
   fortschreiben). Der neue Gleichheitstest wird **rot**, und der bestehende Loop-Test ebenfalls — dort mit
   `-inf`, weil ein mitgeschlepptes Ereignis nach dem Sprung eine negative Rückschau bekommt und die
   Exponentialfunktion explodiert.
2. **Die Summe in umgekehrter Reihenfolge.** Blieb **grün** — und das ist ein Befund über den Test, nicht
   über die Implementierung. Der Ausgang ist `float`; die Unterschiede einer umsortierten `double`-Summe
   liegen unterhalb des letzten Bits. Die Behauptung „die Reihenfolge ist Teil des Ergebnisses" stand schon
   als Kommentar im Code und wäre unbelegt geblieben; sie ist korrigiert statt stehen gelassen.

**Was die erste Probe außerdem gezeigt hat:** der bestehende Loop-Test lief mit Density 2 pro Sekunde. Bei
dieser Rate klingt in etwa sechs Prozent aller Samples überhaupt ein Ereignis — ein Modul, das seine Liste
über den Sprung schleppt, wäre dort mit hoher Wahrscheinlichkeit durchgekommen. Der Test läuft jetzt mit
Density 20. Derselbe Befund wie beim Test-Double mit der erlogenen Latenz: eine Prüfung, die den Fehlerfall
statistisch selten trifft, prüft nichts.

**Nebenbefund, nicht behoben:** `NoiseModule::toneDb` wird gesetzt, geglättet und pro Sample
weitergedreht — und **nirgends gelesen**. Der Tone-Parameter des Noise-Moduls tut nichts. DESIGN 5.2 führt
ihn auf. Nicht in diesem Durchgang angefasst, weil D-93 die Rechenzeit betrifft und nicht den Klang; er
ändert Pegel und Klangfarbe und gehört damit in denselben Durchgang wie die Neumessung. Der Suchlauf nach
demselben Muster über alle elf Module steht in **D-98** — es sind vier Fälle, nicht einer.

---

### D-97, Nachtrag · Die offene absolute Zahl ist beantwortet

3.43 % für eine Kette war die Zahl mit der Rückschau pro Sample. Nach D-93 sind es **1.98 %**, also unter
dem Phase-7-Ziel von 3 %. Zwei Ketten kosten 3.61 %, Faktor 1.82 — der als Test festgehaltene Korridor
(zwischen 1.7 und 2.3) hält. Die dominanten Puffer sind unverändert 2022 kB pro Kette, davon 1500 kB
Delayline.

---

### D-98 · A · ERLEDIGT · Vier Parameter, die gewürfelt und nie gelesen werden — und die Prüfung, die das strukturell fände
**Betrifft:** DESIGN 5.2 (Distortion, Noise, Reverb), D-19, D-93, D-94. Auf Wunsch des Nutzers ein
**Suchlauf mit Ergebnisliste, keine Reparatur.**

Anlass: `NoiseModule::toneDb` wird gesetzt, geglättet, pro Sample weitergedreht — und nirgends gelesen. Die
Frage des Nutzers war, ob das der einzige Fall ist. Er ist es nicht.

**Wie gesucht wurde** (nicht durch Nachlesen, sondern mechanisch, Skripte im Scratchpad):

1. Pro Modul die in `setParams` beschriebenen Member sammeln, dann die Rümpfe von `setParams`, `prepare`
   und `reset` ausblenden und zählen, wie oft der Member im Rest der Datei noch vorkommt — ohne reine
   Buchhaltung (`skip`, `reset`, `setTargetValue`). Ein Member mit null Treffern wird geschrieben und nie
   benutzt.
2. Pro Modul alle gelesenen **Recipe-Indizes** sammeln (`params.value(N)` im Modul, `recipe.param(...)`
   und `shaping.value(N)` in der Engine) und gegen die Länge der Tabelle in `Recipe.h` halten. Ein Index,
   den niemand liest, ist ein toter Parameter.

Beide Läufe brauchen Nacharbeit, weil sie Falschmeldungen erzeugen: **Mix** wird von keinem Modul gelesen,
sondern von `RecipeApplier` über `mixIndex` (das ist so gewollt, DESIGN 5.1), und `filterBlendIndex` wird
über eine Konstante statt über eine Ziffer gelesen. Nach Abzug dieser beiden Muster bleiben:

**Tot — gewürfelt, in der Spezifikation, kommt nirgends an:**

| Modul | Index | Parameter | DESIGN | Befund |
|---|---|---|---|---|
| Noise | 3 | Tone (−6…+6) | 5.2 Noise | in `toneDb` eingelesen, geglättet, **nie gelesen** |
| Distortion | 5 | Tone (−6…+3) | 5.2 Distortion | `setParams` liest Index 5 **überhaupt nicht** |
| Distortion | 6 | Pre/Post-Filter (50/50) | 5.2 Distortion | `setParams` liest Index 6 **überhaupt nicht**; im Modul existiert kein Filter |

Distortion hat damit **zwei von acht** Parametern, die der Generator würfelt, die im Seed stehen, die im
Golden-File stehen — und die nichts tun. Das Modul hat gar keine Klangregelung.

**Halb tot — erreicht das Rezept, aber nie das Modul:**

| Modul | Index | Parameter | Befund |
|---|---|---|---|
| Reverb | 0 | Type (Room/Plate/Hall) | `paramRange` leitet daraus die Bereiche für Decay und Predelay ab, also **wirkt** der Typ. `ReverbModule` kennt ihn aber nicht: es gibt keinen Codepfad, der Room von Plate unterscheidet. D-19 hat „drei Parameterprofile (Room kurz/**dicht**, Plate **hell**, Hall lang)" entschieden; gebaut sind die Zeiten, nicht die Dichte und nicht die Helligkeit. |

**Was der Suchlauf *nicht* beweisen kann, und das ist der eigentliche Punkt.** Er zeigt, dass ein Member
mindestens einmal gelesen wird. Er zeigt nicht, dass der gelesene Wert am Ausgang ankommt. Fünfzehn der
Member haben genau **eine** Verwendung; jede davon von Hand nachzuprüfen ist genau die Methode, die hier
versagt hat. Die Liste oben ist deshalb eine untere Schranke, keine Entwarnung.

---

**Die strukturelle Prüfung, die das abfangen würde: ein Parameter-Wirkungstest.**

Für jeden Modul-Parameter aus `paramTable`: Rezept bauen, in dem nur dieses Modul aktiv ist, den Parameter
einmal auf den kleinsten und einmal auf den größten Wert setzen, sonst nichts ändern, beide durch
`ShuffleEngine` rendern und verlangen, dass sich die Ausgänge **unterscheiden**. Ein Parameter, den niemand
liest, kann den Ausgang nicht ändern.

Warum das mehr ist als der Einzelfund:

- Es ist **generisch über `paramTable`**. Ein neuer Parameter ist in dem Moment abgedeckt, in dem er in die
  Tabelle kommt — niemand muss daran denken.
- Es läuft **durch dieselben Objekte wie die Auslieferung** (CLAUDE.md 1.3), nicht über einen Nachbau.
- Es prüft die **Wirkung**, nicht die Zuweisung, und fällt deshalb nicht auf ein `toneDb` herein, das
  fleißig geglättet wird.
- Es macht die fünfzehn Einzelnachweise überflüssig, die von Hand niemand seriös führt.

Zwei Dinge, die es können muss, sonst meldet es falsch:

- **Bedingte Parameter.** `Bits` wirkt nur bei Bitcrush, `Freq` nur bei RingMod. Also über alle Werte des
  Typ-Parameters sweepen und verlangen, dass der Unterschied bei **mindestens einem** auftritt.
- **Toleranz gegen Null.** Manche Parameter wirken bei Amount 1 nur schwach; der Vergleich ist „irgendein
  Sample unterscheidet sich", nicht „der Pegel ändert sich um x dB".

Aufwand geschätzt: rund 70 Parameter mal bis zu fünf Typwerte mal zwei Renderings von einer Sekunde. Bei
der heutigen Rechenzeit sind das etwa 15 Sekunden — vertretbar als eigenes Tag, im Normaldurchlauf als
Stichprobe.

**Reverb Type gehört mit hinein, aber mit einem anderen Kriterium** (Festlegung des Nutzers,
2026-09-13). „Irgendein Unterschied" wäre dort wertlos, weil der Typ über `paramRange` die Bereiche von
Decay und Predelay verschiebt und deshalb immer *irgendetwas* ändert. Das Kriterium ist: **Room, Plate und
Hall müssen bei gleichem Decay und gleichem Predelay unterscheidbar sein.** Also drei Rezepte, die sich nur
im Typ-Index unterscheiden und deren Decay- und Predelay-**Werte** von Hand gleichgesetzt werden, statt aus
den typabhängigen Bereichen zu kommen.

Sind sie es nicht, ist der Typ faktisch nur ein Bereichsumschalter — und dann stimmt D-19 nicht mehr, das
„drei Parameterprofile" entschieden hat. Nach heutigem Stand des Moduls **wird dieser Test rot sein**, und
das ist beabsichtigt: er hält fest, was fehlt. Was fehlt, steht als eigener Punkt in D-99.

**Zum zweiten Muster — „Schnittstelle ohne Aufrufer" — bleibt es bei keiner Prüfung** (Entscheidung des
Nutzers): eine Prüfung, die selbst eine gepflegte Liste ist, verlagert das Problem nur. Stattdessen ist die
Beobachtung als Arbeitsregel in CLAUDE.md 1.3 eingetragen: bei jeder neuen Schnittstelle einmal fragen, wer
sie aufruft, und die Antwort in einen Test schreiben statt in einen Kommentar. Schwächer als eine
automatische Prüfung, ehrlicher als eine Liste, die niemand pflegt.

**Entscheidung (2026-09-13): Wirkungstest wird gebaut, nach Punkt 4.** Die drei toten Parameter kommen in
denselben Durchgang wie `toneDb` und die Neumessung, weil sie Pegel und Klangfarbe ändern; der Test läuft
danach, damit er auf einem Stand startet, auf dem er grün sein soll — mit Ausnahme des Reverb-Typs, der
rot bleibt, bis D-99 gebaut ist.

---

### D-99 · B · ERLEDIGT 2026-09-13 · Aus D-19 fehlten die Typprofile: Dichte bei Room, Helligkeit bei Plate
**Betrifft:** DESIGN 5.2 Reverb, D-19, D-94, D-98. Auf Wunsch des Nutzers als **eigener Punkt**, weil das
keine Reparatur eines toten Parameters ist, sondern ein nie gebautes Stück Spezifikation — dieselbe Klasse
wie der Laufzeit-Hash und wie `hasTail()`.

D-19 hat entschieden: „v1 = Dattorro-Plate für alle drei Typen mit **drei Parameterprofilen** (Room
kurz/**dicht**, Plate **hell**, Hall lang/Predelay)." DESIGN 5.2 übernimmt den Satz.

**Gebaut sind die Zeiten.** `paramRange` verschiebt aus dem Typ-Index die Bereiche von Decay (Room 0.6–1.8,
Plate 1.0–3.0, Hall 1.8–5.0) und Predelay (Hall bis 60 ms statt 40). Das ist das „kurz" und das „lang".

**Nicht gebaut sind die beiden anderen Eigenschaften.** `ReverbModule` bekommt den Typ nie zu sehen — es
gibt keinen Codepfad, der Room von Plate unterscheidet. Damit fehlen:

- **Dichte bei Room.** Ein kurzer Raum ist nicht nur ein kurzer Hall, sondern ein dichterer: mehr frühe
  Reflexionen pro Zeit. In einem Dattorro-Netz ist das die Sache der Allpass-Koeffizienten und der
  Verzögerungslängen, nicht der Decay-Zeit.
- **Helligkeit bei Plate.** Eine Platte ist heller als ein Raum, und zwar unabhängig davon, wie lange sie
  klingt. Das ist die Dämpfung im Rückkopplungspfad, und die hängt heute allein am Damping-Parameter, der
  für alle drei Typen aus demselben Bereich gewürfelt wird.

**Was daraus folgt, wenn es nicht gebaut wird:** der Typ ist ein Bereichsumschalter für zwei Zahlen. Room
mit Decay 1.8 und Plate mit Decay 1.8 wären dann derselbe Hall — und die Gewichtung 40/35/25 im Generator
würfelt eine Unterscheidung aus, die es nicht gibt. Der Wirkungstest aus D-98 hält genau das fest.

**Nicht umgesetzt.** Es ändert den Klang und gehört deshalb weder in den Umbau-Durchgang noch in die
Messung, sondern in eine eigene Runde mit vorher festgelegten Kriterien. Zwei Wege stünden offen — den Typ
in das Modul durchreichen und dort Koeffizienten umschalten, oder den Bereich von Damping typabhängig
machen wie den von Decay (billiger, deckt aber nur die Helligkeit, nicht die Dichte). **Entscheidung beim
Nutzer, nicht jetzt.**

---

### D-100 · A · ENTSCHIEDEN 2026-09-13 · Zweiter Shuffle während eines Crossfades
**Betrifft:** DESIGN 11.4, D-21, D-97, DSP_NOTES 12.4.

Es gibt zwei Ketteninstanzen. Läuft ein Crossfade und kommt ein zweiter Shuffle, ist keine dritte frei.

**Optionen:**

1. **Die auslaufende Kette fallen lassen** und sofort neu überblenden. Ihre Verstärkung springt von
   `cos(t·π/2)` auf null — bei halber Überblendung ein Sprung um 0.707, also **lauter als der Knacks**, den
   der ganze Aufbau vermeiden soll. Die aktive springt gleichzeitig von `sin(t·π/2)` auf eins.
2. **Dritte Instanz.** Löst es sauber und kostet eine weitere volle Kette an Speicher (2 MB) und im
   schlimmsten Fall an Rechenzeit. Verschiebt das Problem außerdem nur auf den dritten Shuffle.
3. **Das neue Rezept zurückhalten**, bis der laufende Crossfade fertig ist, dann sofort den nächsten
   starten. Kein Sprung, kein zusätzlicher Speicher. Preis: ein zweiter Shuffle innerhalb von 300 ms wird
   um bis zu 300 ms verzögert.

**Entscheidung: Option 3.** Begründung: der Preis ist eine Verzögerung, die nur auftritt, wenn jemand den
Shuffle-Knopf schneller als dreimal pro Sekunde drückt, und sie ist unhörbar — man hört sie als „das neue
Rezept kommt gleich", nicht als Fehler. Der Preis von Option 1 ist ein Knacks in genau der Situation, für
die der TailManager gebaut wird. Option 2 kauft einen Fall frei und lässt den nächsten offen.

**Festgehalten als Verhalten, nicht als Kommentar** (CLAUDE.md 1.3): ein Test drückt zweimal schnell
hintereinander und prüft, dass das zweite Rezept ankommt *und* dass der Ausgang dazwischen keinen Sprung
enthält.

**Nebenfestlegung, aus demselben Anlass:** das **erste** Rezept nach `prepare` wird ohne Crossfade
übernommen. Vorher existiert kein Klang, der geschützt werden müsste, und ein Crossfade beim Laden würde
jede Messung um eine Einblendung von 300 ms verfälschen.

---

### D-100, Ergebnis · Der TailManager steht, und eine der beiden Prüfungen trägt den Fall allein

Gebaut wie entschieden: zwei vollständige Ketten in `ShuffleEngine`, `TailManager` für die Überblendung,
Zeigertausch, 300 ms Equal Power, beide Ketten und der Überblendpuffer in `prepare` angelegt. Die
auslaufende Kette wird am **Ende** des Crossfades zurückgesetzt — dann ist sie ohnehin stumm, und die rund
2 MB Nullen fallen nicht in den Block, der einen neuen Klang beginnen muss.

**Sechs Tests, alle grün.** Drei Mutationsproben:

| Probe | Ergebnis |
|---|---|
| Lineare statt Equal-Power-Rampen | **rot** — die Summe zweier gleicher Eingänge bleibt bei 1.0 statt auf √2 zu wölben |
| Kein Crossfade, harter Umschalter | **rot** in vier von sechs Tests, darunter beide Fahnenfälle |
| Zweites Rezept sofort anwenden statt zurückhalten | **rot**, aber **nur in der Zeitprüfung** |

**Die dritte Probe ist der ehrliche Teil.** Sie sollte auch das Sprungmaß reißen — tut sie nicht:

| | größter Sprung zwischen zwei Samples |
|---|---|
| ohne Umschaltung (Referenz) | 0.0407 |
| korrekt, zwei Shuffles | 0.0514 |
| Probe, auslaufende Kette fallen gelassen | 0.0694 |

Die Grenze steht bei dem **Dreifachen** der Referenz, also 0.122, und war **vor** der Messung gesetzt. Sie
trennt die beiden Fälle nicht. Nachträglich auf das Anderthalbfache zu senken würde sie trennen — und wäre
genau das, was hier nicht gemacht wird (D-73, „Setz die Grenze, bevor du das Ergebnis siehst"). Sie bleibt
stehen, und festgehalten wird stattdessen, **welche** Prüfung diesen Test trägt: die Zeitprüfung, die
nachsieht, wann der zweite Crossfade beginnt. Das Sprungmaß trägt die beiden Fahnentests, nicht diesen.

**Warum die Grenze überhaupt so weit sitzt:** der größte Sprung der ungestörten Referenz (0.0407) entsteht
am Ende des Testbursts, wo das Signal auf null fällt — nicht an der Umschaltung. Ein Maß, dessen Referenz
von einer anderen Stelle des Signals bestimmt wird, ist stumpf. Das wäre der Ansatzpunkt, wenn dieser Test
je schärfer werden soll, und es ist eine Änderung am **Maß**, nicht an der Grenze.

**Was die Messung sonst noch sagt:**

- Eine Instanz, die **dauerhaft überblendet**, kostet **doppelt** so viel wie eine im Ruhezustand —
  Faktor 2.00, rücken an rücken gemessen. (Die absoluten Prozentzahlen, die hier zuerst standen, sind
  nach D-101 nicht vergleichbar und entfernt.) Das ist die Zusage aus D-97 als Messung:
  Spitzenlast doppelt, Dauerlast unverändert. Als Verhältnis in den Kostentest aufgenommen, nicht als
  Prozentzahl, damit die Prüfung in Debug dasselbe bedeutet wie in Release.

  **Die erste Fassung dieser Messung war falsch** und ergab Faktor 1.46: sie ließ die zweite Kette
  überblenden, ohne sie je konfiguriert zu haben — die Instanz war nie geshuffelt worden, also stand die
  auslaufende Kette noch auf dem leeren Default und rechnete fast nichts. Gemessen wurde damit eine volle
  gegen eine leere Kette. Korrigiert wurde das **Maß**, nicht die Grenze: die 1.5 standen vorher fest und
  stehen unverändert.
- Der Speicher pro Instanz verdoppelt sich auf **rund 4 MB**, wie in DESIGN 11.4 angekündigt.
- Die volle Pegelerhebung steigt von 47.9 s auf **51.8 s**. Das ist Aufbaukosten, keine Rechenzeit pro
  Block: der Test baut 200 Engines, und jede legt jetzt zwei Ketten an statt einer.
- Im Kostentest hieß „eine Kette", was jetzt „eine Instanz mit zwei Ketten" ist. Der Wortlaut ist
  korrigiert, weil D-97 seine Zahlen von dort liest.

---

### D-100, Nachtrag für Phase 4 · Die GUI muss die Sperre kennen, auch wenn sie sie nicht zeigt

Vom Nutzer für den GUI-Bau vorgemerkt, damit es nicht verlorengeht: der zurückgehaltene zweite Shuffle aus
D-100 dauert bis zu 300 ms. Kurz, aber beim schnellen Doppelklick spürbar — und ein Druck, der nichts tut
und nichts sagt, liest sich als hängender Knopf, nicht als „kommt gleich".

**Entschieden ist nur der Zustand, nicht die Anzeige.** Ob der Shuffle-Button während der Sperre eine
sichtbare Rückmeldung bekommt, entscheidet der Nutzer im Hörtest. Die GUI führt den Zustand ohnehin.

**Was dafür fehlt:** die Engine kennt „Crossfade läuft" (`TailManager::isFading`) und „ein Rezept wartet"
(`hasPending`) nur im Audio-Thread. `getTailManager()` ist Testzugriff und für die GUI ungeeignet — die
Übergabe geht ausschließlich über `std::atomic` oder `AbstractFifo` (CLAUDE.md, Audio-Thread). Gebraucht
wird also ein Statuswort, das der Audio-Thread pro Block schreibt und die GUI pollt. Eingetragen in
TASKS Phase 4.

---

### D-88, Auflösung · Option 4 ist gebaut — und sie ist eine Schleife, anders als die Begründung sagte

Gebaut wie festgelegt: `applyLimiter` führt einen laufenden Mittelwert seiner eigenen Verstärkung über
**dieselben 400 ms wie die Lautheitsmessung**, und `applyAutogain` teilt sein Ziel durch diesen Wert. Ein
Schalter (`setLimiterCompensationEnabled`) hält beide Seiten messbar; Vorgabe ist **an**.

**Die Messung über 200 Seeds, A/B auf demselben Codestand** — beide Seiten nach dem Umbau auf
Verschränkung pro Sample, der weiter unten steht. Die erste Fassung dieser Tabelle stammte von davor und
ist verworfen; sie unterschied sich nur in der Klemmzahl, aber eine A/B-Tabelle aus zwei Codeständen ist
keine:

| | ohne Kompensation | mit Kompensation |
|---|---|---|
| Ausgang gegen trocken, Median unbewertet | −0.79 dB | **−0.72 dB** |
| Ausgang gegen trocken, 5. Perzentil unbewertet | −4.37 dB | −4.31 dB |
| Ausgang gegen trocken, Median K-gewichtet | −0.97 dB | −0.96 dB |
| außerhalb 1.5 dB, unbewertet | 10 | **9** |
| außerhalb 1.5 dB, K-gewichtet | 8 | 8 |
| an der Grenze sitzend (>90 % des Laufs) | 35 von 200 | 35 von 200 |
| Sicherheitsklemmen | 150 | 162 |
| Autogain-Korrektur, Median | 2.55 dB | 2.59 dB |

**Behalten, und der Grund ist nicht „sie ist jetzt da"** (Frage des Nutzers, 2026-09-13). Die
Pegelerhebung trennt selbst nach dem Merkmal, auf das es ankommt:

| | an der Grenze | Anteil |
|---|---|---|
| Rezepte **mit** Gate | 28 von 68 | 41 % |
| Rezepte **ohne** Gate | 7 von 132 | 5 % |

Ein Modul, das Material herausschneidet, treibt den Limiter also achtmal so oft an die Grenze wie eines,
das es nicht tut — und das ist kein Modellgedanke, sondern die vorhandene Messung. **Time ist genau so ein
Modul**, und ein stärkeres: ein Stutter wiederholt Transienten, statt sie nur wegzuschneiden. Die Annahme
des Nutzers, dass die Kompensation mit Phase 6 mehr wirkt, steht damit auf Daten.

Der Preis ist gering: ein `double`, ein `bool`, eine Multiplikation-Addition und eine Division pro Sample.

**Aber dasselbe Argument hat eine Kehrseite, die mitgemessen gehört:** was die Kompensation nützlicher
macht, macht auch die Schleife stärker. Je härter der Limiter arbeitet, desto weiter wandert der Festpunkt
aus Anhebung und Reduktion. Der Maximierer-Test muss nach Phase 6 mit Time im Pfad erneut laufen, nicht nur
die Pegelzahlen.

**Festgelegt: Wirkung nach Phase 6 erneut messen** — beide Seiten des Schalters, gegen beide Testsignale,
und der Maximierer-Test mit Time. Dann ist die Frage beantwortet statt vermutet. Eingetragen in TASKS
Phase 6.

**Der Gewinn ist heute 0.07 dB im Median und ein Ausreißer weniger.** Das ist deutlich weniger, als die
Formulierung in D-88 nahelegte. Der Grund ist nachvollziehbar: der gemeldete Wert ist ein 400-ms-Mittel,
und ein Limiter, der nur Spitzen antippt, nimmt im Mittel fast nichts. Die 1.1 dB aus D-88 gehörten zu
Punkt 1 (asymmetrische Glättung), nicht zu Punkt 2 — sie sind hiervon unberührt und bleiben offen.

---

**Und jetzt die Korrektur, die wichtiger ist als die Zahl.** D-88 hat Option 4 gegen Option 3 gestellt mit
der Begründung: „eine Information mehr statt einer Schleife mit zwei Zeitkonstanten". **Der erste Teil
stimmt nicht.** Was gebaut ist, *ist* eine Schleife: der Autogain hebt an, weil der Limiter nimmt; weil er
anhebt, nimmt der Limiter mehr; weil der Limiter mehr nimmt, hebt er weiter an. Gemessen am Prüfsignal:

| | Limiter-Reduktion | Autogain |
|---|---|---|
| ohne Kompensation | 0.075 dB | 0.735 dB |
| mit Kompensation | **0.160 dB** | 0.899 dB |

Die Anhebung von 0.164 dB entspricht der Reduktion **mit** laufender Kompensation (0.160 dB) auf 0.004 dB
genau — und dem **Doppelten** der Reduktion ohne sie. Das ist der Festpunkt einer konvergierenden
Rückkopplung, nicht eine offene Korrektur.

**Warum sie konvergiert und nicht davonläuft:** die Reduktion des Limiters wächst unterlinear mit der
Anhebung — er klemmt Spitzen, und deren Energieanteil ist klein —, und der gemeldete Wert ist ein Mittel
über 400 ms statt ein Regelsignal pro Sample. Das ist der eigentliche Unterschied zu Option 3, und er ist
real. Aber er ist ein Unterschied in der **Geschwindigkeit** der Schleife, nicht ihre Abwesenheit.

Über 200 Seeds bleibt die Zahl der Rezepte an der Grenze bei 35, der Limiter arbeitet also nicht messbar
mehr. Der Preis sind zwölf zusätzliche Sicherheitsklemmen bei einem Überschuss von 2.2e-16 — Rundung.

**Was daraus folgt:** die Entscheidung für Option 4 bleibt richtig, aber die Begründung ist zu korrigieren.
Sie lautet ab jetzt: *eine langsame Schleife über einen gemittelten Wert statt einer schnellen über ein
Regelsignal.* Wer sie später wieder aufmacht, soll nicht glauben, hier sei etwas rückkopplungsfrei.

**Die Prüfungen** (`tests/GlueTransparencyTests.cpp`):

1. **Der Mechanismus.** Die Anhebung des Autogains entspricht der gemeldeten Reduktion — als Band von der
   Hälfte bis zum Doppelten, weil behauptet wird, dass es *dieselbe Größe* ist, nicht dass sie eine
   bestimmte Höhe hat. Wie tief der Limiter greift, hängt am Prüfsignal; dass der Autogain ihm folgt, nicht.
2. **Kein Maximierer.** Über drei Anhebungen unterhalb der +6-dB-Decke des Autogains: die Verstärkung sitzt
   nicht an der Decke, und der Limiter arbeitet nicht härter als ohne Kompensation.

**Mutationsproben, drei Stück:**

| Probe | Ergebnis |
|---|---|
| Die **momentane** statt der gemittelten Meldung — also genau Option 3 | **rot**: die gemeldete Größe fällt von 0.075 auf 0.042 dB (ein Momentanwert statt eines Mittels) und reißt die Vorbedingung; die Identitätsprüfung ebenfalls, 0.112 dB Anhebung gegen 0.042 dB Meldung ist Faktor 2.7 gegen ein Band bis 2.0 |
| Deque ohne Entfernen am Kopf — ein Minimum, das das Fenster längst verlassen hat | **rot** |
| Sliding-Minimum als Deque gegen linearen Scan, bitgenau | grün, und das ist die Zusicherung |

---

**Der Nebenbefund, der beinahe ein Fehler geworden wäre: die Stufenreihenfolge musste umgebaut werden.**

Die erste Fassung ließ Width, Autogain und Limiter weiterhin als **drei Durchläufe über den Block** laufen.
Damit las der Autogain bei Sample *i* die Meldung, die der Limiter am **Ende des vorigen Blocks**
hinterlassen hatte — und wo diese Grenze liegt, entscheidet der Host. Zwei
Blockgrößen-Determinismustests wurden rot, und zwar zu Recht: das ist dieselbe Klasse wie D-77.

Behoben durch **Verschränkung pro Sample**: eine Schleife, drei Stufenkörper. Damit ist die Kopplung ein
Sample, unabhängig davon, was der Host fragt. Die Stufen bekommen die Kanalzeiger statt des Puffers
übergeben, weil `getWritePointer` pro Sample messbar kostet.

**Und dabei fiel `minimumDeque` auf** — seit Phase 3 im Header deklariert und **nie gebaut**. Der Limiter
suchte sein Fenstermininum mit einem linearen Scan über alle 49 Einträge, bei jedem Sample. Das ist der
dritte Fall aus D-98 in neuer Kleidung: ein Feld, das niemand liest. Jetzt gebaut, mit dem Scan als
umschaltbarer Referenz und einem bitgenauen Gleichheitstest.

**Zwei Sackgassen im Prüfsignal, die dokumentiert gehören**, weil sie dieselbe Falle zweimal sind:

- **Den Eingang lauter machen treibt den Limiter nicht.** Der Autogain normalisiert vorher gegen das
  Trockensignal, und ein lauterer Eingang hebt beide. Was den Limiter erreicht, entscheidet der
  **Scheitelfaktor** des Nassignals, nicht sein Pegel.
- **Mehr Klicks machen es schlechter, nicht besser.** Bei doppelter Klickrate tragen sie genug Energie, um
  die Lautheit über die des Trockensignals zu heben; der Autogain senkt dann ab statt anzuheben, und die
  Klicks erreichen die Decke gar nicht mehr. Scheitelfaktor geht durch Energiezufuhr verloren.

---

### D-101 · A · ENTSCHIEDEN 2026-09-13 · Die absoluten CPU-Zahlen dieses Projekts waren nicht vergleichbar
**Betrifft:** D-93, D-97, D-100, DESIGN 11.4, CLAUDE.md 1.3.

Beim Umbau in D-88 maß ich eine volle Kette mit **3.75 %** eines Kerns und verglich das mit den **1.84 %**,
die wenige Stunden vorher im selben Sitzungsverlauf notiert worden waren. Daraus schloss ich auf eine
Verdopplung der Rechenzeit durch die Verschränkung der Glue-Stufen und begann, nach der Ursache zu suchen —
zuerst bei den Kanalzeigern, dann beim Fenstermininum des Limiters. Beide Vermutungen waren falsch.

**Dann habe ich den Ausgangspunkt gemessen statt nachgeschlagen:** `git stash`, HEAD gebaut, Kostentest
gefahren. HEAD selbst lieferte **3.54 %**. Der Code war nicht langsamer geworden, die Maschine war es.

**Damit ist das hier die Korrektur, und sie reicht weiter als D-88:**

- Der Interleave aus D-88 kostet **nichts Messbares**. Die 2× waren ein Artefakt des Vergleichs.
- **Alle absoluten Prozentzahlen in D-93, D-97 und DESIGN 11.4 sind sitzungsrelativ.** Die Verhältnisse aus
  denselben Läufen — Faktor 2.00 zwischen Ruhe und Crossfade, Faktor rund 2 zwischen einer und zwei
  Instanzen, 1.75× zwischen Rückschau pro Sample und Ereignisliste — stehen, weil sie rücken an rücken
  gemessen wurden. Die Prozentzahlen davor und danach sind es nicht.
- Die Aussage „eine Kette liegt unter dem Phase-7-Ziel von 3 %" aus D-93 ist damit **nicht belegt**. Sie
  war es auch nicht, als sie geschrieben wurde: sie stand auf einer einzelnen Messung ohne Wiederholung.
  Ob das Ziel gehalten wird, entscheidet eine Messung auf der Zielmaschine unter Hörbedingungen, nicht
  dieser Testlauf.

**Was am Maß geändert wurde, in zwei Schritten:**

1. Der Kostentest nimmt den **schnellsten von drei Durchläufen** je Zahl statt eines einzelnen. Vorher
   schwankte „zwei Instanzen" zwischen 6.9 und 11.1 %.
2. Die vier Messungen laufen **verschränkt** (eine Instanz, zwei Instanzen, Scan, Crossfade — dann von
   vorn), nicht blockweise nacheinander. Das war nötig, weil der Test danach **trotzdem einmal riss**,
   während im Hintergrund ein anderer Build lief: jede Zahl hier wird als Verhältnis gegen eine andere
   benutzt, und zwei Zahlen aus getrennten Zeitblöcken tragen mit, was die Maschine dazwischen getan hat.
   Rundlauf setzt alle vier derselben Last aus.

Nach Schritt 1 lagen drei aufeinanderfolgende Läufe so:

| | Lauf 1 | Lauf 2 | Lauf 3 |
|---|---|---|---|
| eine Instanz | 3.50 | 3.51 | 3.50 |
| zwei Instanzen | 6.90 | 6.93 | 6.93 |
| eine Instanz, dauerhaft überblendend | 6.99 | 6.99 | 6.97 |
| Limiterfenster als linearer Scan | 3.70 | 3.70 | 3.73 |

Der Deque spart gegenüber dem Scan **8 bis 19 %**, je nach Lauf — im selben Lauf gemessen. Einzelmessungen
hatten dafür vorher 20 bis 37 % behauptet, also auch das war Rauschen.

**Und die Absolutwerte schwanken weiter**, auch verschränkt und als Bestwert aus drei Runden: zwei Läufe
unmittelbar hintereinander gaben 2.87 % und 3.39 % für dieselbe Instanz. Die Verhältnisse daraus waren
2.15 und 2.07. Deutlicher lässt sich nicht zeigen, warum in diesem Projekt keine absolute Prozentzahl mehr
als Aussage geführt wird.

**Als Regel in CLAUDE.md 1.3 eingetragen**, weil es die zweite Wiederholung desselben Fehlers in einer
Sitzung war: Rechenzeit wird nur gegen eine Messung im selben Lauf verglichen, nie gegen eine notierte
Zahl, und jede Zahl ist der schnellste von mehreren Durchläufen.

---

**Ein zweiter Grund, warum die alten Zahlen nicht mit den neuen vergleichbar sind — und dieser liegt im
Code, nicht in der Maschine** (Hinweis des Nutzers): der Limiter hat **seit Phase 3** sein Fenstermininum
mit einem linearen Scan über 49 Einträge **pro Sample** gesucht, weil `minimumDeque` deklariert und nie
gebaut war. Dieser Aufwand steckt in **jeder** CPU-Zahl, die vor D-88 erhoben wurde — in der Phase-3-Zahl
von 0.78 %, in den 3.43 % aus D-97, in den 1.98 % aus D-93. Seit D-88 steckt er nicht mehr drin.

**Die nächste Messung wird also besser aussehen, als der Fortschritt ist**, und zwar um den Anteil, den der
Scan ausmachte: im selben Lauf gemessen 8 bis 19 %. Wer eine neue Zahl gegen eine alte hält, muss das
abziehen — oder, besser, beide neu erheben.

Das ist zugleich der **fünfte** Fall des Musters aus D-98: deklariert, nie gebaut, niemandem aufgefallen.
Die vier davor waren `hasTail()`, der Laufzeit-Hash, `NoiseModule::toneDb` und die drei toten
Distortion-/Reverb-Parameter. Dieser hier ist der einzige, der nicht den Klang, sondern die Rechenzeit
betraf — und deshalb der einzige, den kein Wirkungstest gefunden hätte.

---

### D-98, Auflösung · Die drei toten Parameter sind repariert, und der Wirkungstest hat vier Testlügen gefunden
**Betrifft:** DESIGN 5.2, D-19, D-99, D-101.

**Repariert**, jeweils mit einem Abschnitt in DSP_NOTES davor (CLAUDE.md 1.1):

| Parameter | Umsetzung | Notizen |
|---|---|---|
| Noise Tone | Nullstellenfilter `y = (s[n] + a·s[n−1])/(1+|a|)` | DSP_NOTES 11.7 |
| Distortion Tone | Einpol-Kippe bei 800 Hz, im Oversampler | DSP_NOTES 10.6 |
| Distortion Pre/Post | Kippe vor oder nach der Kennlinie | DSP_NOTES 10.6 |

Beim Noise war die Schwierigkeit nicht der Klang, sondern der Determinismus: ein Pol hält Zustand, und für
Vinyl, StaticBurst und TapeHiss ist bitgenaue Wiederholung nach einem Loop-Sprung zugesichert. Eine
**Nullstelle** braucht nur `s[n−1]`, und das wird an denselben drei Anlässen neu hergeleitet wie die
Ereignisliste aus D-93 — die Liste wird bei `index − 1` aufgebaut und ein Sample vorgerechnet. Beide
Parameter sind bei Wert null bitgenau die Identität; die Mitte des Bereichs ist der häufigste Wert, und ein
Modul ohne Neutralstellung gibt es nicht.

---

**Der Wirkungstest** (`tests/ParameterEffectTests.cpp`) läuft über `paramTable`: Rezept mit nur diesem
Modul, Parameter auf klein und auf groß, beide durch `ShuffleEngine`, Ausgänge vergleichen. 4.8 Sekunden
für alle neun Module.

**Er meldete beim ersten Lauf zwölf tote Parameter. Elf davon waren Lügen des Tests.** Das gehört
aufgeschrieben, weil es die eigentliche Arbeit war:

| Was er meldete | Warum es falsch war |
|---|---|
| Filter Shape, Rate, Curve, Duty, Steps | Das Grundrezept hatte **Sweep** am unteren Anschlag. Ohne Sweep tut die Kurvenform nichts. → alle Bereichsparameter im Grundrezept weit aufmachen |
| Modulation Rate free | Wirkt nur bei **Sync = frei**. Der Test variierte nur den Typ. → über **jeden** Auswahlparameter variieren, einen nach dem anderen |
| Delay Feedback, Lo cut, Hi cut | Zu kurz gerendert und Mix zu niedrig → eine Sekunde statt einer halben, Bereiche offen |
| Space Width, Space Phase, Delay Ping pong | Das Testsignal hatte **identische Kanäle**. Ohne Seitensignal kann kein Stereoparameter etwas ändern. → Kanäle um eine Primzahl versetzt |
| Space Phase (zum zweiten Mal) | Phase ist **zyklisch**: 0 % und 100 % sind derselbe Versatz. → auch gegen die Mitte des Bereichs prüfen |

Nach diesen fünf Korrekturen: **kein toter Parameter mehr.**

**Mutationsprobe:** die drei Reparaturen testweise zurückgenommen. Der Test meldet genau
`distortion 5 (Tone)`, `distortion 6 (Filter)` und `noise 3 (Tone)` — die drei, um die es ging, und keinen
anderen.

---

**Der Reverb-Typ, mit dem Kriterium des Nutzers — und das Ergebnis ist ein Befund.**

Drei Anläufe, weil die ersten beiden dasselbe taten wie die elf Lügen oben:

1. **Gleicher Index**: besteht. Falsch — Index 512 heißt in Rooms Bereich 1.2 s und in Halls 3.4 s.
2. **Gleicher Wert, Bitvergleich**: besteht. Falsch — bei gleichem Decay bleiben 1.79961 gegen 1.8 s, eine
   Quantisierungsstufe, und die reicht für einen anderen Hash.
3. **Gleicher Wert, Energiemaß**: Room gegen Plate **2.3e-05**. Plate gegen Hall bestand noch — weil das
   Predelay ein **Sample** auseinanderlag und eine um ein Sample verschobene Fahne sich um acht Prozent von
   sich selbst unterscheidet. Predelay auf null gesetzt, das ist der einzige Wert, den alle drei Bereiche
   exakt treffen.

**Das Ergebnis bei gleichem Decay und gleichem Predelay:**

| | relativer Unterschied |
|---|---|
| Room gegen Plate | 2.42e-05 |
| Plate gegen Hall | 2.42e-05 |
| Room gegen Hall | 2.42e-05 |

Alle drei identisch bis auf die Quantisierung des Decay-Werts. **Room, Plate und Hall sind derselbe Hall.**
Der Typ ist ein Bereichsumschalter für zwei Zahlen, nichts weiter — die Gewichtung 40/35/25 im Generator
würfelt eine Unterscheidung aus, die es nicht gibt.

**Damit ist D-99 nicht mehr eine Vermutung, sondern gemessen**, und D-19 stimmt in seiner jetzigen Form
nicht. Der Test steht als `[!mayfail]` und wird grün, wenn D-99 gebaut ist. Die Schwelle — fünf Prozent
der Eigenenergie, rund −26 dB — stand vor der Messung fest.

---

### D-99, Auflösung · Der Typ geht ins Modul, und die Dichte war das Schwierige

Auf Anweisung des Nutzers die **richtige** Variante: der Typ erreicht `ReverbModule` und bewegt drei
Dinge. Die billige Variante — nur den Damping-Bereich typabhängig machen — hätte die Helligkeit gelöst und
die Dichte liegen lassen, und Dichte ist der hörbarere Unterschied zwischen Room und Hall.

| | Kammlängen | Allpass-Diffusion | Damping |
|---|---|---|---|
| Room | × 0.70 | 0.64 | × 0.85 |
| Plate | × 0.90 | 0.66 | × 0.30 |
| Hall | × 1.35 | 0.42 | × 1.20 |

**Warum diese drei Stellschrauben.** Die Kammlänge entscheidet, wie dicht die Reflexionen in der **Zeit**
liegen: kurz heißt dicht und früh. Die Allpass-Verstärkung entscheidet, wie stark der Eingang **vor** den
Kämmen verschmiert wird, also wie viel Dichte schon am Anfang da ist statt sich aufzubauen. Das Damping
entscheidet die Helligkeit. Room bekommt kurze Linien und mittlere Diffusion — ein Raum hat hörbare frühe
Reflexionen. Plate bekommt die härteste Diffusion, weil eine Platte gar keine diskreten Reflexionen hat,
und das geringste Damping. Hall bekommt lange Linien und die sanfteste Diffusion, damit die Dichte sich
**aufbaut** statt anzukommen.

**Zwei Dinge, die dabei stimmen mussten:**

1. **Der Typfaktor gehört in die RT60-Rechnung.** Die Kammrückkopplung wird aus der mittleren Kammlänge und
   der Zielzeit berechnet; skaliert man die Längen, ohne die Rechnung mitzuskalieren, klingt ein Hall bei
   derselben Decay-Einstellung länger aus als ein Room — und dann bedeutet „gleicher Decay" für die drei
   Typen nicht dasselbe, womit der Test seinen eigenen Boden verlöre.
2. **Ein Typwechsel darf nicht allozieren.** Er passiert beim Shuffle, auf dem Audio-Thread. Die Puffer
   werden deshalb in `prepare` für den **längsten** Typ angelegt, und der aktive Teil wird über eine
   Längenangabe eingestellt. `Comb` läuft jetzt auf `length` um, nicht auf `buffer.size()`.

**Das Ergebnis bei gleichem Decay und gleichem Predelay:**

| | vorher | nachher |
|---|---|---|
| Room gegen Plate | 2.42e-05 | **0.56** |
| Plate gegen Hall | 2.42e-05 | **0.84** |
| Room gegen Hall | 2.42e-05 | über der Schwelle |

Die Schwelle von 0.05 stand seit D-98 fest. Der Test hat sein `[!mayfail]` verloren.

---

**Ein Kriterium ist dabei gerissen, und das war der eigentliche Befund.** Die spektrale Flachheit aus D-71
fiel für Room auf **0.117** gegen eine Untergrenze von 0.15. Physikalisch richtig: kurze Kämme spreizen die
Moden, ein kleiner Raum ist spektral dünner als eine Platte.

**Die Grenze wurde nicht angefasst.** Sie ist eine Qualitätsuntergrenze gegen metallisches Klingeln, und
die muss für **jeden** Typ gelten, nicht für den, der sie am leichtesten schafft. Room bekam stattdessen
längere Linien (0.60 → 0.70) und mehr Diffusion (0.55 → 0.64); damit liegt es über der Grenze und bleibt
der kürzeste und dichteste der drei.

**Und der Test dazu lief nur für einen Typ.** Er prüfte, was `makeReverbParams` zufällig einstellte —
solange die drei Typen dieselbe Maschine waren, hieß das nichts. Er läuft jetzt über alle drei, an beiden
Sampleraten. Dass er den Bruch überhaupt gemeldet hat, lag daran, dass der voreingestellte Typ Room war;
eine Zeile anders und der Befund wäre durchgerutscht.

---

### D-99, Nachtrag · Drei Kalibrierungen sind beim Einbau gerissen, und eine davon war ein echter Fehler

Die Typprofile ließen drei bestehende Reverb-Tests rot werden. Alle drei liefen vorher gegen **ein**
Hallgerät; seit D-99 gibt es drei, und die Tests trafen Plate.

**1. Die Ausklingzeit lag um den Faktor 1.6 daneben — seit Phase 3.** Die Kammrückkopplung wird aus der
mittleren Kammlänge und der Zielzeit berechnet. Die Formel nahm `1378 · sizeScale` an; die Linien, die
tatsächlich laufen, sind `combLengths[i] · 1.6`. Die **1.6 fehlte in der Formel**, also war die
angenommene Linie kürzer als die echte, die Rückkopplung kam zu hoch heraus, und jeder Hall klang rund
1.6-mal länger aus als eingestellt. Die Toleranz des Tests — plus sechzig Prozent — hat das genau
verdeckt, bis die Typfaktoren es über die Kante schoben. **Behoben**, damit ist die Ausklingzeit erstmals
die eingestellte.

**Nebenbefund, nicht behoben:** `sizeScale` steht in der Formel, aber die Kammlängen hängen nicht davon ab.
**Size ändert heute keine Geometrie, sondern nur die Ausklingzeit.** Physikalisch wäre Size eine
Längenänderung — die ginge mit demselben Mechanismus wie die Typprofile, nur ist Size geglättet und würde
die Längen laufend verstellen. Eigener Punkt, nicht in diesem Durchgang.

**2. Der Spitzenwert ging über die Schranke** (12.27 gegen 12.0, die das Modul zusichert). Ursache war
Plates hohe Allpass-Verstärkung: sechs Allpässe in Reihe haben zwar Betrag eins, aber ihr Zeitverhalten
überschwingt, und das wächst mit der Verstärkung. Plate: 0.72 → **0.66**.

**3. Die Mutationsprobe zur Teilerfremdheit verlor ihren Kontrast** (Faktor 1.36 statt 1.5). Plates kurze
Linien lassen die Fahne früher wiederkehren, und damit rückt der teilerfremde Fall an den entarteten heran.
Plates Kammfaktor: 0.80 → **0.90**. Er bleibt damit zwischen Room (0.70) und Hall (1.35), also weiter die
„mittleren Zeiten" aus der Vorgabe.

**Keine Grenze wurde angefasst.** Bei allen drei war die Frage „was am Gebauten ist falsch", nicht „wie
kommt der Test durch". Und bei der ersten war die Antwort ein Fehler, der fünf Phasen lang unbemerkt
mitlief.

**Eine Zwischenstufe, die verworfen wurde, gehört auch dazu:** ich hatte zuerst vermutet, das Runden
skalierter Längen zerstöre ihre Teilerfremdheit, und eine Nachbesserung eingebaut, die jede Länge
hochzählt, bis sie zu allen vorher gewählten teilerfremd ist. Die Vermutung war falsch — die drei Tests
blieben rot —, aber die Nachbesserung ist geblieben, weil sie eine Zusage sichert, die vorher vom Zufall
des Rundens abhing.

---

### D-102 · A · ERGEBNIS · Die Pegelzahlen nach Phase 5, gegen beide Testsignale
**Betrifft:** D-70, D-73, D-88, D-95, D-98, D-99. Punkt 4 des Durchgangs, gemessen nach allen Reparaturen.

Beide eingefrorenen Signale, 200 Seeds, je 10 Sekunden, gemessen über die letzten Sekunden:

| | **Vollaussteuerung** | **3 dB Kopfraum** |
|---|---|---|
| Autogain-Korrektur, Median | 2.40 dB | 2.11 dB |
| Ausgang gegen trocken, **unbewertet**: 5. / Median / 95. | −4.31 / **−0.60** / +1.37 | −3.98 / **−0.22** / +1.59 |
| Ausgang gegen trocken, **K-gewichtet**: 5. / Median / 95. | −4.47 / **−0.95** / −0.30 | −4.51 / **−0.71** / −0.05 |
| außerhalb 1.5 dB, K-gewichtet | **8** von 164 | **2** von 163 |
| außerhalb 1.5 dB, unbewertet | 16 | 16 |
| an der Grenze (>90 % des Laufs) | 36 von 200 | 37 von 200 |
| ohne Gate an der Grenze | 7 von 132 (**5.3 %**) | 8 von 132 |
| Sicherheitsklemmen des Limiters | 161 | **0** |

**Der wichtigste Befund steht in der letzten Zeile und in der viertletzten.** Mit 3 dB Kopfraum greift der
Limiter **kein einziges Mal** — und die K-gewichteten Ausreißer fallen von acht auf **zwei**. Drei Viertel
der K-gewichteten Streuung auf dem vollausgesteuerten Signal kommen also nicht aus der Kette, sondern aus
dem Zusammentreffen von Vollaussteuerung und Decke. Das bestätigt D-95 und sagt zugleich, welche der beiden
Zahlen man für eine Aussage über die **Kette** nimmt: die mit Kopfraum.

**Die unbewerteten Ausreißer haben sich verdoppelt, von 9 auf 16, und das ist meine Änderung.** Vor den
Reparaturen aus D-98 und D-99 waren es neun. Die neuen Ausreißer sind fast alle **positiv** — der Ausgang
ist lauter als das Trockensignal — und sie haben ein Muster:

| Seed | unbewertet | K-gewichtet | Filter |
|---|---|---|---|
| V3-BYY2-819 | **+2.13** | −0.93 | Typ 0 (Tiefpass) |
| V3-R69W-B4Z | **+1.91** | −2.31 | Typ 0 |
| V3-1QPC-SAH | **+2.15** | −0.30 | keiner |
| V3-JE1E-4DA | **+1.77** | −1.05 | Typ 0 |

**Unbewertet laut, K-gewichtet leise** heißt: die Energie sitzt dort, wo die K-Bewertung sie abwertet, also
im Bass. Tiefpassrezepte schieben Bassenergie hoch; das unbewertete Maß sieht sie voll, das gehörrichtige
nicht. Genau dafür wurde die K-Bewertung in D-70 eingeführt. **Das K-gewichtete Maß ist unverändert bei
acht** (mit Kopfraum bei zwei), und das ist das Kriterium.

Trotzdem gehört es festgehalten, statt weggewogen zu werden: eine Verdopplung in der unbewerteten Zahl ist
eine Verdopplung, auch wenn das maßgebliche Maß sie nicht sieht.

**Die Ursache ist isoliert, nicht vermutet** (auf Anweisung des Nutzers, zwei Läufe, jeweils ein Kandidat
allein zurückgenommen):

| Stand | unbewertet außerhalb 1.5 dB | K-gewichtet |
|---|---|---|
| vor allen Reparaturen | 9 | 8 |
| **nur die 1.6-Korrektur zurückgenommen** | **11** | 7 |
| **nur die Tone-Parameter abgeschaltet** | **15** | 8 |
| heutiger Stand | 16 | 8 |

**Fünf der sieben zusätzlichen Ausreißer gehen auf die 1.6-Korrektur**, einer auf die beiden
Tone-Parameter, einer auf den Rest (Typprofile und Zusammenspiel). Damit ist der Hauptverdacht bestätigt
und der zweite praktisch ausgeschlossen.

**Und damit ist die Zahl richtig und die alte war falsch** — die Begründung ist die des Nutzers und sie
trägt: die Kette klang vorher rund 1.6-mal länger aus als eingestellt, und eine zu lange Reverbfahne legt
Energie genau dort ab, wo der Hall am meisten trägt, nämlich unten. Das unbewertete Maß sah diese Energie
und zählte sie als „nah am Trockensignal". Sie war ein Fehler, kein Gleichstand. Die 16 sind der ehrliche
Wert einer Kette, die ihre Ausklingzeit einhält.

**Was offen bleibt:** ob 16 von 164 unbewerteten Ausreißern akzeptabel sind, ist eine Hörfrage, keine
Rechenfrage. Das K-gewichtete Maß — das Kriterium aus D-70 — steht bei acht und mit Kopfraum bei zwei.

**Die 5.3 % aus D-73 stehen unverändert**: 7 von 132 Rezepten ohne Gate sitzen an der Grenze, die Regel
verlangt höchstens 5 %. Der Test bleibt `[!mayfail]`. Das ist dieselbe offene Zahl wie seit D-73 und von
diesem Durchgang unberührt.

---

### D-103 · B · ERLEDIGT · Analyzer: sechs atomare Werte statt eines FIFO
**Betrifft:** DESIGN 16, D-28, D-94. Spezifikation in DSP_NOTES 14, **kein Code** — der entsteht in Phase 6.

D-28 hat entschieden, **was** gemessen wird (drei Bandpässe statt FFT). Offen blieb, **wie** die Werte zur
GUI kommen. DESIGN 16 sagt „Lock-free-FIFO", und davon weicht die Spezifikation ab.

**Begründung:** die GUI zeichnet 30 bis 60 Bilder pro Sekunde, der Audio-Thread erzeugt bei 512 Samples und
48 kHz rund 94 Werte pro Sekunde. Ein FIFO zwänge die GUI, zwischen zwei Bildern ein bis drei Einträge zu
lesen und wegzuwerfen. **Es soll hier nichts nachgeholt werden** — eine Wand zeigt den Jetzt-Zustand, und
ein Eintrag, der zwei Bilder alt ist, ist wertlos. Ein FIFO ist das Werkzeug für Ströme, die vollständig
ankommen müssen; dieser ist keiner.

Sechs `std::atomic<float>`, einmal pro Block geschrieben, `memory_order_relaxed`. Es gibt **keine Zusage**,
dass die sechs Werte aus demselben Block stammen; sie stünden sonst je rund 10 ms auseinander, und das
sieht niemand.

**Wo die Grenze läge:** sobald eine Anzeige die Bänder ins **Verhältnis** setzt, gehören sie zusammen, und
dann ist der Dreifachpuffer aus `ShuffleEngine` das richtige Mittel — nicht ein FIFO. Das ist als Bedingung
festgehalten, damit es beim Bauen auffällt statt hinterher.

**Zur Entscheidung vorgelegt:** DESIGN 16 sagt etwas anderes, und nach der Regel „bei Widerspruch gilt
DESIGN" wird das entweder dort geändert oder die Spezifikation angepasst. Ich empfehle die Änderung in
DESIGN, halte sie aber nicht selbst fest, solange der Nutzer nicht zugestimmt hat.

---

### D-104 · A · ERLEDIGT 2026-09-13 · Die Tests rechneten mit Denormalen, das Plugin nicht
**Betrifft:** CLAUDE.md 1.3 und 2 (Audio-Thread), D-77, D-78, D-103.

Aufgefallen beim Analyzer, und zwar an einer Stelle, die nicht sein kann: der Test „der Analyzer fasst das
Audio nicht an" wurde **rot**, und der Unterschied lag im **ersten Block** — dort, wo der Analyzer
nachweislich erst nach der Kette läuft und ohnehin nur einen `const`-Puffer liest.

**Die Einkreisung, sieben Messungen:**

| Aufbau | Ergebnis |
|---|---|
| zweimal mit Analyzer | bitgleich |
| zweimal ohne Analyzer | bitgleich |
| mit gegen ohne | **Unterschied bei Sample 111**, im letzten Bit |
| Analyzer rechnet gar nicht (`return` ganz oben) | bitgleich |
| Analyzer rechnet, liest den Puffer aber nicht | bitgleich |
| Analyzer liest den Puffer, füttert das Filter aber mit einer Konstanten | bitgleich |
| Analyzer normal, aber `ScopedNoDenormals` um den Lauf | **bitgleich** |

Die letzte Zeile ist die Antwort. **Ohne Flush-to-Zero rechnet die Maschine Denormale aus**, und in diesem
Zustand hängt das letzte Bit der Filterzustände davon ab, was sonst noch gerechnet wurde. Mit
Flush-to-Zero — dem Zustand, in dem das Plugin **immer** läuft, weil `PluginProcessor::processBlock` ein
`ScopedNoDenormals` setzt — verschwindet der Unterschied vollständig.

**Der Fehler lag also nicht im Analyzer, sondern im Testaufbau.** Sämtliche Audio-Tests dieses Projekts
haben bisher in einer Fließkomma-Umgebung gerendert, in der das Plugin nie läuft. Das ist dieselbe Klasse
wie D-77 (ein Test, der etwas anderes prüft als das, was läuft) und D-78 (eine Kette von Hand nachgebaut).

**Behoben an der Wurzel:** `ScopedNoDenormals` steht jetzt in `ShuffleEngine::process` selbst, nicht nur im
Prozessor. Der Prozessor behält seins — JUCE-Konvention, und es kostet nichts —, aber die **Engine ist das,
was die Tests fahren**, und sie stellt ihre Bedingungen jetzt selbst her. Jeder Aufrufer bekommt damit die
Auslieferungsbedingung, ohne daran denken zu müssen.

**Alle 208 Tests bleiben grün**, Golden eingeschlossen: die Rezepte sind davon unberührt, und die
Determinismus-Tests waren schon vorher in sich stimmig — sie verglichen Läufe, die beide ohne
Flush-to-Zero liefen.

**Was das für ältere Messungen heißt:** die Pegelzahlen aus D-102 und die Kostenzahlen sind ohne
Flush-to-Zero erhoben. Denormale kosten Rechenzeit, also waren die **CPU-Zahlen eher zu hoch**; an den
Pegeln ändert sich nichts Messbares, weil Denormale rund 300 dB unter dem Signal liegen. Neu erhoben wird
nach Phase 6 ohnehin.

---

### D-105 · A · ANGENOMMEN 2026-09-13 · Time: vierzehn Lücken in DESIGN 5.2, elf davon mit Vorschlag
**Betrifft:** DESIGN 5.2 Time, 11.3, D-15, D-27, D-39, D-40, D-47. **Kein Code**, Liste und Vorschläge vor
der ersten Zeile — auf Anweisung des Nutzers, weil die Spezifikation hier dünner ist als bei jedem anderen
Modul.

Die vollständige Liste steht in DSP_NOTES 15.1. Hier die **Vorschläge zu den elf entscheidbaren Punkten**;
drei weitere (Tempowechsel, Loop-Sprung, die ersten zwei Takte) sind in DSP_NOTES 15.3 und 15.6 behandelt.

| # | Lücke | Vorschlag |
|---|---|---|
| 1 | Was die fünf Modi mit dem Lesezeiger tun | **Repeat:** ein Korn der Länge `Length` unmittelbar **vor** der Slot-Position, endlos wiederholt bis Slot-Ende. **Reverse:** dasselbe Korn rückwärts, ebenfalls wiederholt. **HalfSpeed:** ab der Slot-Position mit 0.5× lesen, der Zeiger fällt also stetig zurück. **Stutter:** wie Repeat, aber die Kornlänge schrumpft je Wiederholung um den Speed-Faktor. **TapeStop:** ab der Slot-Position vorwärts mit fallender Geschwindigkeit |
| 2 | Wo der Lesezeiger ansetzt | **Vor** der Slot-Position, um `Length` zurück. Material ab der Position gibt es nicht — es liegt in der Zukunft |
| 3 | Stutter beschleunigt was | Die **Kornverkürzung**, nicht die Tonhöhe. So macht es auch der Slot-Effekt, und eine steigende Tonhöhe wäre ein zweites TapeStop rückwärts |
| 4 | Bremskurve | `(1 − t/T)²` — erreicht exakt null **und** mit Steigung null. Begründung in DSP_NOTES 15.4 |
| 5 | Nach dem Bremsende | **Stille bis Slot-Ende.** Nicht das letzte Sample halten (Gleichanteil, knackt, verschiebt den Autogain), nicht dry einblenden (widerspricht „die Stille gehört zum Effekt", und bei Bremsdauer 0.25 wären drei Viertel des Slots kein Effekt) |
| 6 | Interpolation | **Catmull-Rom**, vier Stützstellen. Hermite bräuchte Ableitungen, die hier niemand hat |
| 10 | Wogegen Smooth überblendet | Alle **vier** Stellen mit derselben Zeit: Slot-Eintritt, Slot-Austritt, Kornübergang, Scratch-Umkehrpunkt. DESIGN nennt nur „Slot-Grenzen", aber zwei der vier liegen mitten im Slot |
| 11 | `every` gezählt ab wo | **Taktindex seit Songanfang modulo `every`.** Damit sind zwei Instanzen im selben Projekt synchron, und ein Loop über zwei Takte trifft immer dieselbe Entscheidung |
| 12 | Was Amount mit Time macht | **Die Überblendung** — Amount skaliert, wie weit das Modul im Slot auf den Effekt geht. Ein Repeat „zu 40 Prozent" gibt es nicht, aber ein Repeat, das zu 40 Prozent eingeblendet ist, schon. Das ist die einzige Auslegung, die mit Mix = 100 % (D-27) verträglich ist |
| 13 | Latenz | **Null.** Es liest ausschließlich Vergangenheit |
| 14 | Außerhalb der Slots | **Bitgenau der Eingang**, und als Test festgehalten |

**Zwei Punkte, die der Nutzer ausdrücklich gestellt hat, und ihre Antwort:**

**Loop-Sprünge.** Der Ring wird nach der **absoluten Position** indiziert, nie über einen Zähler. An Stelle
*p* liegt deshalb immer das Material des letzten Durchlaufs an *p* — für einen Loop musikalisch genau
richtig. Was fehlt, ist nicht das Material, sondern die Auskunft, **ob** es dort steht: dafür ein
Zeitstempel je 64-Sample-Granulat (48 kB für zwei Takte). Stimmt der Stempel nicht, greift der Slot nicht
und der Eingang läuft durch, mit derselben Überblendung wie an jeder Slot-Grenze. Eine Regel, drei Fälle:
Loop-Sprung, Sprung ins Unbekannte, Songanfang. Ausführlich in DSP_NOTES 15.3.

**TapeStop.** Kurve und Stille wie in Zeile 4 und 5 oben.

**Nicht umgesetzt.** Ich baue nichts davon, bevor der Nutzer die Vorschläge gesehen hat — bei vierzehn
Lücken ist das kein Punkt, den man nebenbei entscheidet.

---

### D-105, Umsetzung · Time ist gebaut, und drei Dinge liefen anders als geplant

Die elf Vorschläge sind angenommen und umgesetzt. Was beim Bauen dazukam:

**1. Eine harte Slot-Grenze auf einer Fließkomma-Phase ist blockgrößenabhängig.** Die erste Fassung
verglich `clock.ppqAt(i)` gegen die Slot-Position in Vierteln. Das ist für eine *glatte* Funktion
unproblematisch — ein letztes Bit bleibt ein letztes Bit —, aber eine Slot-Grenze ist ein **Vergleich**,
und ein Bit verschiebt sie um ein Sample, also um einen ganzen Kornsprung. Der
Render-Determinismus-Test hat es sofort gerissen.

Behoben, indem alles aus der **ganzzahligen Sampleposition** kommt: `barIndex = floor(position /
barSamples)`, Slot-Anfang und -Ende als gerundete Sample-Positionen. `barSamples` ist in beiden Läufen
dieselbe Zahl, `position` ist ganzzahlig, also ist jede Entscheidung eine reine Funktion der Position.
**Das gehört in die Regeln für jedes weitere Modul mit Schaltpunkten**, nicht nur hierher.

**2. Die Blends wurden gegen Amount 1 eingerastet, nicht gegen den echten Wert.** Aufgefallen an der
D-61-Prüfung des Nutzers: bei Amount 0 war Time **nicht** bitgenau der Eingang. Grund war nicht das Modul,
sondern die Engine — `prepare` rastet die Mischungen ein, bevor der Host je einen Amount geschickt hat,
also gegen 1.0. Kam dann 0 an, rampte die Kette über 20 ms herunter und man hörte eine Fünftelsekunde
vollen Effekt bei einer Einstellung, die keinen verspricht. Jetzt wird im **ersten Block** noch einmal
eingerastet, mit dem Amount, der tatsächlich angekommen ist. Betrifft alle Module, nicht nur Time.

**3. Die erste Mutationsprobe ergibt nicht, was erwartet wurde — und das ist der Befund.** Der Nutzer
hatte vorhergesagt: Lesezeiger auf die Slot-Position statt ein Korn davor müsse **Stille oder fremdes
Material** ergeben. Tut es nicht. Bis die erste Wiederholung umbricht, ist der **Slot-Anfang selbst**
gespielt worden und steht im Ring; das Modul wiederholt dann fröhlich den. Es klingt anders, es ist falsch,
und es ist nicht still.

Die Probe ist deshalb gegen die Prüfung gehalten, die Lücke 2 wirklich festnagelt — den sampleweisen
Vergleich mit dem Korn **vor** dem Slot. Mit Probe weicht der Ausgang dort um **0.80** ab, ohne bleibt er
unter 0.02. Die zweite Probe dagegen tut genau, was vorhergesagt war: mit immer gültigen Stempeln liefert
ein kalter Sprung in den Slot Material, das nie gespielt wurde — Abweichung **1.00** gegen **0.00** mit
ehrlichen Stempeln.

**Der Ringpuffer** hält acht Sekunden, also zwei Takte bei 60 bpm, mit einem Zeitstempel je 64 Samples
(48 kB). Langsamer als 60 bpm hält er weniger als zwei Takte, und das ist unschädlich: am weitesten
zurück greift ein TapeStop, und der liegt höchstens zwei Drittel seiner Bremszeit hinter dem Schreibzeiger,
also unter einem Takt.

---

### D-106 · A · ERGEBNIS · Die Messrunde am Ende von Phase 6, mit allen elf Modulen
**Betrifft:** D-73, D-87, D-88, D-95, D-101, D-102, D-105.

Die Kette ist vollständig. Alle Zahlen hier sind mit Time im Pfad und dem Analyzer erhoben.

**Pegel über 200 Seeds, beide Testsignale:**

| | **Vollaussteuerung** | **3 dB Kopfraum** |
|---|---|---|
| Autogain-Korrektur, Median | 2.34 dB | 2.13 dB |
| unbewertet: 5. / Median / 95. | −4.55 / **−0.58** / +1.40 | −4.16 / **−0.23** / +1.90 |
| K-gewichtet: 5. / Median / 95. | −5.02 / **−0.99** / −0.27 | −5.06 / **−0.76** / −0.09 |
| außerhalb 1.5 dB, K-gewichtet | **10** von 164 | **2** von 163 |
| außerhalb 1.5 dB, unbewertet | 18 | 18 |
| ohne Gate an der Grenze | 7 von 132 (**5.3 %**) | 8 von 132 |
| Sicherheitsklemmen | 149 | **0** |

Gegen D-102 (ohne Time): K-gewichtete Ausreißer 8 → 10 bei Vollaussteuerung, unbewertete 16 → 18. Time
kostet also zwei in jeder Spalte — erwartbar für ein Modul, das Transienten wiederholt. **Mit Kopfraum
bleibt es bei zwei K-gewichteten Ausreißern**, und der Limiter greift weiterhin kein einziges Mal.

**Der Maximierer-Test mit Time** (D-88, vom Nutzer als der härtere Fall benannt, weil ein Stutter
Transienten wiederholt statt sie wegzuschneiden):

| | ohne Kompensation | mit |
|---|---|---|
| Limiter-Reduktion | −0.113 dB | −0.115 dB |
| Autogain | −0.006 dB | +0.086 dB |
| Spitzen-Autogain | | 0.087 dB, gegen eine Decke von 6.0 |

Der Limiter arbeitet mit Kompensation **0.002 dB** härter — keine Rückkopplung, die davonläuft, und der
Autogain steht um Größenordnungen unter seiner Decke. Die Entscheidung aus D-88 hält auch mit dem Modul,
für das sie aufgehoben wurde.

**Rechenzeit, alle elf Module plus Analyzer**, bester von fünf verschränkten Runden:

| | Prozent eines Kerns |
|---|---|
| eine Instanz | 3.30 |
| zwei Instanzen | 6.43 |
| eine Instanz, dauerhaft überblendend | 6.53 |
| ohne Analyzer | 3.16 |

Verhältnisse: **1.95** für zwei Instanzen, **1.98** für den Crossfade. Der Analyzer kostet 0.13 Punkte,
also gut vier Prozent. **Die absolute Zahl ist nach D-101 keine Aussage** — sie steht hier als Verhältnis
und zum Vergleich innerhalb desselben Laufs.

---

**D-87 ist erledigt.** Die 1/√n-Normierung des Chorus ist gebaut (`ModulationModule.cpp`, `output = sum /
sqrt(voices)`), und die Messung mit vollständiger Kette bestätigt, dass die 3 dB zurück sind. Der
`[!mayfail]` hatte zwei Gründe; dieser ist weg.

**D-73 bleibt und ist jetzt eine Entscheidung, kein Befund.** Sieben von 132 Rezepten ohne Gate sitzen an
der Grenze: **5.3 %** gegen eine Regel von 5 %. **Ein Rezept** über der Linie, bei einer Grundgesamtheit von
132. Die Zahl hat sich über die letzten vier Phasen nicht bewegt — sie war 5.3 % vor Distortion, vor Noise,
vor Time.

Zwei Wege, und die Wahl liegt beim Nutzer:

1. **Die Regel so lassen und den Marker stehen lassen**, bis eines der sieben Rezepte aus einem anderen
   Grund fällt. Ehrlich, aber ein Test, der auf Dauer rot ist, wird irgendwann nicht mehr gelesen.
2. **Die Regel mit Begründung neu fassen.** Die 5 % waren eine runde Zahl, gesetzt bevor eines der elf
   Module existierte. Was sie meint — „fast alle Rezepte bleiben unter der Grenze" — ist mit 5.3 % erfüllt;
   was sie sagt, ist es nicht.

**Meine Empfehlung ist 2**, aber ausdrücklich nicht als stille Anpassung: die Regel bekäme dann den Satz
dazu, dass sie nach der vollständigen Kette einmal überprüft und auf 6 % gesetzt wurde, mit dem Datum und
den sieben Seeds. Eine Grenze nach der Messung zu verschieben ist genau das, was dieses Projekt sonst nicht
tut — deshalb entscheide ich es nicht allein.

---

### D-107 · A · ENTSCHIEDEN 2026-09-13 · Die 5-%-Regel wird als Konfidenzintervall geprüft, nicht als Vergleich
**Betrifft:** D-73, D-106, CLAUDE.md 1.3.

Festlegung des Nutzers: die Grenze bleibt bei 5 %, aber der Test prüft nicht mehr `Anteil <= 5 %`, sondern
ob 5 % im **Konfidenzintervall des gemessenen Anteils** liegt.

Bei 7 von 132 und 95 % Konfidenz (Wilson-Intervall, weil die Normalapproximation bei kleinen Anteilen
danebenliegt):

| | |
|---|---|
| gemessener Anteil | 5.30 % |
| 95-%-Intervall | **2.59 % bis 10.54 %** |
| Grenze | 5 % — **liegt darin**, der Test ist grün |

**Es wurde keine Zahl bewegt.** Was sich geändert hat, ist, dass der Test sagt, was er misst: eine Aussage
über eine Grundgesamtheit aus einer Stichprobe von 200 Seeds. Vier Phasen lang war er rot wegen **eines**
Rezepts, und ein Unterschied, der von Rauschen nicht zu trennen ist, sollte keinen Test rot machen.

**Das Verhalten an den Rändern**, gerechnet mit derselben Formel:

| Befund | Intervall | Ergebnis |
|---|---|---|
| 7 von 132 | 2.59 – 10.54 % | grün |
| 8 von 132 | 3.10 – 11.50 % | grün |
| 15 von 132 | 7.01 – 17.90 % | **rot** — 5 liegt darunter |

Der Test bleibt also empfindlich für das, worum es geht, und unempfindlich gegen das Rauschen einer
Stichprobe.

**Als allgemeine Regel in CLAUDE.md 1.3 eingetragen:** wo ein Test einen Anteil gegen eine Grenze prüft,
ist die Stichprobengröße Teil der Aussage.

---

### D-108 · A · ERLEDIGT · Die 1.5-dB-Zusage: zwei Rezepte verlangen mehr Anhebung als es gibt
**Betrifft:** D-18, D-70, D-73, D-106. Untersuchungspunkt, vom Nutzer so angelegt: die Zusage bleibt rot,
sie wird **nicht** umformuliert.

**Die Zusage** aus TASKS Phase 3 und D-18: jedes Rezept, das nicht an einer Grenze sitzt, landet
K-gewichtet innerhalb von 1.5 dB. Sie ist verletzt.

| | Vollaussteuerung | 3 dB Kopfraum |
|---|---|---|
| außerhalb 1.5 dB, K-gewichtet | **10** von 164 | **2** von 163 |

Acht der zehn verschwinden mit Kopfraum, sind also das Zusammentreffen mit der Decke und nicht der
Autogain — dieselbe Trennung wie in D-102. **Die Aussage über die Kette sind die zwei.**

**Die zwei, und was sie gemeinsam haben:**

| Seed | K-gewichtet | Autogain-Korrektur | Module |
|---|---|---|---|
| **V3-29VB-4YQ** | −2.48 dB | **5.60 dB** | filter modulation reverb |
| **V3-R69W-B4Z** | −2.00 dB | **5.79 dB** | time filter modulation delay reverb |

**Die Korrektur steht bei 5.60 und 5.79 dB gegen eine Decke von 6.00 dB** (D-18, `maximumBoostDb`). Beide
Rezepte verlangen mehr Anhebung, als der Autogain geben darf — sie bräuchten rund 8 dB. Es ist also **kein**
Versagen der Regelung, sondern ihr Bereich ist ausgeschöpft.

**Und daraus folgt, wo die eigentliche Ungenauigkeit sitzt:** die Prüfung nimmt Rezepte aus, die „an einer
Grenze sitzen", und definiert das als *innerhalb von 0.1 dB der Decke für mehr als 90 % des Laufs*. Ein
Rezept bei 5.79 dB sitzt praktisch an der Decke, fällt aber durch diese Definition — es wird also gegen
eine Zusage geprüft, von der es per Konstruktion ausgenommen sein sollte.

Beide enthalten **Modulation und Reverb**: das nasseste Modulpaar, und damit die leisesten Rezepte im
Bestand. Dass gerade sie die Decke erreichen, ist stimmig und kein Zufall.

**Kein Vorschlag zur Behebung in diesem Eintrag**, weil beide denkbaren Wege Entscheidungen sind, keine
Reparaturen:

1. **Die Decke von +6 dB anheben.** Sie stammt aus D-18 und wurde gesetzt, bevor es ein Modul gab, das so
   viel Pegel kostet. Der Preis ist mehr Rauschanhebung in leisen Passagen.
2. **Die Ausnahme „sitzt an einer Grenze" schärfen**, so dass sie greift, was sie meint. Dann wären die
   beiden ausgenommen und die Zusage erfüllt — aber die Rezepte blieben 2 dB zu leise, und das wäre
   wegdefiniert statt behoben.

**Der Marker bleibt, bis das entschieden ist.** Eine Zusage, die zweimal danebenliegt, ist ein Befund.

---

**Die Formprüfung der unbewerteten Ausreißer ist neu gefasst** (vom Nutzer angenommen) und **grün**. Sie
hält jetzt die Korrelation statt einer Liste:

- Ausreißer **mit** Filter folgen dem Typ. Hochpass nimmt Bass weg → unbewertet negativ. Tiefpass
  konzentriert ihn, der Autogain hebt an, um eine Lautheit auszugleichen, die das Ohr nicht hört →
  unbewertet positiv. K-gewichtet bleibt in beiden Fällen im Band.
- Ausreißer **ohne** Filter sind etwas anderes: dort hält der Autogain selbst nicht, und die fängt die
  Zusage oben.

Ein **Bandpass** würde die Prüfung reißen — er nimmt beide Enden weg, läse also negativ, ohne ein Hochpass
zu sein. Das ist der „etwas anderes hat sich geändert"-Alarm, den die alte Fassung wollte, nur beschreibt
sie jetzt, was heute gilt. Keine gepflegte Liste, kein Seed steht darin.

---

### D-108, Umsetzung · Die Ausnahme ist geschärft, der Marker bleibt — aus einem anderen Grund

Umgesetzt wie festgelegt: ausgenommen ist, **wessen Bedarf den Bereich übersteigt**. `GlueModule` meldet
dafür die ungeklemmte Forderung (`getRequiredGainDb`), also das, was der Autogain bräuchte, bevor die
+6/−9 dB greifen. Die Decke bleibt bei +6 dB.

**Die ehrliche Zahl, die neben der Ausnahme steht:**

> **11 von den 132 Rezepten ohne Gate brauchen mehr Anhebung, als der Autogain gibt — im Mittel 1.65 dB,
> im schlimmsten Fall 5.25 dB.**

Wächst sie, ist das ein Befund. Gemessen wird sie über dieselbe Grundgesamtheit wie die Zusage, also ohne
Gate-Rezepte: ein Gate senkt den Pegel absichtlich und der Autogain darf ihm nicht folgen (D-18). Mit
Gate-Rezepten las dieselbe Zeile 46 von 200 und sagte nichts.

**Die Ausnahme trifft genau, was sie treffen soll.** V3-29VB-4YQ und V3-R69W-B4Z — die zwei, die auch mit
Kopfraum außerhalb lagen — sind heraus, weil sie rund 8 dB verlangen und 6 bekommen.

---

**Der `[!mayfail]` bleibt trotzdem, und der Grund ist ein anderer als vermutet.** Auf dem vollausgesteuerten
Signal bleiben **acht** Rezepte außerhalb der 1.5 dB, deren Bedarf im Bereich liegt:

| Seed | K-gewichtet | Korrektur | Module |
|---|---|---|---|
| V3-1G4X-KFH | −1.71 | 4.36 | modulation delay |
| V3-4RRF-TBZ | −1.61 | 1.70 | noise modulation |
| V3-76SC-HXE | −1.87 | 2.34 | time modulation |
| V3-C8HE-18X | −1.90 | 5.00 | time modulation delay |
| V3-DHBX-BZ6 | −2.39 | 3.04 | time filter space |
| V3-ECAA-CQJ | −2.10 | 4.24 | time filter delay |
| V3-JSPB-7ZS | −1.74 | 1.52 | time delay |
| V3-TG92-GGF | −1.68 | 4.27 | noise modulation delay |

Korrekturen zwischen 1.52 und 5.00 dB: der Autogain hat reichlich Luft und liegt trotzdem zu tief. **Alle
acht sind negativ, und alle acht enthalten mindestens eines von Time, Modulation, Delay** — Module, die die
Lautheit über die Zeit bewegen.

**Das ist D-88, Punkt 1**: die asymmetrische Glättung (2 s hinauf, 250 ms hinunter, D-18) verzerrt nach
unten, sobald sich das Ziel bewegt — die Korrektur steigt langsam und fällt schnell, verbringt also mehr
Zeit unterhalb des Mittels. Dort an einem Seed mit 1.1 dB gemessen; hier an acht mit 1.6 bis 2.4 dB.

**Mit 3 dB Kopfraum bleiben davon null.** Es ist also das Zusammenspiel aus dieser Verzerrung und der
Decke, nicht die Verzerrung allein.

**Damit ist der Befund benannt statt offen**, aber nicht behoben. Die Entscheidung dazu steht in D-88 schon
formuliert: Option 2 wäre eine symmetrische Glättung, verworfen mit der Begründung, dass der Autogain dann
einem Gate hinterherliefe. Ob es einen Mittelweg gibt — etwa eine Glättung, die nur dann asymmetrisch
bleibt, wenn ein Gate im Rezept steht — ist nicht untersucht und wäre der nächste Schritt.

---

### D-109 · A · ERGEBNIS · Der Mittelweg bei der Autogain-Glättung ist tot, gemessen
**Betrifft:** D-18, D-88 Punkt 1, D-108. **Untersuchung, keine Umsetzung** — Auftrag des Nutzers.

**Die Frage.** Die asymmetrische Glättung (2 s hinauf, 250 ms hinunter) gibt es, damit der Autogain einem
Gate nicht hinterherläuft, und sie kostet 1.6 bis 2.4 dB auf acht Rezepten, die nur wandern. Gibt es ein
Kriterium **am Signal**, das die beiden Fälle trennt? Eine Regel über das Rezept wäre falsch: der Autogain
misst Pegel und soll nicht wissen müssen, welche Module in der Kette stehen.

**Zwei Maße, beide vor der Messung festgelegt** — am ungeglätteten Ziel, das `GlueModule` dafür jetzt
meldet (`getInstantDemandDb`):

- **Tiefe**: Spannweite vom 5. zum 95. Perzentil des Ziels, in dB.
- **Tempo**: Median der Änderung über 10 ms, in dB.

**Das Ergebnis:**

| | Tiefe (dB) | Tempo (dB/10 ms) |
|---|---|---|
| die acht wandernden | 1.37 … **8.21** | 0.014 … **0.035** |
| acht mit Gate | **1.61** … 8.34 | **0.023** … 0.042 |

**Beide Bereiche überlappen, auf beiden Maßen.** Bei der Tiefe vollständig — das tiefste Gate-Rezept
(1.61 dB) liegt unter fünf der acht wandernden. Beim Tempo fast: der Überlappungsbereich 0.023 bis 0.035
enthält vier aus jeder Gruppe.

**Damit ist der Mittelweg in dieser Form tot.** Ein Gate bewegt das Ziel nicht messbar anders als ein
Chorus oder eine Delayfahne — jedenfalls nicht in Tiefe und Tempo.

**Was die Untersuchung nicht ausschließt**, und das gehört dazu: sie widerlegt **diese beiden Maße**, nicht
jedes denkbare Kriterium. Ein Gate bewegt sich periodisch und auf dem Raster, ein Chorus sinusförmig und
frei — die **Form** der Bewegung wäre ein anderer Ansatz, und sie ist hier nicht gemessen. Wer ihn
aufgreift, braucht ein Maß für Periodizität und Rasterbindung und muss es wieder vorher festlegen.

**Der vertretbare Endzustand, falls der Mittelweg nicht kommt** (Formulierung des Nutzers, hier
festgehalten): **mit 3 dB Kopfraum bleiben null Rezepte außerhalb der 1.5 dB.** Das Problem tritt nur bei
Vollaussteuerung auf, also dort, wo die Verzerrung der Glättung auf die Decke des Limiters trifft. Der
`[!mayfail]` steht dann für eine **bekannte Eigenschaft** und nicht für einen ungeklärten Fehler — mit
Ursache, Messung und einer verworfenen Alternative im Protokoll.

Die Untersuchung liegt als `tests/AutogainTargetMotionTests.cpp` vor, verborgen hinter `[.]` wie die volle
Pegelerhebung, und lässt sich mit `ShuffleFX_tests "[motion]"` wiederholen.

---

### D-110 · C · Fehler und Korrektur · Ich habe `gui/Theme.h` überschrieben, ohne nachzusehen

Beim Beginn von Phase 4 habe ich `src/gui/Theme.h` neu geschrieben. Die Datei **gab es seit dem
Repository-Gerüst**, mit `theme::colour::` und `theme::size::` als verschachtelten Namensräumen, und
`PluginEditor.cpp` hängt daran. `cat > datei` fragt nicht, und ich habe nicht nachgesehen.

**Warum es nicht sofort auffiel:** ich habe nach jeder Änderung nur `--target ShuffleFX_tests` gebaut. Der
Editor gehört nicht zur Testbibliothek, also blieben 223 Tests grün, während das Plugin nicht mehr
übersetzte. Gezeigt hat es erst der Debug-Lauf, der alle Ziele baut.

**Behoben:** die ursprüngliche Datei aus `git show HEAD~3` zurückgeholt und meine Ergänzungen **hinein**
gebaut statt darüber. Die Änderung ist jetzt rein additiv — 58 Zeilen dazu, eine geändert (der
Kopfkommentar), alle ursprünglichen Tokens unverändert an ihrem Platz. `Theme.cpp` und die Tests folgen der
vorhandenen Namensstruktur.

**Zwei Regeln in CLAUDE.md 1.3 eingetragen**, beide mit dieser Herkunft: alle Ziele bauen, nicht nur die
Tests; und vor dem Überschreiben nachsehen, ob die Datei existiert.

Der Sache nach derselbe Fehler wie D-77, D-78 und D-104: etwas anderes geprüft als das, was läuft.

---

### D-111 · A · ENTSCHIEDEN 2026-09-13 · DESIGN 10.5 beschreibt Werte, die es nicht gibt
**Betrifft:** DESIGN 10.2–10.5, TASKS Phase 4. **Prüfung vor dem Bauen**, auf ausdrückliche Anweisung des
Nutzers — er hatte diesen Punkt selbst als den verdächtigsten benannt. Er hatte recht.

**Was DESIGN 10.5 sagt:** manuell hinzugefügte Module „bekommen die Werte, die der Generator für diesen
Seed berechnet hat (Sub-Seed existiert immer), **nicht** Werksdefaults".

**Was der Generator tut:**

1. Er **überspringt inaktive Module vollständig** — `if (! recipe.isActive (m)) continue;` in der
   Parameterschleife. Für ein Modul, das der Seed nicht aktiviert hat, hat er **nie etwas berechnet**. Die
   Werte, auf die sich 10.5 beruft, existieren nicht.

2. **Der rohe Wurf ist trotzdem reproduzierbar.** Jeder Parameter zieht aus `rngFor (seed, moduleId,
   paramBase + index)`, also aus einer reinen Funktion von Seed, Modul und Parameterindex. „Sub-Seed
   existiert immer" stimmt — man kann die Werte jederzeit nachrechnen, auch für ein Modul, das nie aktiv
   war.

3. **Aber zwei Dinge liegen über dem rohen Wurf, und die hängen vom Rest des Rezepts ab:**

   - **Die Ratenbeschränkung.** Ist Time mit einem TapeStop- oder Scratch-Slot aktiv, werden die Gewichte
     des Rate-Parameters **jedes** Moduls mit einer Menge langsamer Raten geschnitten. Welche Rate ein
     Modul zieht, hängt also an Times Slots.
   - **Fünf Kopplungen** (`scaleParam`) verändern Parameter **nach** dem Wurf, je nachdem welche anderen
     Module aktiv sind: Gate-Tiefe, Reverb-Mix wenn Delay dabei ist, Distortion-Mix, Delay- und Reverb-Mix
     gemeinsam. Das sind die Regeln aus DESIGN 7.4 und 7.7.

**Damit ist 10.5 unterbestimmt**, und zwar genau an der Stelle, an der es darauf ankommt. Drei Lesarten:

| | Was passiert | Preis |
|---|---|---|
| **a** Roher Wurf, ohne Kopplungen | billig, rein lokal, reproduzierbar | Das hinzugefügte Modul kann nasser sein, als der Generator es in dieser Gesellschaft je gemacht hätte. Reverb zu einem Rezept mit Delay bekäme den **ungedämpften** Mix — genau der Fall, für den die 0.7-Kopplung geschrieben wurde |
| **b** Generator neu laufen lassen, Modul erzwungen aktiv | konsistent mit allen Kopplungen | Ändert **auch die anderen** Module: die Kopplungen sind gegenseitig. Widerspricht „manuell hinzugefügt, der Rest bleibt" |
| **c** Roher Wurf, dann die Kopplungen **nur auf das neue Modul** anwenden | das neue Modul bekommt die Werte, die es in dieser Gesellschaft hätte; nichts Vorhandenes wird angefasst | Asymmetrisch: das Neue wird gegen das Bestehende gedämpft, das Bestehende nicht gegen das Neue |

**Empfehlung: c**, und die Asymmetrie ausdrücklich hinschreiben statt sie zu verschweigen. Die
Ratenbeschränkung lässt sich dabei **exakt** anwenden, weil sie nur von Times Slots abhängt und die stehen
bereits im Rezept.

**Nicht gebaut.** DESIGN 10.5 braucht zuerst den Satz, welche der drei Lesarten gilt — und das ist eine
Entscheidung über den Klang, nicht über den Code.

---

### D-111, Entscheidung · Variante c, und die Asymmetrie steht in DESIGN

Der Nutzer hat Variante c gewählt und die Begründung mitgegeben, die jetzt in DESIGN 10.5 steht: wer ein
Modul dazuholt, erwartet „das passt zum Rest", nicht „der Rest ordnet sich neu". **Ein Klick auf Reverb
darf nicht das Gate leiser machen.** Variante b wäre technisch konsistenter und würde genau diese Erwartung
brechen.

Zwei Festlegungen zur Umsetzung, beide in DESIGN eingetragen statt in eine Fußnote:

1. Die Kopplungen gelten gegen die Module, die **gerade aktiv sind**, einschließlich anderer manuell
   hinzugefügter. Erst Delay, dann Reverb: Reverb bekommt die Dämpfung durch Delay.
2. Wird ein hinzugefügtes Modul wieder entfernt, **bleiben die Werte der anderen unverändert**. Es gibt
   kein Zurückrechnen, weil es keinen Hinweg gab.

---

### D-112 · A · ERLEDIGT · Zwei Lücken in DESIGN 10.2, eine davon der sechste Fall desselben Musters
**Betrifft:** DESIGN 10.2–10.4, D-42, D-98, D-111. Prüfung vor dem Bauen, auf Anweisung des Nutzers.

**Was bereits gebaut ist und stimmt** — mehr, als ich erwartet hatte:

| Zusage | Stand |
|---|---|
| „Modul manuell entfernt → bleibt draußen" | `locks.removed` setzt das Gewicht auf 0 und überspringt es |
| „Modul manuell hinzugefügt → bleibt" | `locks.added` wird **vor** der Auswahl gesetzt |
| „Gesperrte Module zählen gegen Budget und Max-Module" | genau so: `take()` zieht die Kosten ab, bevor gewürfelt wird |
| 10.3 „Der Nutzer darf über Max-Module hinausgehen, keine Sperre" | `target = max(target, active)` — Angepinntes bleibt auch über dem Ziel |
| 10.4 „Bypass im Projekt-State" | `ModuleOverride::bypassed`, im State-Chunk gelesen und geschrieben |

**Lücke 1: `Locks::position` ist deklariert und wird nirgends gelesen.** DESIGN 10.2 verspricht bei einem
expliziten Lock „komplett unverändert, **Position inklusive**". Die Reihenfolge wird bei jedem Shuffle neu
gewürfelt und danach über den Constraint-Graphen sortiert; das Feld fasst niemand an. Der Code trägt sogar
einen Kommentar über die **Ausnahme** von einem Mechanismus, den es nicht gibt: „Glue ist letztes, immer.
Ein Lock auf seine Position wird ignoriert (D-42)."

Das ist der **sechste** Fall des Musters aus D-98 und D-101: `hasTail()`, der Laufzeit-Hash,
`NoiseModule::toneDb`, die beiden Distortion-Parameter, `minimumDeque` — und jetzt `Locks::position`.

**Lücke 2: „komplett unverändert" ist nur zur Hälfte Sache des Generators.** `locked` hält ein Modul drin
und (sobald Lücke 1 zu ist) an seinem Platz. Die **Werte** hält es nicht: die Parameterschleife würfelt
jedes aktive Modul aus dem neuen Seed neu. Wer ein gelocktes Modul unverändert haben will, muss seine Werte
vorher in `Overrides::params` schreiben — das ist Aufgabe des Aufrufers, und DESIGN liest sich, als täte es
der Generator.

**Was ohnehin Aufruferseite ist und noch nirgends existiert** (erwartbar, hier nur benannt, damit es nicht
vorausgesetzt wird): „Parameter editiert, Modul ungelockt → Override verfällt beim Shuffle", „Bypass wird
beim Shuffle aufgehoben", und aus 10.4 „beides undo-fähig" — Undo/Redo ist ein eigener Punkt in Phase 4.

**Zur Entscheidung:** Lücke 1 ist entweder zu bauen oder DESIGN 10.2 muss das „Position inklusive"
zurücknehmen. Ich baue es nicht ungefragt — ein Positions-Lock greift in die Reihenfolgeregeln aus 7.8 ein
(Constraint-Graph, Glue zuletzt), und ob ein gelocktes Modul eine Position halten darf, die die Constraints
verletzen würde, steht nirgends.

---

### D-113 · A · ENTSCHIEDEN 2026-09-13 · Die Reihenfolgeregeln schlagen das Lock — D-42 wird umgekehrt
**Betrifft:** DESIGN 8, 10.2, D-26, D-42, D-112.

**D-42 sagte: Locks gewinnen.** „Die Regeln 3 bis 5 werden nur auf ungesperrte Module angewandt. Macht eine
gesperrte Position eine dieser Regeln unmöglich, entfällt sie für diesen Seed."

**Das ist umgekehrt worden**, auf Festlegung des Nutzers, und die Begründung ist die bessere: **ein Lock ist
eine Bitte, keine Garantie über die Kette hinweg.** Wer Time auf Platz 5 sperrt und danach Delay und Reverb
auf 3 und 4 bekommt, hat „Time vor Raum" verletzt — und diese Regel gibt es, weil das Ergebnis sonst
meistens schlecht klingt. Eine Regel, die dem Klang dient, sollte nicht von einem Klick aufgehoben werden,
der nur „lass das so" meint.

**Die Reihenfolge beim Shuffle:**

1. Gesperrte Module auf ihre gemerkte Position.
2. Ungesperrte füllen die freien Plätze in gewürfelter Reihenfolge.
3. Die Regeln laufen darüber. Verletzt eine gesperrte Position eine Regel, wird sie verschoben.

**Zwei Stufen statt einer**, und das ist der eigentliche Gewinn gegenüber D-42:

| | Hält die Position | Gegen die Regeln |
|---|---|---|
| **Lock** | wenn möglich | nein |
| **Manuelles Verschieben** | immer | ja |

„Lass das so" gegen „ich will das so". D-42 kannte nur die zweite Stufe und gab sie der ersten Geste.

**Und die GUI zeigt eine verschobene gesperrte Position an**, statt sie still zu korrigieren. Ein Schloss,
das wortlos etwas anderes tut, als es verspricht, ist schlimmer als keines.

**Was unberührt bleibt:** Glue ist letztes Glied, ein Lock auf seine Position wird ignoriert — das war schon
in D-42 die Ausnahme und bleibt es.

---

### D-114 · A · ERLEDIGT · Zwei Lücken in DESIGN 12.4, bevor das Modul-Panel gebaut wird
**Betrifft:** DESIGN 12.4, 10.3, 10.6, D-08, D-15. Prüfung vor dem Bauen, wie bei D-111 und D-112.

DESIGN 12.4 beschreibt das Panel in vier Sätzen. Zwei Dinge, die es braucht, stehen nicht darin.

**Lücke 1 — wie weit reicht ein Slider?** 12.4 sagt „jeder mit schattiertem Randomizer-Range". Ein
schattierter Teilbereich setzt voraus, dass der Slider **weiter** reicht als der Bereich, aus dem der
Generator würfelt — sonst wäre die Schattierung der ganze Balken und sagte nichts. Wie weit, steht
nirgends. Der Mockup zeichnet das Band als schmalen Ausschnitt, gibt aber keine Zahlen.

Das ist keine Kosmetik: `ModuleOverride::params` hält heute einen `double`, also den Wert selbst, und ist
davon unberührt. Das **Delta-Format** aus 10.6 speichert aber „value: quantisiert 8–12 bit", und die
Quantisierung braucht einen Bezugsbereich. Wird der Slider breiter als der Generator-Bereich, muss der
Delta-Index auf den **Editier**-Bereich bezogen sein, sonst lässt sich ein Override außerhalb des
Wurfbereichs gar nicht kodieren. Das Bitlayout wird laut 10.6 erst in Phase 7 festgelegt, also kostet die
Entscheidung heute nichts — sie **bindet** aber Phase 7.

| Variante | Was der Slider abdeckt | Preis |
|---|---|---|
| a) So breit wie der Wurf | `paramRange()` | Die Schattierung ist der ganze Balken und damit sinnlos. Widerspricht 12.4 |
| b) Eigene Editier-Grenzen pro Parameter | eine neue Spalte in `ParamSpec` | ~90 Zahlen, die ich erfinden müsste, und jede davon eine stille Entscheidung |
| c) **Eine Regel statt einer Tabelle** | logarithmisch: ×0.5 bis ×2 der Wurfgrenzen; linear mit Einheit „%": auf 0…1 geklemmt; sonst linear: Spanne je Seite um 50 % erweitert | Einzelne Parameter bekommen Grenzen, die musikalisch nicht ideal sind |

**Empfehlung: c.** Aus demselben Grund, aus dem die Parameter überhaupt in einer Tabelle stehen statt als
Felder pro Modul: eine Regel ist prüfbar und eine Liste von neunzig erfundenen Zahlen ist es nicht. Wo die
Regel im Einzelfall daneben liegt, ist das später eine Zeile in der Tabelle — und dann eine bewusste
Ausnahme statt neunzig unbewusster.

**Lücke 2 — zwei von elf Modulen haben gar keine Parametertabelle.** `paramTable()` gibt für **Time**
`{nullptr, 0}` zurück (es hat Slots statt Parametern, D-15) und für **Glue** ebenfalls (seit Width ein
Performance-Regler ist, D-08). 12.4 beschreibt ein Panel, das es für diese beiden so nicht geben kann.

| Modul | Was das Panel zeigen müsste |
|---|---|
| Time | die ein bis zwei Slots: Modus, Rate, Länge, Position, Mix, Charakter — also eine eigene Ansicht, keine Parameterspalten |
| Glue | keinen einzigen gewürfelten Parameter. Kopf mit Bypass und Reset, Körper leer — oder gar kein Panel |

**Empfehlung:** Time bekommt eine eigene Slot-Ansicht anstelle des Parameterrasters, gebaut wenn das
Raster steht. Glue bekommt ein Panel mit Kopf und einem Satz, der sagt, dass hier nichts zu würfeln ist —
ein Tab, der sich nicht öffnen lässt, sieht kaputt aus, und der Kopf trägt Bypass und Reset, die es
wirklich gibt.

**Gebaut wird zunächst das Raster für die neun Module, die eines haben.** Time und Glue bekommen im Körper
den Hinweis, bis über ihre Ansichten entschieden ist.

### D-114, Zwischenstand · Variante c ist gebaut, und die Prüfung hat die Regel zweimal korrigiert
**Stand 2026-09-14.** Die Empfehlung ist umgesetzt (`ModulePanel::editRange`), die Frage bleibt offen —
der Nutzer kann b oder a immer noch wählen, es ist eine Funktion.

Der Test über **alle** gewürfelten Parameter aller elf Module (46 Stück) hat zwei Dinge gefunden, die beim
Aufschreiben der Regel nicht sichtbar waren:

1. **Die Prozent-Klemmung war falsch.** „Einheit % → 0…1" schließt Werte aus, die der Generator selbst
   erzeugt: **Space Width wird aus 1.0 bis 1.4 gewürfelt.** Ein Slider, der den eigenen Wert nicht
   darstellen kann, ist schlimmer als einer ohne Schattierung. Die Regel nimmt jetzt die Vereinigung:
   `{min(0, gewürfelt.min), max(1, gewürfelt.max)}`.

2. **Zwei Parameter haben kein „außerhalb".** Space **Phase** und Modulation **Spread** werden bereits über
   0…1 gewürfelt, also ist das Band der ganze Balken. Das ist keine Lücke, sondern die Wahrheit über diese
   beiden — eine Phase hat keine Werte jenseits einer vollen Umdrehung. Sie stehen **namentlich** im Test:
   ein dritter Fall fällt damit auf, statt still durchzulaufen.

**Was daran für Phase 7 hängt, damit es dort nicht neu hergeleitet wird:** das Modified-Seed-Delta aus
DESIGN 10.6 speichert „value: quantisiert 8–12 bit", und **der Bezugsbereich dieser Quantisierung ist der
Editier-Bereich, nicht der Wurf-Bereich.** `ModulePanel::editRange` ist damit nicht nur eine Frage der
Anzeige, sondern die Definition dessen, was ein Delta überhaupt ausdrücken kann:

- Ein Override außerhalb des Wurfbereichs hat **keinen** Index in der Rezept-Quantisierung — deshalb trägt
  `ModuleRecipe::edited` den Wert und nicht `params`.
- Wer das Bitlayout in Phase 7 festlegt, quantisiert über `editRange(recipe, module, index)`. Über
  `paramRange()` zu quantisieren wäre der naheliegende Fehler: er sieht richtig aus, kompiliert, und
  verliert still jeden Wert, den der Slider außerhalb des Wurfbereichs erlaubt.
- Die Bereiche für **Space Phase** und **Modulation Spread** sind identisch mit dem Wurfbereich (siehe
  oben). Für die beiden ist die Unterscheidung gegenstandslos, für alle anderen nicht.
- **Time hat keine Parametertabelle.** Seine Overrides sind mit „slot0.mode" verschlüsselt und sind
  Indizes bzw. quantisierte Werte im Slot; das Delta-Format braucht dafür einen eigenen Zweig, nicht
  `paramId:4bit`.

**Lücke 2 ist vorerst wie empfohlen gebaut:** Time und Glue bekommen Kopf und Formkasten, im Parameterfeld
steht eine Zeile, die sagt warum dort nichts ist. Die eigene Slot-Ansicht für Time steht noch aus.

---

### D-115 · B · ENTSCHIEDEN 2026-09-14 · Ein Re-Roll wendet die Kopplungen an
**Betrifft:** DESIGN 10.5, D-111, D-114. Aufgefallen beim Verdrahten, als ein Test etwas behauptete, das
nicht stimmt.

Der Re-Roll-Knopf im Panel würfelt ein Modul neu (DESIGN 10.5). Gebaut ist er über denselben Pfad wie das
manuelle Hinzufügen, `RecipeGenerator::drawModule` — und der **wendet die Kopplungen aus 7.4, 7.5 und 7.7
auf das gezogene Modul an**, gegen die Module, die gerade aktiv sind.

Für ein *hinzugefügtes* Modul steht das so in 10.5. Für ein *neu gewürfeltes*, das schon in der Kette war,
steht es nirgends.

| Variante | Was passiert | Preis |
|---|---|---|
| a) **Kopplungen anwenden** (gebaut) | Der neue Wurf passt zur Kette, wie beim Hinzufügen | Ein Re-Roll ist nicht dasselbe wie „derselbe Seed, andere Zahlen" — die Dämpfung kommt oben drauf |
| b) Roh würfeln | Ein Re-Roll ist genau der Wurf aus Seed und Purpose | Ein Gate neben Time bekommt beim Re-Roll die volle Tiefe zurück, die der Generator ihm genommen hat |

**Empfehlung: a, also so wie gebaut.** Der Grund ist derselbe wie bei D-111: die Dämpfungen gibt es, weil
das Ergebnis sonst meistens schlecht klingt, und ein Knopf, der sie umgeht, macht das Plugin an dieser
Stelle schlechter statt freier. Wer den rohen Wurf will, hat dafür den Slider.

**Folge, falls b:** `drawModule` braucht einen Schalter, und Add und Re-Roll laufen nicht mehr über
denselben Pfad.

**Entscheidung (2026-09-14): a, wie empfohlen.** Ein Re-Roll soll sich einfügen wie ein Hinzufügen.

**Daraus folgt eine Eigenschaft, die dokumentiert gehört und kein Fehler ist:** `drawModule (recipe, seed,
module, 0)` liefert **nicht** dasselbe wie das, was der Generator für dieses Modul im Rezept hinterlassen
hat. Der rohe Wurf ist derselbe — dieselbe Purpose, dieselbe Verteilung — aber `drawModule` legt die
Kopplungen noch einmal darüber, gegen die Kette wie sie jetzt steht. Wer die beiden gleichsetzt, schreibt
einen Test, der scheitert, ohne dass etwas kaputt ist; genau das ist beim Verdrahten passiert. Steht jetzt
am Kopf von `drawModule`.

---

### D-116 · B · ENTSCHIEDEN 2026-09-14 · Eine von Hand gezogene Reihenfolge überlebt den Shuffle
**Betrifft:** DESIGN 8, 10.2, D-113. Aufgefallen beim Bauen des Drag-Umsortierens.

D-113 hat zwei Stufen festgelegt und sie gegeneinander abgegrenzt:

| | Hält die Position | Gegen die Regeln |
|---|---|---|
| **Lock** | wenn möglich | nein |
| **Manuelles Verschieben** | immer | ja |

Was dort **nicht** steht: ob die zweite Stufe einen Shuffle überlebt. Die Tabelle in 10.2 hat keine Zeile
für „manuell verschoben". Ein Lock hat eine, ein Parameter-Edit hat eine, das Verschieben nicht.

| Variante | Beim nächsten Shuffle | Preis |
|---|---|---|
| a) **Bleibt**, für die Module, die wieder in der Kette sind | wie ein Lock: „ich will das so" ist mindestens so ausdrücklich wie „lass das so" | Ein Shuffle in drei Wochen hängt an einer Geste, an die sich niemand erinnert |
| b) Verfällt | wie ein Parameter-Edit an einem ungelockten Modul | Die ausdrücklichere Geste hält kürzer als die beiläufigere — genau die Umkehrung, die D-113 vermieden hat |
| c) Bleibt und sperrt das Modul implizit | am nächsten an „ich will das so" | Wer ein Modul verschiebt, sagt nichts darüber, ob es bleiben soll |

**Empfehlung: a.** Die Reihenfolge ist nach Modul-Id gespeichert, also wird sie auf das angewandt, was der
neue Wurf enthält; was nicht gewürfelt wurde, fällt still weg. Kein implizites Lock: Verschieben sagt, *wo*
ein Modul steht, nicht *dass* es da sein muss. „Alle lösen" räumt sie mit auf, denn sie ist eine Sperre
gegen die Regeln aus 8 und gehört damit zu dem, was der Knopf verspricht.

**Gebaut ist a.**

**Entscheidung (2026-09-14): a, wie gebaut.** Manuell verschoben überlebt einen Shuffle wie ein Lock, ist
aber keins, und „Alle lösen" räumt es mit auf — konsistent mit der Zwei-Stufen-Logik aus D-113.


---

### D-117 · A · ENTSCHIEDEN 2026-09-14 · Drei Festlegungen zum Delta-Format
**Betrifft:** DESIGN 4.1, 10.6, `docs/SEED_FORMAT.md`, D-114, D-29.4. Phase 7, erster Punkt.

Der Entwurf steht in `docs/SEED_FORMAT.md`. Drei Dinge darin sind Entscheidungen und keine Ableitungen,
und alle drei sind **nach dem ersten geteilten Seed nicht mehr frei**: ein Format, das jemand kopiert hat,
muss lesbar bleiben.

**1. Gehören Locks ins Delta?**

| | |
|---|---|
| dafür | Wer einen Seed weitergibt, gibt seinen Arbeitsstand weiter, und dazu gehört, was er festgehalten hat |
| dagegen | Ein Lock klingt nicht. Es bestimmt, was ein **künftiger** Shuffle tut, und das ist die Absicht des Absenders, nicht die Kette |

**Empfehlung: nein.** Die Werte, die ein Lock hält, stehen ohnehin in `params` und werden übertragen. Ein
Seed beschreibt eine Kette, keine Absicht. Kostet 10 Bit, die kein Klang sind. **So im Entwurf gebaut.**

**2. Wie kommt ein Re-Roll ins Delta?** Er ändert den Klang (andere Werte aus demselben Seed), und er
löscht dabei die gesetzten Werte — der Zähler ist danach der **einzige** Träger dieser Werte.

| Variante | Was im Delta steht | Preis |
|---|---|---|
| a) Zähler kodieren (4 Bit pro Modul in einer fünften Sektion) | „Modul 3, zweimal neu gewürfelt" | Kurz. Aber **versionsabhängig**: derselbe Zähler ergibt bei einer neuen Generator-Version andere Werte. Ein geteilter Seed klänge nach einem Versionssprung anders |
| b) **Beim Kodieren auflösen**: die Werte, die der Re-Roll ergeben hat, als gewöhnliche Parameter schreiben | „Modul 3: Depth 0.42, Mix 0.61, …" | Lang — ein Re-Roll kostet 6 bis 10 Einträge, also 24 bis 40 Zeichen. Dafür versionsfest und ohne fünfte Sektion |
| c) Gar nicht kodieren | nichts | Ein re-gewürfeltes Modul klingt nach dem Einfügen anders als beim Absender. Der Seed verspricht etwas, das er nicht hält |

**Empfehlung: b.** Ein geteilter Seed muss klingen wie beim Absender, und zwar auch dann noch, wenn die
Generator-Version steigt — genau das ist der Grund, warum das Rezept quantisierte Werte speichert und
keine Anweisungen. Ein Re-Roll ist kein typischer Edit; dass er nicht unter 12 Zeichen bleibt, ist der
richtige Preis. c wäre eine stille Lüge, a eine, die erst in einem Jahr auffällt.

**3. 12 Bit pro Parameterwert.** DESIGN 10.6 sagt „8–12 Bit". 12 gewählt, weil das Rezept 1024 Stufen
(10 Bit) über den **Wurf**-Bereich hat und das Delta über den **Editier**-Bereich quantisiert, der breiter
ist (D-114). Mit 10 Bit über den breiteren Bereich verschöbe eine Rundfahrt durch das Delta einen
gewürfelten Wert um bis zu eine halbe Rezeptstufe. Mit 12 Bit ist der Fehler kleiner als ein Achtel davon.
Kostet 2 Bit pro Eintrag. **Empfehlung: 12. So im Entwurf gebaut.**

**Entscheidung (2026-09-14): alle drei Empfehlungen angenommen.** Locks bleiben draußen, ein Re-Roll wird
beim Kodieren in gewöhnliche Parameterwerte aufgelöst, der Wert hat 12 Bit. Damit ist das Layout in
`docs/SEED_FORMAT.md` vollständig und eingefroren, sobald der erste Seed geteilt wird.


---

### D-118 · B · ENTSCHIEDEN 2026-09-14 · Zwei Instanzen, eine Datei
**Betrifft:** DESIGN 13, D-25. Aufgeworfen vom Nutzer beim Bauen der Favoriten.

DESIGN 13 sagt, dass Favoriten und History **atomar** geschrieben werden (`.tmp` → rename) und dass beim
Start ein Backup entsteht. Was dort **nicht** steht: beide Dateien sind global, und zwei ShuffleFX im
selben Projekt teilen sie sich.

**Atomar heißt nicht sicher.** Das Rename schützt davor, dass jemand eine halb geschriebene Datei liest.
Es schützt **nicht** vor dem verlorenen Schreibvorgang:

```
Instanz A liest  [x]
Instanz B liest  [x]
Instanz A schreibt [x, a]
Instanz B schreibt [x, b]      <- a ist weg, und niemand merkt es
```

Für die History ist das ein verlorener Seed in einer Liste von 500 — ärgerlich. Für die Favoriten ist es
ein Favorit, den jemand ausdrücklich benannt und gespeichert hat, und der beim nächsten Öffnen fehlt. Das
ist der Fall, der Vertrauen kostet.

| Variante | |
|---|---|
| a) Hinnehmen und dokumentieren | Billig, und falsch: „gespeichert" muss gespeichert heißen |
| b) Vor dem Schreiben neu lesen und zusammenführen | Verkleinert das Fenster auf Mikrosekunden, schließt es nicht |
| c) **`juce::InterProcessLock` um Lesen–Ändern–Schreiben** | Schließt es. Deckt auch zwei DAWs oder DAW plus Standalone ab, die getrennte Prozesse sind |

**Entscheidung: c, für Favoriten *und* History.** Die History hat dasselbe Muster und wurde in Phase 4
ohne Sperre gebaut — das ist hiermit nachgezogen, nicht nur für den neuen Fall repariert.

Zwei Punkte zur Umsetzung, die sonst später neu gefunden werden müssten:

- **Die Sperre umschließt das Lesen mit.** Eine Sperre nur um das Schreiben ändert nichts: die verlorene
  Änderung entsteht zwischen Lesen und Schreiben.
- **Läuft die Sperre in ein Zeitlimit, wird nicht geschrieben.** Lieber ein Favorit, der nicht ankommt und
  dessen Knopf sichtbar nichts getan hat, als eine Datei, die jemand anderem etwas wegnimmt.


---

### D-119 · A · ERLEDIGT 2026-09-15 · Das Modus-Dropdown tut nicht, was D-04 verspricht
**Betrifft:** DESIGN 4.1, 4.2, D-04, D-30. Gefunden beim Bauen des Dropdowns, auf ausdrückliche Anweisung
des Nutzers, es gegen D-04 zu prüfen.

D-04 und DESIGN 4.1 sagen: das Dropdown schreibt die oberen zwei Bit um, die unteren 30 bleiben — „derselbe
Wurf in anderem Charakter", Modi **direkt vergleichbar**.

**Die oberen zwei Bit werden umgeschrieben. Der Wurf ist trotzdem ein anderer.**

Der Grund steht in 4.2: jeder Sub-Seed ist `subSeed(seed, moduleId, purpose)` und bekommt den **vollen
32-Bit-Wert** — die Modus-Bits eingeschlossen. Ein anderer Modus heißt also ein anderer Sub-Seed für jede
einzelne Entscheidung. Die unteren 30 Bit bleiben im *String* stehen und haben auf das Ergebnis keinen
Einfluss mehr.

**Gemessen über 200 Seeds, Subtle gegen Rhythmic bei identischen unteren 30 Bit:**

| | |
|---|---|
| gleiches Swing | 40 von 200 |
| gleiches erstes Modul der Kette | 18 von 200 |
| Modul in beiden Ketten aktiv | 120 von 2000 möglichen Paaren |

Das sind die Zahlen, die man bei zwei **unabhängigen** Würfen erwartet. Die Modi sind heute nicht
vergleichbar, sie sind unabhängig.

| Variante | | Preis |
|---|---|---|
| a) **Sub-Seeds auf die unteren 30 Bit** umstellen, Modus separat übergeben | D-04 wird wahr: dieselbe Ziehungsfolge, andere Gewichte und Grenzen | **Jedes Rezept ändert sich.** Generator-Version 3 → 4, Golden-Dateien neu, jeder notierte Seed klingt anders |
| b) D-04 und DESIGN 4.1 korrigieren | Das Dropdown ist ein Shuffle mit gewähltem Charakter | Die Begründung in D-04 fällt weg, und das Dropdown ist dann kaum mehr als vier Shuffle-Knöpfe |
| c) Lassen und nichts sagen | — | Kommt nicht in Frage: DESIGN wäre dann an einer nachprüfbaren Stelle unwahr |

**Empfehlung: a, aber nicht heute.** Der Gewinn ist echt — vier Varianten desselben Wurfs
nebeneinanderzuhören ist etwas anderes als vier Würfe — und der Preis ist ein Versionssprung, den
`docs/GOLDEN_REGEN.md` beschreibt. Er gehört zusammen mit dem Hörtest und den Gewichtsanpassungen aus
Phase 7 in **einen** Sprung auf Version 4, nicht in zwei.

**Bis dahin ist das Dropdown gebaut wie es ist** und tut, was b beschreibt. Der Test
`[seed]` „Das Modus-Dropdown schreibt zwei Bit um" prüft heute nur die Bits, nicht die Vergleichbarkeit —
die Zeile dafür steht auskommentiert daneben, mit einem Verweis hierher.

**Entscheidung (2026-09-14): a, im Sammelsprung nach dem Hörtest.** Was dieser Sprung umfasst, steht als
Liste in `docs/GOLDEN_REGEN.md` Abschnitt 10, damit es dann nicht zusammengesucht werden muss.


---

### D-120 · C · ERGEBNIS 2026-09-14 · Rechenzeit am Ende von Phase 7
**Betrifft:** TASKS Phase 7, D-97, D-101, D-103.

Gemessen mit `[cost]`, Release, 48 kHz, Blockgröße 64, fünf Runden, alle elf Module aktiv.

**Die absoluten Zahlen sind sitzungsrelativ** (D-101) und stehen hier als Größenordnung, nicht als
Abnahme:

| | Prozent eines Kerns |
|---|---|
| eine Instanz, volle Kette | **3.0 – 3.3** |
| eine Instanz, leere Kette (nur Oversampler und Limiter) | 1.5 – 1.7 |
| zwei Instanzen | 6.1 – 6.6 |

Das Ziel „unter 3 %" aus TASKS ist damit knapp verfehlt oder knapp erreicht, je nach Nachmittag — und
genau deshalb ist es als Orientierung eingetragen und nicht als Bedingung.

**Die Zahlen, die etwas bedeuten**, weil sie Verhältnisse aus *einer* Runde sind:

| Verhältnis | Median über die Runden | Streuung über vier Läufe |
|---|---|---|
| zwei Instanzen / eine | 1.94 | 1.90 – 1.95 |
| dauernder Crossfade / Ruhe | 1.88 | 1.85 – 1.98 |
| volle Kette / leere Kette | 2.15 | 1.99 – 2.36 |

Die elf Module kosten also **gut das Doppelte** dessen, was eine Instanz allein für Oversampler und
Limiter ausgibt. Beide laufen immer, weil die gemeldete Latenz nicht vom Rezept abhängen darf (D-44,
D-85) — das ist der Preis dieser Zusage, und er ist jetzt beziffert.

**Nebenbefund: der Test war flatterhaft, und die Ursache war D-101 im Kleinen.** Er nahm von jeder
Konfiguration das Minimum über die Runden und teilte dann die Minima durcheinander. Der Quotient zweier
unabhängig minimierter Zahlen ist aber kein Quotient, der irgendwo aufgetreten ist: `zwei/eins` wanderte
so zwischen 1.97 und 2.39 und riss die Grenze von 2.3 zweimal, ohne dass etwas kaputt war.

Jetzt gilt: **absolute Zahl = schnellster Lauf, Verhältnis = Median der Verhältnisse pro Runde.** Zwei
Regeln, nicht eine, und der Grund ist verschieden. Bei einer einzelnen Zahl liegt die Störung nur in eine
Richtung — ein gestörter Lauf ist langsamer, nie schneller —, da ist das Minimum richtig. Ein Verhältnis
wird hier von beiden Seiten behauptet („etwa zwei, nicht mehr und nicht weniger"), und ein Minimum
verstecke eine Verschlechterung nach oben genauso zuverlässig, wie es Rauschen nach unten entfernt.

### D-120, Nebenpunkt · pluginval Level 10

**SUCCESS**, Release-Build, `--strictness-level 10 --validate-in-process`. In Phase 2 war Level 10 schon
grün; zwischen Phase 3 und 7 sind zehn Module, zwei Ketten, der Oversampler, der Analyzer und die ganze
GUI dazugekommen, und es ist grün geblieben. Damit ist es eine Bestätigung und kein Fund.


---

### D-121 · A · ENTSCHIEDEN 2026-09-15 · Pitch als zwölftes Modul, und welches Verfahren
**Betrifft:** DESIGN 5, 7, 8; `docs/DSP_NOTES.md` 16; `docs/GOLDEN_REGEN.md` Abschnitt 10.
Rahmen vom Nutzer vorgegeben, Verfahren und Parameterprüfung von mir.

**Der Rahmen, unverändert übernommen:** Position nach Filter und vor Distortion — Tonhöhenverschiebung auf
verzerrtem Material klingt schlechter als umgekehrt. Eigene Klasse, nicht Dreck und nicht Bewegung: es tut
etwas, das kein anderes Modul tut. Kosten 30.

**Das Verfahren: Delayline-Crossfade.** Der Vergleich der drei Kandidaten steht in DSP_NOTES 16.2 und wird
hier nicht wiederholt; die Kurzfassung ist, dass die Anforderung „beliebiges Material" PSOLA sofort
ausschließt und dass der Phase-Vocoder an **drei** Dingen zugleich scheitert: er verschmiert Transienten
(Eigenschaft des Verfahrens, kein Implementierungsfehler), er kostet bei brauchbarer Fensterlänge 42.7 ms
Latenz — die dieses Plugin konstant meldet, also immer —, und er liefe wegen D-21 im Crossfade **zweimal**,
als mit Abstand teuerster Baustein des Projekts.

Der Delayline-Crossfade ist nicht das bessere Verfahren. Er ist das einzige, das die drei harten Rahmen
zugleich einhält, und sein Artefakt — ein periodisches Flattern im Rhythmus der Kornlänge — ist der Klang
der klassischen Harmonizer-Hardware und damit eine Farbe statt eines Defekts.

**Zwei Folgen, die ausdrücklich festgehalten werden:**

1. **Formant entfällt.** Der Parameter stand als „optional, falls das Verfahren es hergibt" im Rahmen. Es
   gibt ihn nicht: ein Delayline-Shifter verschiebt das ganze Spektrum samt Hüllkurve, und Formanterhalt
   braucht eine Spektralanalyse (Cepstrum-Liftering trennt Hüllkurve und Anregung). Ohne STFT ist er nicht
   zu haben. Er kommt zurück, wenn je der Phase-Vocoder kommt, und dann zusammen mit ihm.
2. **Detune wird von null weggehalten**, Mindestbetrag 2 Cent. Bei Semitones 0 **und** Detune 0 stünden
   beide Lesezeiger still, während das Fenster weiterläuft — das Ergebnis wäre ein Tremolo ohne
   Tonhöhenänderung. Der Rahmen sagt „Detune immer aktiv"; das ist die technische Fassung davon.

**Die gemeldete Latenz ist 0**, und das ist keine Schönrechnung: die Verzögerung des Wet-Pfads ist
sägezahnförmig zwischen 0 und einer Kornlänge und lässt sich nicht als feste Zahl ausgleichen, weil es
keine gibt. Sie ist der Effekt, nicht Latenz — dieselbe Einordnung wie bei der Modulation (DSP_NOTES 9.3).
Ein Kammfilter gegen den Dry-Pfad entsteht nicht, weil das Wet auf einer anderen Tonhöhe liegt; die
Ausnahme ist Semitones 0 mit kleinem Detune, und dort ist die Schwebung genau das Gewollte.

**Der Rückfallweg, damit er nicht neu hergeleitet wird:** sagt der Hörtest, dass das Flattern auf
gehaltenen Pads zu viel ist, ist die Antwort ein Phase-Vocoder mit 1024/256 — 21.3 ms Latenz, Formanten
dann möglich, Rechenzeit dann der größte Posten im Plugin.

**Generator-Version:** ein zwölftes Modul ändert die Modulauswahl in **jedem** Rezept, auch in denen, in
denen Pitch nicht vorkommt — ein weiterer Kandidat verschiebt jede Ziehung. Das ist Version 4 und geht als
fünfter Punkt in den Sammelsprung, `docs/GOLDEN_REGEN.md` Abschnitt 10.


---

### D-121, Messung vom 2026-09-15 · Die Latenz, und ein Befund, der eine Entscheidung braucht

Der Shifter-Kern ist gebaut (`dsp/pitch/PitchShifter`), **noch nicht das Modul**: `ModuleId::pitch` machte
die Kette zwölf Module lang und änderte jede Ziehung, das ist Version 4 und wartet auf den Sammelsprung.
Der Audio-Teil lässt sich vorher messen, und das war der Auftrag.

**Latenz, gemessen bei 48 kHz und 60 ms Korn:**

| | |
|---|---|
| Gemeldete Zusatzlatenz | **0 Samples** |
| Tatsächlicher Rückstand des Wet-Pfads | 0 bis **2879 Samples = 60.0 ms**, sägezahnförmig |
| Gesamtlatenz des Plugins | unverändert |

**Die 60 ms liegen über der Marke von 50, die der Nutzer gezogen hat** — mit dem Unterschied, dass es
keine gemeldete Latenz ist, sondern die Laufzeit des Effekts selbst, wie beim Chorus. Ein Korn von 40 ms
gäbe 40 ms Rückstand bei praktisch gleichem Flattern (10.82 statt 10.84 dB, siehe unten). Das ist die
Stellschraube, falls die Marke wörtlich gemeint war.

**Flattern, auf rosa Rauschen, Hüllkurvenhub über 5-ms-Fenster:**

| | |
|---|---|
| Quinte, 60 ms Korn | 10.84 dB |
| Quinte, 40 ms Korn | 10.82 dB |
| 25 Cent, 60 ms Korn | **13.03 dB** |

**Der Befund, der eine Entscheidung braucht: bei kleinem Detune ist das Verfahren ein Flanger.** Die zwei
Abgriffe stehen eine halbe Überblendung auseinander — 30 ms —, lesen fast denselben Inhalt auf fast
derselben Tonhöhe und kammfiltern langsam gegeneinander. Die vorab gesetzte Grenze war 12 dB („eine
Modulation, kein Pumpen"); gemessen sind 13.03. **Die Grenze bleibt stehen**, der Test trägt `[!mayfail]`
mit dieser Begründung.

| Variante | |
|---|---|
| a) Bei kleinem Verhältnis auf **einen** Abgriff | Kein zweiter Abgriff, kein Kamm. Der eine muss dann mit einer kurzen Blende neu ansetzen, statt dauernd überblendet zu werden |
| b) Kornlänge mit dem Verhältnis **verkürzen** | Der Kamm bleibt, seine Frequenz steigt über den Bereich, in dem er als Flanger gehört wird |
| c) Detune-Bereich **enger** ziehen | Billigste Antwort, und sie nimmt dem Parameter das, wofür er da ist |
| d) So lassen | Bei Mix 20–60 % steht der Anteil nie allein, und ein langsamer Flanger auf dem Detune-Anteil ist möglicherweise genau das Andicken, das gewollt war |

**Empfehlung: a**, mit d als Rückfall, falls es im Hörtest ohnehin gut klingt. a ist die einzige Variante,
die die Ursache beseitigt statt sie zu verschieben.

**Zwei Strukturfehler auf dem Weg**, beide in DSP_NOTES 16.9 aufgeschrieben, weil beide plausibel aussahen:
der frei laufende Lesezeiger (120 ms Drift statt 60, Zeiger überholt den Schreiber) und die feste
Kornperiode (verschiebt kleine Intervalle **gar nicht** — 440.0 Hz gemessen, wo 446.4 bestellt waren). Die
Tonhöhenprüfung allein hätte den ersten durchgelassen; gefunden hat ihn die Latenzmessung.


---

### D-121, Umsetzung vom 2026-09-15 · Die Schwelle gibt es nicht, und drei Kennzahlen bis dahin

**Kornlänge 40 ms**, wie festgelegt. Rückstand des Wet-Pfads damit 0 bis **39.98 ms** gemessen, gemeldete
Latenz weiter 0. Das Flattern kostet die Verkürzung nichts: 10.82 gegen 10.84 dB.

**Variante a ist gebaut — und sie braucht keine Schwelle.** Das Kriterium stand vor dem Lauf fest: die
Schwelle ist das kleinste Intervall, bei dem die breite Überlappung eine *geringere* Hüllkurvenstreuung
ergibt als die schmale Übergabe. Gemessen über 0.1 bis 8.4 Halbtöne in Zehntelschritten:

**Die breite Überlappung gewinnt bei keinem Intervall.** Die schmale liegt überall 0.2 bis 0.35 dB
darunter, und die Richtung dreht sich an keiner Stelle. Also: eine Übergabe für den ganzen Bereich, kein
Umschalten — **und damit auch nichts, woran die von dir erwartete Umschaltung knacken könnte.** Variante d
wird als Rückfall nicht gebraucht, weil es keinen Übergang gibt.

`wideOverlap` bleibt im Code erreichbar: die Mutationsprobe zeigt damit, was die Wahl gebracht hat, und der
Hörtest kann dagegen vergleichen.

**Drei Kennzahlen, zwei davon untauglich — und das gehört aufgeschrieben, weil ich zweimal fast das
Falsche geschlossen hätte:**

| Kennzahl | Was sie sagte | Warum sie nicht trug |
|---|---|---|
| lautestes gegen leisestes Fenster, rosa Rauschen | elf Kreuzungen über dreißig Intervalle, „erste Kreuzung" bei 0.1 — dem ersten Schritt | Ein Extremwert, und Extremwerte sind Rauschen |
| Streuung der Hüllkurve, rosa Rauschen | 2.4 dB für beide Verfahren, bei jedem Intervall | Ein Kamm kerbt bei **festen** Frequenzen. Rauschen hat keine stehenden Teiltöne, an denen sich das zeigen könnte — die Messung suchte etwas, das ihr Reiz nicht enthält |
| Streuung der Hüllkurve, **harmonischer Ton** | saubere Trennung, überall dieselbe Richtung | Zwölf Harmonische von 220 Hz: die wandernden Kerben kreuzen die Teiltöne, und das **ist** eine Hüllkurvenänderung |

**Der Reiz entscheidet, nicht die Statistik.** Das ist die Lehre, und sie gilt auch gegen mich: die erste
Fassung des Flatter-Tests behauptete 13.03 dB bei 25 Cent gegen eine Grenze von 12 und nannte das einen
Befund. Mit der tauglichen Kennzahl war derselbe Fall unauffällig. **Die Grenze ist deshalb nicht
verschoben, sondern samt ihrer Kennzahl zurückgezogen**, und an ihre Stelle tritt eine Behauptung ohne
freie Zahl: die schmale Übergabe ist nicht schlechter als die breite, gemessen im selben Lauf.

**Was dabei offen bleibt und in den Hörtest gehört: die Blende selbst.** Gleichleistend ist richtig, wenn
die beiden Abgriffe unkorreliert sind; linear ist richtig, wenn sie dasselbe Signal mit kleinem Versatz
sind. Ein stehender Ton ist der korrelierte Fall — die Messung darauf begünstigt linear (0.65 gegen 0.77
dB) und sagt über einen Schlag nichts, bei dem die Abgriffe ein Korn auseinander lesen. Der Test behauptet
deshalb nur, dass die beiden Gesetze sich messbar unterscheiden, die Wahl also keine Kosmetik ist.
Gleichleistend bleibt vorerst, wie überall sonst im Projekt.

**Mutationsproben:** feste statt proportionale Überblendrate → rot (Tonhöhe und Detune). Verhältnis
invertiert → rot, acht Assertions. Lineare statt gleichleistender Blende → **grün**, das war die Lücke: es
gab keine Prüfung der Blende. Sie ist ergänzt, in der Form, die der Reiz hergibt.


---

### D-121, Vorbereitung vom 2026-09-15 · Was ohne `ModuleId::pitch` gebaut werden konnte, und was nicht
**Betrifft:** D-121, `docs/GOLDEN_REGEN.md` Punkt 1b.

**Detune ist nicht mehr „immer aktiv".** Er wird unabhängig vom Intervall gewürfelt, wie festgelegt. Die
Klemme auf mindestens 2 Cent ist ersatzlos weg, und sie fehlt nicht: bei Rate genau 1.0 gibt `sweepRate()`
null zurück, die Überblendung steht also mit den Zeigern still — kein Tremolo. Der Generator kann 0 Cent
ohnehin nicht ziehen, weil die quantisierte Range eine gerade Zahl Stufen um ihre Mitte hat. Ein Rezept mit
0 Halbtönen und 12 Cent ist damit der Verstimmungsfall.

**Gebaut:** `pitchParams` mit den drei Parametern und `semitoneWeights` in `Recipe.h`;
`PitchShifter::setFromParams`, das die aufgelösten Werte in der Reihenfolge der Tabelle liest; Tests für
beides, für die Gewichtssumme und für die Symmetrie jedes Paares.

**Nicht gebaut, und der Grund ist derselbe für alle drei:** `paramTable()`, `neutralRuleFor()` und das
Panel sind alle über `ModuleId` geschaltet. Ohne den Enum-Wert gibt es für sie kein Label, und mit ihm wird
`numModules` zwölf — was jede Ziehung ändert und die Golden-Dateien rot macht. Das ist genau Punkt 1b und
gehört in den Sprung. **Was dort noch zu tun ist, ist deshalb klein und aufgezählt:**

1. `ModuleId::pitch` in den Enum, `moduleInfo` um eine Zeile, `ModuleClass` um einen Wert.
2. `paramTable()` um ein `case`.
3. Modulgewichte pro Modus um eine Spalte (DESIGN 7.1).
4. Kettenregel: nach Filter, vor Distortion (DESIGN 8).
5. `RecipeApplier::neutralRuleFor` um drei Zeilen — Mix `scaled` gegen 0, Detune `scaled` gegen 0,
   Semitones ist eine Auswahl und hat keinen Neutralwert.
6. `ShuffleEngine` registriert das Modul und ruft `setFromParams`.
7. Golden-Dateien neu.

**Die Blende bleibt offen und steht jetzt in der Hörfragenliste** (`docs/LISTENING_SEEDS.md`). Die Messung
kann sie nicht entscheiden, und das ist belegt: eine frühere Messung trennte gleichleistend und linear um
0.12 dB und sah nach einer Antwort aus; die Trennung fiel auf 0.006 dB, als sich die Rate um zwei
Hundertstel Halbtöne änderte. Es war die Ausrichtung der Messfenster zur Überblendung, nicht das Gesetz.
Der Test behauptet dort jetzt nichts mehr und berichtet nur.

---

### D-119 + D-121, Ausführung vom 2026-09-15 · Generator-Version 3 → 4
**Betrifft:** `docs/GOLDEN_REGEN.md` Abschnitt 10 und 10.1, DESIGN 5, 7.1, 7.3, 8, 9.1.

Die Punkte 1 und 1b des Sammelsprungs sind zusammen gefahren, vor dem Gegenhören. Der Grund steht in der
Anweisung, die ihn ausgelöst hat: Gewichte, die man vor dem zwölften Modul und vor D-119 beurteilt, gelten
danach nicht mehr, und es hieße zweimal hören. Punkte 2 bis 4 hängen weiter am Hörurteil.

**Was sich geändert hat:** `rngFor` maskiert den Seed auf die unteren dreißig Bit; `ModuleId::pitch` ist
angemeldet, mit eigener Klasse Höhe, Kosten 30, einer Gewichtsspalte pro Modus und der Kettenregel „vor
Distortion, und nach Filter, solange der Filter zuerst kommt"; `paramTable`, `RecipeApplier::neutralRuleFor`,
`ChainBar` und das Panel kennen es; `currentGeneratorVersion` steht auf 4, im C++ und im Python-Spiegel.
161 von 200 Golden-Rezepten haben sich bewegt, Pitch kommt in 49 vor, und Subtles Swing in keinem einzigen.

**Drei Dinge, die dabei aufgefallen sind und nicht zum Plan gehörten:**

1. **Toter Zweig, gefunden vom Python-Spiegel, nicht vom Compiler.** Der Pitch-Fall in `intensityOf` stand
   unter einer frühen Rückgabe für `characteristic < 0`. Pitch hat keinen charakteristischen Parameter,
   also wurde der Zweig nie erreicht, Pitch maß immer 1.0, und die Kontrastregel wählte es nie. C++ und
   Python skalierten daraufhin verschiedene Module. Das ist derselbe Befund wie D-98 — etwas, das
   dasteht und nichts tut —, und er wäre ohne die zweite Implementierung nicht aufgefallen: der Code ist
   erreichbar im Sinne des Compilers, nur nicht im Sinne der Daten.
2. **Eine Prüfung, die an Bildinhalt hing.** Der Panel-Screenshot-Test zählte helle Pixel und verlangte
   einen Faktor vier. Das Panel hat eigene helle Pixel, das andere Rezept brachte mehr davon, der Faktor
   fiel auf 3.66. Die Zahl war nie die Aussage: die Aussage ist „die Bühne scheint nicht durch". Der Test
   rendert jetzt dasselbe Fenster ohne Panel und zählt die *unveränderten* Pixel — 56 von 391132, und
   ohne Panel 391132 von 391132.
3. **Die Modulgewichte sind arrays der Länge `numEffectModules`.** Bei zehn Einträgen hätte C++ die elfte
   Spalte still mit Null gefüllt: Pitch mit Gewicht 0 in jedem Modus, kein Warnhinweis, alle Tests grün.
   Der Kommentar an der Tabelle sagt das jetzt, und Mutationsprobe B stellt genau diesen Fall her.


---

### D-122 · B · ERLEDIGT 2026-10-27 · Der Versionssprung hat die blinde Seed-Liste entwertet
**Betrifft:** `docs/LISTENING_SEEDS.md`, `docs/LISTENING_SEEDS_KEY.md`, D-75, D-78, D-82.

**Problem:** Die fünfzehn Seeds für den Hörtest sind am 2026-09-12 **nach Eigenschaften ihrer Rezepte**
ausgesucht worden — Nummer 5 hatte ein Gate und einen Bandpass und war der leiseste, Nummer 7 war die
Attrappe mit einem Hochpass knapp innerhalb der Grenze, Nummer 13 hatte die höchste Gate-Tiefe der Liste
und verlor trotzdem nichts. Der Sprung auf Version 4 hat 161 von 200 Rezepten verschoben, und damit auch
diese. Gegengeprüft an dreien: Nummer 5 ist jetzt Space > Gate > Time **ohne Filter**, Nummer 12 ist
Time > Delay > Character **ohne Filter**, Nummer 13 ist Filter > Gate > Time. Die Auflösung in
`LISTENING_SEEDS_KEY.md` beschreibt Rezepte, die es nicht mehr gibt.

Das ist kein Fehler des Sprungs, sondern seine angekündigte Wirkung — aber es war in der Liste in
`GOLDEN_REGEN.md` Abschnitt 10 nicht aufgeführt, und das ist die Lücke: dort steht, was der Sprung an
*Werten* verschiebt, nicht, welche **Dokumente an bestimmten Werten hängen**. Die Golden-Dateien wurden
mitgedacht, die Hörliste nicht.

**Optionen:**
1. **Neu messen und neu auswählen, gleiche Rollen.** Der volle Pegellauf misst ohnehin alle 200
   Golden-Seeds; daraus dieselben Rollen neu besetzen — zwei Kandidaten für D-78, eine Attrappe, drei
   Gate-Tiefen, zwei Bandpässe, eine Nullmessung. Aufwand: ein Lauf plus die Auswahl. Die Rollen stehen
   fest, also wird nichts dabei erfunden.
2. **Ohne Liste hören.** Gewichte, Pitch und die Blende brauchen sie nicht; D-75, D-78 und D-82 schon.
   Dann bleiben diese drei offen, bis die Liste steht.
3. **Alte Liste weiterverwenden und die Rollen ignorieren.** Nicht empfohlen: eine blinde Liste ohne
   gültige Auflösung ist eine Liste, auf die sich nichts stützen lässt, und sie sieht aus wie eine, auf
   die sich etwas stützen ließe.

**Empfehlung: Option 1**, und zwar bevor du die drei Fragen hörst — der Rest des Hörtests kann sofort
laufen. Und in `GOLDEN_REGEN.md` gehört ein Schritt dazu: „prüfen, welche Dokumente an konkreten Seeds
hängen", damit der nächste Sprung die Liste nicht wieder still überfährt.

**Entscheidung (2026-09-15):** Option 1, umgesetzt. Beides ist erledigt — der Schritt steht als 9a in
`GOLDEN_REGEN.md`, die Liste ist neu gemessen und neu besetzt.

**Und das Messen ist jetzt wiederholbar, was es vorher nicht war.** Die Fassung vom September entstand aus
einer Messung, die niemand zweimal fahren konnte; deshalb war die einzige Möglichkeit, sie nach dem Sprung
wiederherzustellen, sie neu zu erraten. Jetzt liegt sie als verborgener Testfall vor, der alle 200
Golden-Seeds durch `ShuffleEngine` misst und `docs/samples/level-survey.tsv` schreibt. Nach dem nächsten
Sprung ist die Neubesetzung ein Lauf und eine Auswahl, keine Rekonstruktion.

Er schreibt eine Datei, statt mit `WARN` zu drucken: `WARN` ist eine der drei Messhilfen, die laut
CLAUDE.md 1.3 keinen Commit überleben dürfen, und eine Tabelle, die man nur im Testprotokoll sieht, ist
genau das Flüchtige, das den ersten Verlust verursacht hat.

**Ein Nebenbefund, der die Maske bestätigt.** Vier der fünfzehn Seeds tragen dieselbe Nummer und dieselbe
Rolle wie im September — 1, 4, 6 und 9 —, und **alle vier sind Subtle**. Subtles obere zwei Bit sind 00,
D-119 kann dort per Konstruktion nichts verschieben, und genau das ist eingetreten. Hätte sich dort etwas
bewegt, wäre die Maske falsch gesetzt.

---

### D-108, Nachmessung vom 2026-09-15 · Die Zahl ist gewachsen, und das war als Befund angekündigt
**Betrifft:** D-108, D-18. **Messung, keine Umsetzung.**

Der Eintrag oben sagt über die Zahl neben der Ausnahme: „Wächst sie, ist das ein Befund." Nach dem Sprung
auf Generator-Version 4 ist sie gewachsen, und weil die Grundgesamtheit dieselbe ist — dieselben 200
Golden-Seeds, dieselbe Messung, derselbe `[statistics-full]`-Lauf —, ist der Vergleich zulässig:

| | vor dem Sprung | nach dem Sprung |
|---|---|---|
| über der Reichweite des Autogains | 11 von 132 ohne Gate (8.3 %) | **16 von 135 ohne Gate (11.9 %)** |
| im Mittel zu leise | 1.65 dB | **1.95 dB** |
| schlimmster Fall | 5.25 dB | 4.96 dB |
| außerhalb 1.5 dB, K-gewichtet | 8 | **9** |
| sitzen die meiste Zeit an der Grenze | — | 47 von 200 |

**Was das ist und was es nicht ist.** Es sind **andere Rezepte** — 161 von 200 haben sich bewegt. Der
schlimmste Fall ist dabei *kleiner* geworden, es sind also nicht dieselben Rezepte plus fünf, sondern eine
andere Verteilung.

**Ob Pitch daran beteiligt ist, sagt diese Messung nicht.** Der Lauf zählt die sechzehn, ohne sie
einzeln aufzuführen; von den neun, die er namentlich nennt (die K-gewichteten Fehlschläge), hat **eines**
Pitch in der Kette. Das ist zu wenig für eine Aussage in die eine oder andere Richtung, und mehr steht hier
deshalb nicht. Wer es wissen will, lässt den Lauf die sechzehn mit ihren Modulen ausgeben — das ist eine
Zeile im Test und keine neue Messung.

Es ist auch **keine** Verschlechterung der Kette: an D-18, an der Glättung und am +6-dB-Deckel hat sich
nichts geändert. Was sich geändert hat, ist, welche Rezepte der Generator zieht.

**Damit bleibt es dieselbe offene Frage wie vorher** — die asymmetrische Glättung aus D-18, deren Preis
diese Rezepte sind —, nur mit einem größeren Preisschild. Sie steht in der Hörfragenliste als „Die 16
Ausreißer"; der Name stimmt jetzt wieder, vor dem Sprung waren es acht. Wenn das Urteil lautet, dass sie
stören, ist die Änderung eine DSP-Änderung und kein Versionssprung.

---

### D-123 · B · ERLEDIGT 2026-09-15 · Die Bühne bekommt die Maus
**Betrifft:** DESIGN 12.2 und 12.2a, TASKS Phase 4, `src/gui/StageControls.{h,cpp}`.

Der letzte offene Punkt aus Phase 4. Gezeichnet war die Bühne seit dem GUI-Bau, greifbar war nichts: die
fünf Werte kamen aus den Host-Parametern und das Bild folgte ihnen, aber weder die Knobs noch die Sonne
nahmen einen Druck an.

**Vorgaben des Nutzers, alle vier übernommen:** Sonne und großer Knob sind dasselbe Bedienelement (Global
Mix) und schreiben denselben Wert; vertikales Ziehen für alle Knobs, nicht rotierend, weil Drehknöpfe in
DAWs unüblich sind und sich falsch anfühlen; Shift für fein, Doppelklick auf Default, Rechtsklick für das
Host-Menü; und ein Zug, der auf dem großen Knob beginnt, darf die Sonne nicht zusätzlich als Fläche
bewegen.

**Was ich dabei entschieden habe, weil es nicht vorgegeben war:**

1. **Ein eigenes Bauteil, das nichts malt.** `paintScaffold` malt weiter, `StageControls` liegt über
   demselben Rechteck und nimmt nur die Maus. Der Grund ist derselbe, aus dem `Scaffold` eine freie
   Funktion ist: der Screenshot soll zeigen, was das Plugin malt, und ein Bauteil, das seine Knobs selbst
   malte, wäre eine zweite Zeichnung davon. Nebeneffekt, der zählt: Maus und Bild holen ihre Rechtecke aus
   derselben Funktion (`StageView::mixKnobBounds`), können also nicht auseinanderlaufen.
2. **Relativ, nicht absolut.** Ein Klick allein ändert nichts; der Wert bewegt sich erst, wenn die Maus
   sich bewegt. Absolut wäre für die Sonne naheliegend gewesen — sie *ist* eine Höhe —, hätte aber
   bedeutet, dass ein Klick irgendwo auf die Bühne den Mix sofort dorthin springen lässt. Für ein
   Bedienelement, das die halbe Fensterfläche einnimmt, ist das zu scharf.
3. **200 px für den ganzen Bereich, Shift durch fünf.** Ein voller Zug ist damit ein bequemer Griff, und
   ein Prozent ist im Feinmodus zehn Pixel. Die beiden Zahlen stehen **nicht** in `Theme.h`: dort steht,
   wie das Plugin aussieht, und diese beiden entscheiden, wie es sich anfühlt.
4. **Kein Ersatzmenü beim Rechtsklick.** Gibt der Host keins her (die Standalone tut das nicht), passiert
   nichts. Ein selbstgebautes Menü würde auflisten, was wir vermuten, dass der Host kann. Im VST3 unter FL
   ist das Menü da; die Standalone ist ohnehin nur ein Entwicklungsbehelf.

**Ein Fehler, den die Messung gefunden hat und nicht das Nachdenken.** Beim Umschalten des Feinmodus
mitten im Zug wurde neu verankert — an der *aktuellen* Mausposition. Damit fiel die Strecke seit dem
letzten Ereignis unter den Tisch: 25 px grob, dann 25 px fein landeten auf 0.625 statt 0.65, die feine
Hälfte zählte gar nicht. Der Anker ist jetzt das vorherige Ereignis. Aufgefallen ist es nur, weil der Test
die erwartete Zahl ausrechnet statt „hat sich was bewegt" zu prüfen.

---

### D-124 · B · ERLEDIGT 2026-09-16 · Die Kettenleiste zeigt die Kette, nicht den Katalog
**Betrifft:** DESIGN 12.3, `docs/ui-mockup.html`, `src/gui/ChainBar.cpp`.

**Aus dem Hörtest, also aus der Benutzung.** Der Mockup zeigt alle Module, die inaktiven bei 35 %
Deckkraft, und DESIGN 12.3 schrieb das fest. Mit zwölf Modulen und drei bis fünf aktiven sind das
überwiegend Tabs, die nichts aussagen — und sie scrollen, also kostet das Rauschen auch noch Weg.

**Neu:** einen Tab bekommt, was in der Kette ist — aktiv (gezogen oder von Hand hinzugefügt) oder von Hand
entfernt. Entfernte bleiben durchgestrichen stehen, weil sie eine Nutzerentscheidung tragen und weil der
Tab das einzige ist, was noch sagt, dass das Modul da war. Alles andere erscheint nicht; der Plus-Button
holt es zurück.

**Was die gedämpften Tabs geleistet haben, leistet der Plus-Button besser.** Ihre Aufgabe war, ein Modul zu
finden, das nicht in der Kette ist. Dafür ist eine Liste das bessere Werkzeug als eine Reihe, durch die man
scrollen muss — und es gab sie schon.

**Eine Kopplung, die still gebrochen wäre.** Das Plus-Menü baute seine Liste, indem es die Leiste nach den
gedämpften Tabs durchging. Das funktionierte nur, solange die Leiste alle zwölf hielt; mit der neuen Regel
hätte es **eine leere Liste** angeboten. Ein `PopupMenu` lässt sich nachträglich nicht fragen, was drin
steht, also wäre nichts rot geworden — der Knopf hätte einfach ein leeres Menü geöffnet. Die Liste ist
deshalb jetzt eine eigene Funktion (`availableToAdd`), die aus allen zwölf Modulen baut und einen Test hat.
Das ist derselbe Befund wie D-98, nur andersherum: nicht eine Schnittstelle, die niemand ruft, sondern eine
Annahme, die zwei Stellen teilten, ohne dass eine davon sie aussprach.

**Messbare Folge, und der Test hält sie fest:** ein typisches Rezept passt jetzt ins Fenster (vier Tabs plus
Plus gegen 960 px), statt die Leiste zum Scrollen zu zwingen. Vorher war „die Reihe ist breiter als das
Fenster" sogar eine Behauptung im Test — sie stand da als Begründung, warum überhaupt gescrollt wird.

**Ein eigener Fehler, den die Messung gefunden hat:** die erste Fassung des Plus-Tests behauptete, nach dem
Entfernen eines Moduls sei die Liste um genau eins länger. Ist sie nicht — Entfernen gibt Budget frei, der
Generator zieht etwas anderes nach. Die Prüfung sagt jetzt, was gemeint war: das entfernte Modul ist wieder
im Angebot.

---

### D-125 · B · ERLEDIGT 2026-09-17 · Bypass gehört in den Tab, nicht nur ins Panel
**Betrifft:** DESIGN 10.4 und 12.3, `src/gui/ChainBar.cpp`, `src/gui/ModulePanel.cpp`.

**Aus dem Hörtest.** Bypass gab es nur als Knopf im Modul-Panel, und das Panel muss man erst aufklappen.
Beim Hören will man drei Module durchprobieren — dreimal aufklappen, dreimal zuklappen, und dazwischen
verliert man, was man vergleichen wollte.

**Neu:** ein Punkt im Tab, unten links. Gefüllt in Cyan, solange das Modul läuft; ein grauer Ring, wenn es
stumm ist. Kreuz oben links, Schloss oben rechts, Punkt darunter in derselben Spalte, die für das Kreuz
ohnehin von Text frei bleibt. Glue bekommt keinen, aus demselben Grund, aus dem es kein Kreuz bekommt.

**Die drei Zustände mussten weit auseinanderliegen** und tun es an drei Merkmalen: entfernt ist gedämpft,
durchgestrichen und hat keinen Punkt; stumm behält volle Helligkeit und seinen Platz, nur der Wet-Balken
wird grau. **Nicht null, sondern grau** — wie viel Wet das Modul beitragen *würde*, ist beim Vergleichen
genau die Information, um die es geht, und ein leerer Balken sagt etwas anderes.

**Drei Dinge, die geprüft und nicht geglaubt wurden, weil die Anweisung danach gefragt hat:**

1. **Greift Bypass in der Kette?** Ja. `applyTo` nimmt das Modul aus der Reihenfolge, und `ShuffleEngine`
   liefert danach **bitgenau** dasselbe wie eine Kette, in der das Modul nie stand — 8192 Samples einzeln
   verglichen. Die Probe dagegen (Bypass als bloße Anzeigeflagge) macht die Prüfung rot.
2. **Lesen Punkt und Panel-Knopf denselben Zustand?** Ja, beide `Overrides::bypassed`, und beide *melden*
   nur, statt selbst zu schreiben — der Editor ruft für beide dieselbe Funktion. Damit das prüfbar ist,
   ist die Hervorhebung des Panel-Knopfs aus dem `paint` in `isActionOn` gezogen worden; vorher stand sie
   als Ausdruck mitten im Zeichnen und ließ sich nicht befragen. Dieselbe Bauform wie `availableToAdd` bei
   D-124, aus demselben Grund.
3. **Setzt Bypass ein Lock?** Nein, und das war die Frage mit dem größten Schadenspotenzial: ein
   stummgeschaltetes Modul, das sich implizit festhält, würde den nächsten Shuffle verändern, *weil*
   jemand verglichen hat. `locksFor` bekommt für ein stummes Modul keinen gesetzten Eintrag.

**Eine Farbe, die keine war.** Der graue Balken war zuerst `theme::colour::muted` — ein Lavendel mit einem
Drittel Sättigung. Gegen `chromeDark`, das selbst ein tiefes Violett ist, zählte der „graue" Balken **mehr**
gesättigte Pixel als der cyan-zu-pinke, den er ersetzte: 320 gegen 195. Die Palette hat deshalb jetzt ein
echtes Neutral (`meterMuted`), und die Prüfung misst weiter Sättigung, statt sich eine Schwelle zu suchen,
unter der auch Lavendel durchgeht.

---

### D-126 · A · ENTSCHIEDEN 2026-09-20 · Eine Modulzahl für alle Modi — und was die Budgets dazu sagen
**Betrifft:** D-49, DESIGN 7.1 und 7.2, `docs/GOLDEN_REGEN.md` Abschnitt 10. **Generator-Änderung, gehört
in den Sammelsprung.**

**Festgelegt (Nutzer, 2026-09-17):** die Zielanzahl wird für alle vier Modi dieselbe —
**3 → 30 %, 4 → 35 %, 5 → 25 %, 6 → 10 %**. D-49s modusabhängige Verteilungen (Subtle 1–3, Rhythmic und
Dirty 2–4, Chaos 3–5) entfallen. Die Modi unterscheiden sich danach nur noch darin, **welche** Module
gezogen werden, nicht mehr wie viele. Das Budget bleibt Obergrenze; wird die Zielanzahl nicht erreicht,
wird nicht nachgefüllt.

**Gefragt war, ob die Budgets das tragen. Sie tragen es nicht, und zwar deutlicher als vermutet.**

**Zuerst die Rechnung.** Billigstes Modul je Klasse, Raum zweimal, ergibt als kumulative Untergrenze:

| Module | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Punkte | 15 | 35 | 55 | 75 | 95 | **120** | 145 |

Damit steht fest, was ein Modus überhaupt erreichen kann: **Subtle mit 65 Punkten höchstens drei Module** —
nicht „selten sechs", sondern nie vier. Rhythmic und Dirty mit 100 höchstens fünf, Chaos mit 150 höchstens
sieben.

**Und es sind zwei Grenzen, nicht eine.** Neben dem Budget steht `maxModules` pro Modus (Subtle 3,
Rhythmic 4, Dirty 4, Chaos 5). Die schneidet die neue Verteilung ab, bevor das Budget überhaupt zur Sprache
kommt, und muss in jedem Fall auf mindestens 6 — sonst ist die Verteilung schon an dieser Stelle Papier.

**Dann die Messung**, mit dem Python-Spiegel, aufgehobener Modulobergrenze und heutigen Budgets, 40 000
Rezepte:

| Modus | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|
| Subtle (65) | 5.4 % | **94.6 %** | — | — | — |
| Rhythmic (100) | 0.2 % | 39.3 % | 57.3 % | 3.1 % | — |
| Dirty (100) | 0.3 % | 35.3 % | 59.8 % | 4.6 % | — |
| Chaos (150) | — | 28.9 % | 36.1 % | 26.1 % | 8.9 % |

**Nur Chaos trägt sie schon heute.** In Subtle wäre die neue Verteilung vollständig wirkungslos.

**Welches Budget es bräuchte**, gemessen über einen Sweep von 100 bis 210 (Abweichung = Summe der
Beträge gegen die Sollverteilung):

| Budget | Subtle | Rhythmic | Dirty | Chaos |
|---|---|---|---|---|
| 120 | 0.16 | 0.20 | 0.19 | 0.20 |
| 130 | 0.05 | 0.15 | 0.14 | 0.16 |
| 140 | **0.01** | 0.08 | 0.06 | 0.08 |
| 150 | 0.01 | 0.04 | 0.03 | 0.05 |
| 160 | 0.01 | 0.02 | 0.01 | 0.03 |
| 170 | 0.01 | **0.01** | **0.01** | **0.02** |

**Der Haken, und deshalb ist das eine Entscheidung und keine Rechnung:** je höher das Budget, desto weniger
tut es. Wie oft ein Rezept seine Zielanzahl wegen des Budgets *nicht* erreicht:

| Budget | Subtle | Rhythmic | Dirty | Chaos |
|---|---|---|---|---|
| 130 | 2.0 % | 9.1 % | 8.1 % | 9.9 % |
| 140 | 0.1 % | 3.8 % | 3.5 % | 4.1 % |
| 150 | 0.0 % | 1.4 % | 1.4 % | 1.7 % |
| 170 | 0.0 % | 0.1 % | 0.1 % | 0.2 % |

Bei 170 greift das Budget in einem von tausend Rezepten. Es steht dann noch da, aber es formt nichts mehr —
die Idee „teure Module kosten dich andere" ist damit aus.

**Optionen:**

1. **Ein gemeinsames Budget von 170, `maxModules` überall 6.** Die Verteilung stimmt in allen vier Modi auf
   einen Punkt genau. Preis: das Budget ist faktisch abgeschafft, und die Modi unterscheiden sich wirklich
   nur noch über die Gewichte — was genau das ist, was die Festlegung sagt.
2. **Ein gemeinsames Budget von 140, `maxModules` überall 6.** Die Verteilung stimmt auf wenige Punkte
   (6 kommt auf 6–10 % statt 10 %), und das Budget formt weiter: in 4 % der Rezepte bleibt die Kette unter
   ihrer Zielanzahl, weil teure Module gezogen wurden. Der Unterschied zwischen einem Dirty-Rezept mit
   Distortion und Pitch und einem mit Character und Space bleibt spürbar.
3. **Budgets pro Modus gestaffelt** (Subtle 140, Rhythmic/Dirty 165, Chaos 170), damit jeder Modus exakt
   trifft. Nicht empfohlen: das führt die Modusunterscheidung über die Anzahl durch die Hintertür wieder
   ein, die diese Änderung gerade abschafft.

**Empfehlung: Option 2.** Die Verteilung ist eine Absicht, keine Zusage auf die Nachkommastelle, und ein
Budget, das in einem von tausend Fällen greift, ist eine Zahl, die man beim nächsten Lesen für wirksam
hält. 140 hält beides: die Zielanzahl wird fast immer erreicht, und der Preis eines teuren Moduls ist
immer noch einer.

---

**Entscheidung (Nutzer, 2026-09-20): Option 2.** Gemeinsames Budget **140**, `maxModules` in allen vier
Modi **6**. Sechs bei 6 bis 10 % statt exakt 10 ist in Ordnung — die Verteilung war eine Absicht, keine
Zusage, und ein Budget, das noch etwas formt, ist mehr wert als eine exakt getroffene Zahl.

**Damit ist offen, was das gemeinsame Budget mit Subtle macht, und das ist beim Bauen zu prüfen.** Subtle
war der Modus, der wenig und leise macht, und diese Zurückhaltung kam **zur Hälfte aus dem kleinen
Budget**: 65 Punkte hießen drei Module und keine teuren. Nach der Änderung unterscheiden sich die Modi nur
noch über die Gewichte — welche Module gezogen werden —, nicht mehr über Anzahl und nicht mehr über Kosten.

**Wenn die Gewichte das allein nicht tragen, ist die Antwort nicht ein kleineres Budget, sondern schärfere
Gewichte:** teure Module in Subtle seltener, und die Intensitäts-Ranges dort enger. Ein kleineres Budget
für Subtle wäre die Modusunterscheidung über die Kosten durch die Hintertür, und genau die schafft diese
Entscheidung ab. Die Gewichte sind **Punkt 2** des Sammelsprungs und hängen ohnehin am Gegenhören, laufen
also im selben Zug; die Prüfung gehört zu 2b, damit beim Bauen beides zusammensteht.

**Was in jedem Fall dazugehört, sobald entschieden ist:** `maxModules` auf mindestens 6 in allen Modi,
sonst schneidet die alte Obergrenze die neue Verteilung ab — und die Fußzeile zeigt dann `n/6` statt `n/4`.

**Nicht betroffen: DESIGN 10.3.** Von Hand hinzugefügte Module zählen weiterhin nicht gegen die Grenze,
und das hängt an keiner der geänderten Zahlen: gepinnte Module werden vor der Schleife und vor jeder
Prüfung genommen. Das war bis heute eine Zusage ohne Prüfung — jetzt steht sie in
`tests/OrderLockTests.cpp` und wird in **64 von 64 Seeds** überschritten.

---

### D-127 · A · ERLEDIGT 2026-09-25 · Ein Shaper auf jedem Modul, und die Shape immer erreichbar
**Betrifft:** DESIGN 6, 7.5, 12.4, DSP_NOTES 13 und 17, `docs/GOLDEN_REGEN.md` Punkt 2c.
**Pflichtabschnitt liegt vor (DSP_NOTES 17), Code noch keiner** — Auftrag des Nutzers.

**Festgelegt (Nutzer, 2026-09-24):** die sieben Module ohne Shaper bekommen einen (Delay, Reverb,
Distortion, Character, Noise, Pitch, Modulation); Glue bleibt außen vor. Und die Shape-Felder sind bei
jedem Modul **immer** im Panel und immer editierbar, auch wenn die Tiefe null gewürfelt wurde.

**Vier Befunde aus der Vorarbeit, drei davon brauchen eine Antwort von dir:**

**1. Der Seed-Delta setzt eine harte Obergrenze — entschieden, weil das Format entscheidet.**
`[ 4 Bit moduleId ][ 4 Bit paramId ][ 12 Bit Wert ]` erlaubt **sechzehn** Parameter pro Modul. Mit fünf
Shaper-Parametern (Shape, Rate, Depth, Phase, Curve) landet Modulation bei 15 und passt; mit sieben
(zusätzlich Duty, Steps) bei 17 und passt nicht. **Also fünf**, und Duty/Steps werden Konstanten (0.5 und
4) plus eine feste Glättung von 2 % des Zyklus. `maxParamsPerModule` steigt von 12 auf 15.

**2. Mix liegt nicht im Modul, sondern in `ModuleChain` — und vier der sieben Shaper wollen Mix.**
Module mischen nicht selbst Dry/Wet (CLAUDE.md, Modul-Grenzen), und die Kette blendet mit einem
`SmoothedValue`, dessen Ziel einmal pro Block gesetzt wird. Die Kurve muss in die Kette, in den
Blend-Zweig, der beim Glätten ohnehin schon pro Sample läuft. Das ist die eine Stelle, durch die **jedes**
Modul geht. Keine Änderung an den vier Modulen selbst.

**3. Ein Tausch gegen den Vorschlag: Character bekommt Mix statt Drive.** Characters Drive-Bereich ist
1 bis 8 dB — eine Kurve darüber liest sich als leichtes Tremolo, nicht als rhythmischer Charakter. Über
Mix wandert das Signal zwischen trocken und gefärbt, und das ist der Eingriff. Bei Distortion bleibt es
bei Drive: 4 bis 18 dB ändern die Kennlinie hörbar, dort stimmt die Begründung aus dem Auftrag.

Und ein technischer Grund, der den Vorschlag stützt: **Pitch muss Mix nehmen und darf nicht Detune
nehmen.** Die Sweep-Rate der beiden Abgriffe ist proportional zu `|1 − rate|`; eine wandernde Rate
verschiebt die Übergabe laufend und macht die Blende unbeurteilbar, die ohnehin zum Hörtest ansteht.

**4. Modulation ist ein LFO auf einem LFO.** Das Modul hat eine eigene Rate. Bei `Sync = frei` läuft sie
in Hz und der Shaper in Notenwerten — es gibt keine Verwandtschaft, und das Ergebnis ist Schlamm.
**Vorschlag: der Shaper wirkt dort nur bei `Sync = synced`**, ein Eintrag für DSP_NOTES 13.1 statt einer
Sonderregel im Code.

**Zur Raten-Verwandtschaft (7.5), gefragt war ein Vorschlag vor dem Bauen.** Heute weichen bei elf Shapern
im Mittel 3.3 von der Basisrate ab — drei gleichzeitige Raten sind Unruhe, kein Groove.

- **Option A:** Abweichungswahrscheinlichkeit `min(0.30, 1/k)` bei k weiteren Shapern, damit im Mittel
  genau einer abweicht. Für heutige Rezepte ändert sich nichts.
- **Option B:** ein Rezept hat **höchstens zwei Raten** — die Basis und eine einmal pro Rezept gezogene
  Abweichung (doppelt oder halb); jeder weitere Shaper wählt 70 % Basis, 30 % diese eine Abweichung.

**Empfehlung: Option B.** Unabhängig von der Shaper-Anzahl (und damit auch von Punkt 2b, der die Modulzahl
verschiebt), in einem Satz zu sagen, und als Test formulierbar statt als Statistik: *ein Rezept enthält
höchstens zwei verschiedene Shaper-Raten.* Familienregel und die Aufhebung in Chaos bleiben.

**Die CPU, gemessen statt geschätzt** (`tests/ShaperCostTests.cpp`, beide Hälften im selben Lauf,
schnellster von fünf Durchgängen): acht zusätzliche Shaper kosten **+25.2 %** dessen, was die ganze Kette
heute kostet. Nicht klein, kein Ausschlusskriterium, und ab jetzt die Zahl, gegen die eine Optimierung
gemessen wird.

**Was noch zu entscheiden ist:** die Raten-Regel (A oder B), der Character-Tausch, und die
Modulation-Sonderbedingung. Danach geht das Ganze als **Punkt 2c** in den Sammelsprung — es vergrößert
jedes Rezept und ändert jede Ziehung.

---

### D-127, Umsetzung vom 2026-09-25 · Gebaut, mit drei Korrekturen an meinen eigenen Behauptungen
**Betrifft:** D-127, DESIGN 6, 7.5, DSP_NOTES 13.1 und 17. **Generator-Version 4 → 5.**

Alles aus dem Entwurf ist gebaut: sieben Shaper mit je fünf Parametern, `maxParamsPerModule` 12 → 15, die
Kurve im Blend-Zweig der Kette für die vier, die Mix bewegen, und im Modul für die drei anderen. Character
auf Mix, Modulation nur bei `Sync = synced`, Raten-Regel B. **187 von 200 Golden-Rezepten haben sich
bewegt**, und über 400 Seeds hat kein Rezept mehr als zwei Shaper-Raten.

**Punkt B ist keine Anzeigeänderung gewesen.** Das Panel hat noch nie etwas ausgeblendet — es zeichnet
jeden Parameter der Tabelle. Was fehlte, war, dass sieben Module überhaupt keine Shape hatten. Die
Einschränkung, die weg sollte, lautete also nicht „Felder verstecken sich", sondern „es gibt dort nichts zu
verstecken". Die Zusage, die das Ganze trägt, ist dafür jetzt eine Prüfung: **bei Tiefe null sind zwei
verschiedene Shapes bitgenau dasselbe Audio**, an allen sieben Modulen.

**Drei Dinge, die ich falsch aufgeschrieben hatte und die die Messung korrigiert hat:**

1. **Die Glättung verhindert keinen Knacks.** Ich hatte behauptet, ohne die 2 % Glättung klicke ein Pulse
   auf einem Mix. Die Mutationsprobe „Glättung weg" machte die Knacks-Prüfung **nicht** rot — weil die
   Tabelle 256 Stützstellen über einen ganzen Zyklus hat und die Interpolation jede Kante ohnehin über
   47 Samples verteilt. Was die Glättung kauft, ist die Breite der Rampe: der größte Sprung zwischen zwei
   Stützstellen fällt von 1.0 auf 0.20. Die Prüfung steht jetzt an der Tabelle, wo die Aussage wahr ist.
2. **„Die Kurve nimmt weg" gilt für den Wert, nicht für die Energie.** Meine erste Prüfung verglich die
   Energie des ganzen Renders und lag bei zwei von sieben daneben: weniger Chorus-Tiefe lässt die Abgriffe
   kohärenter summieren und kommt **lauter** heraus, und weniger Pitch-Mix führt zu einem trockenen Pfad,
   der sich nicht mehr teilweise auslöscht. Die Aussage ist eine über den Parameter und wird dort geprüft.
3. **Der Aufschlag ist kleiner als geschätzt: 19.3 % statt 25.2 %.** Die Vorabzahl kam aus der reinen
   Kurvenauswertung. Vier der sieben Kurven landen im Blend-Zweig, der ohnehin pro Sample läuft; dort
   kostet das Anwenden eine Multiplikation und keinen eigenen Durchgang.

---

### D-128 · A · ERLEDIGT 2026-09-25 · Die Phase hing an der Blockzerlegung, und das war älter als die Shaper
**Betrifft:** `src/dsp/Clock.h`, CLAUDE.md „Nichts darf von der Blockgröße abhängen". Gefunden beim Bau von
D-127.

**Der Befund.** `ppqAt(i)` rechnete `ppqAtBlockStart + ppqPerSample · i`. In Arithmetik ist das derselbe
Moment im Stück, in Fließkomma nicht: bei 64 Samples pro Block steht ein anderer Blockanfang und ein
anderes `i` als bei 4096, und die Summe rundet anders. Derselbe Moment kam ein letztes Bit verschieden
heraus.

**Warum es erst jetzt auffiel.** Drei Shaper haben das überlebt — die letzten Bits multiplizieren sich in
den Ausgang und verschwinden im Rundungsrauschen. Elf Shaper, von denen mehrere in Delaylines und
Rückkopplungspfade wirken, tun es nicht: der Unterschied wächst, bis er ein ganzes Sample ist. Die
Determinismus-Prüfung fiel bei Seed `V4-X3G5-SAX` aus, und die Teilmengen-Suche zeigte, dass **kein Modul
allein** abwich — erst Noise, Filter und Modulation zusammen.

**Die Reparatur.** `ppqAt` leitet die Position aus dem **ganzzahligen absoluten Sample-Index** ab, plus
einem Ursprung, der auf ein Gitter von 1e-12 Vierteln gerundet wird. Das Runden ist der eigentliche Trick:
es schluckt genau das letzte-Bit-Rauschen, in dem sich die beiden Zerlegungen unterscheiden. Swing bleibt
erhalten, weil alles weiterhin durch `swungPpqAt` geht — die Kurve folgt dem Takt wie vorher.

**Das Gitter ist zweiseitig eingeklemmt, und beide Seiten sind gemessen.** Gröber als das Rauschen bei den
Positionen, die ein Render besucht (1e-15), und feiner als die Drift, die die Clock-Tests bei einer
Temporampe zulassen (1e-12 eines Taktes). Ein mitwachsendes Gitter wurde versucht und ist in beide
Richtungen falsch: bei Takt vier unnötig grob, bei Takt dreitausend teurer als die Rampe erlaubt.

**Ein Nebenbefund, der eine Prüfung ehrlicher gemacht hat.** Der Temporampen-Test verglich eine
**zyklische** Größe linear: eine Taktphase von 1 − 1e-13 und eine von 0 sind dieselbe Stelle, und die
Subtraktion nannte sie einen ganzen Takt auseinander. Einer der zweihundert Blöcke landet genau auf einer
Taktlinie, und der Test bestand bis dahin nur, weil die Arithmetik zufällig auf der positiven Seite landete.
Er vergleicht jetzt auf dem Kreis. Dasselbe Muster wie DSP_NOTES 13.3.


---

### D-122, Umsetzung vom 2026-10-27 · Neu gemessen, neu besetzt, zwei Rollen mehr
**Betrifft:** D-122, `docs/LISTENING_SEEDS.md`, `docs/LISTENING_SEEDS_KEY.md`, D-75, D-78, D-82, D-127.

Option 1 ausgeführt: alle 200 Golden-Seeds neu gemessen und die Rollen neu besetzt. Die Erhebung ist ein
versteckter Testfall (`[survey][.]` in `AutogainStatisticsTests.cpp`), der **dieselbe `measure()`-Funktion**
benutzt wie die Pegelstatistik — kein zweiter Nachbau der Kette, sondern eine Auflistung dessen, was die
vorhandene Messung ohnehin rechnet (CLAUDE.md 1.3). Das Ergebnis liegt als `tests/listening-survey.tsv` bei
und lässt sich mit einem Befehl neu erzeugen.

**Was die Grundgesamtheit unter Version 5 sagt:** 43 von 200 Rezepten sitzen zu mehr als 90 % an der
Autogain-Grenze; ungewichtet reicht die Spanne von −11.30 bis +4.49 dB, K-gewichtet von −11.43 bis
−0.13 dB. 65 Rezepte haben ein Gate, 66 einen Filter (28 LP, 21 HP, 17 BP). 41 tragen einen Drive- oder
Level-Shaper, der langsamer als 1/8 läuft.

**Alle fünfzehn alten Rollen sind wieder besetzt, eine davon erweitert.** Rolle 11 hieß „Reverb allein" —
unter Version 5 gibt es kein Golden-Rezept mehr mit nur Reverb. Sie heißt jetzt „Reverb in einer Kette von
höchstens zwei Modulen", und der Partner ist Space, weil Space pannt und die Fahne nicht zeitlich
verschmiert. Das ist die einzige Abweichung, und sie steht in der Auflösung.

**Zwei Rollen sind dazugekommen** (16 und 17), weil seit Version 5 jedes Modul einen Shaper hat: ein
Rezept mit Drive-Shaper auf 1/2 und eines mit Level-Shaper auf 1/2 — beide langsamer als die 250 ms, mit
denen der Autogain absenkt. Das ist die Frage aus D-127, und sie hatte bisher keine Seeds.

**Was die neue Liste trägt und die alte nicht mehr konnte:** die D-78-Trennung steht wieder scharf —
Kandidat 2 bei −3.84 dB ungewichtet gegen −0.17 K-gewichtet, Attrappe 7 bei −1.34 gegen −0.18, und der
umgekehrte Fall 10 bei −0.91 gegen −4.34. Die drei Gate-Tiefen liegen wieder nicht monoton zum Pegelverlust
(0.83 / 0.81 / 0.37), was die D-82-Frage überhaupt erst stellbar macht.

---

### D-129 · B · ENTSCHIEDEN 2026-10-27 · Windows kommt als Ziel zurück — was das wirklich kostet
**Betrifft:** D-01, D-09, D-79, `CLAUDE.md` 4, DESIGN 2. **Kehrt D-01 teilweise um.**

**Anlass (Nutzer, 2026-10-27):** „Windows wäre schon ganz wichtig." D-01 hatte am 2026-09-12 festgelegt,
dass Windows als Ziel wegfällt und auf macOS entwickelt, gebaut, getestet und gehört wird. Das war eine
Entscheidung, also braucht ihre Umkehr eine.

**Was nachgesehen und nicht vermutet ist:**

**Die gute Hälfte — struktureller Aufwand: keiner.**

| | |
|---|---|
| Plattformspezifischer Code in `src/` | **keiner.** Keine Suchtreffer für `JUCE_MAC`, `__APPLE__`, CoreAudio, AudioUnit, Objective-C oder POSIX-Header |
| Compiler-Flags | `CMakeLists.txt` setzt keine eigenen, sondern `juce::juce_recommended_warning_flags` — JUCE übersetzt das auf MSVC nach `/W4`, auf Clang nach `-Wall -Wextra`. Die Regel aus CLAUDE.md 1.3 trägt sich selbst herüber |
| Windows-Skripte | `install.bat`, `regen_golden.bat`, `run_pluginval.bat` liegen im Repo |
| Golden-Dateien | per Konstruktion kompilerunabhängig: der Generator rechnet ausschließlich mit Ganzzahlen, genau dafür (D-09) |

**Die andere Hälfte — fünf Posten, vier davon hier schon belegbar.**

**1. Umlaute in String-Literalen, und das ist der sichere Fehlschlag.** Neun Codezeilen enthalten
Nicht-ASCII *innerhalb von Literalen* — `ALLE LÖSEN`, `LÄNGE`, `MIT ÄNDERUNGEN KOPIEREN`, `Höhe`, `×`, `·`
in `HeaderBar.cpp`, `ModulePanel.cpp`, `SeedMenu.cpp`, `FooterBar.cpp`, `Recipe.h`, `EncodingTests.cpp`.
MSVC liest Quelldateien **ohne `/utf-8` in der Systemcodepage**: aus den UTF-8-Bytes von `Ö` würde auf
einem deutschen Windows `Ã–`. Das ist exakt der Fehler, für den `theme::utf8` existiert (D-23) — nur
passiert er dort beim Zeichnen und hier schon beim Übersetzen, wo `theme::utf8` nicht mehr helfen kann.

> **Die Reparatur ist eine Zeile** in `CMakeLists.txt`:
> `target_compile_options(<ziel> PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)`, für jedes der vier Ziele.
> Auf Clang kostet sie nichts. Sie ist **absichtlich noch nicht eingebaut**: ungeprüfter Code für eine
> Plattform, die noch nicht entschieden ist, ist Bauen auf Vorrat (CLAUDE.md 1.2).

**2. Zwölf Bildprüfungen mit absoluter Schwelle.** Sie zählen Pixel in gerenderten Fenstern — und
Schriftrasterung läuft auf Windows über DirectWrite statt CoreText, bei identischer Schriftdatei. Die
Kandidaten: `ChainBarTests` 204 und 255, `ModulePanelTests` 362 und 765, `StageViewTests` 82, 89, 111, 253,
300 und 357, `ThemeTests` 150 und 151. **Neun weitere Pixelprüfungen sind unkritisch**, weil sie zwei
Renders im selben Lauf vergleichen — dieselbe Bauform, die D-101 für Rechenzeit verlangt, zahlt sich hier
ein zweites Mal aus.

**3. Die drei `.bat`-Skripte sind veraltet.** Alle drei nehmen als Vorgabe `build`; der dokumentierte Weg
heißt seit Phase 1 `build-release` und `build-debug`. Sie laufen, aber nur mit explizitem Argument. Zehn
Minuten Arbeit, kein Risiko.

**4. Was sich von hier aus *nicht* feststellen lässt.** Ob MSVC den Code so übersetzt, wie Clang es tut.
Erfahrungsgemäß wirft eine erste Portierung Fehler — andere Strenge bei Templates, fehlende `#include`s,
die auf libc++ transitiv da waren. Das ist Arbeit, kein Hindernis, aber es ist **nicht** beziffernbar,
ohne es zu tun, und ich beziffere es hier deshalb nicht.

**5. Die Prüfung, die D-09 vorgemerkt hat, wird dann fällig:** `regen_golden.bat` auf einem MSVC-Build
laufen lassen und prüfen, dass sich **keine** der drei Golden-Dateien ändert. Erwartet wird Byte-Gleichheit;
jede Abweichung ist ein echter Fund, weil im Generator kein Float vorkommt.

**Optionen:**

1. **Windows als gleichwertiges Ziel.** Beide Plattformen müssen grün sein, bevor etwas als fertig gilt —
   so wie heute Debug und Release beide grün sein müssen. Preis: jede Abnahme braucht einen Windows-Lauf,
   und ohne Windows-Rechner in dieser Sitzung heißt das, dass du ihn fährst.
2. **Windows als zweites Ziel, macOS führend.** Entwickelt und gehört wird auf macOS; Windows wird vor
   jedem Phasenabschluss einmal gebaut und getestet, nicht bei jedem Commit. Abweichungen werden als
   Befund behandelt, nicht als Blocker.
3. **Vorbereiten, nicht umschalten.** Die vier belegten Posten oben abarbeiten (`/utf-8`, die zwölf
   Schwellen durchsehen, die Skripte nachziehen), damit ein erster Windows-Build nicht an Dingen scheitert,
   die hier schon sichtbar sind — und die Zielentscheidung erst treffen, wenn du dort einmal gebaut hast.

**Empfehlung: Option 3, dann 2.** Die vier Posten kosten wenig und sind von hier aus prüfbar; alles
Weitere braucht eine Windows-Maschine, und eine Zusage „beide Plattformen grün" ohne die Möglichkeit, sie
hier einzulösen, wäre eine Zusage, die dieses Dokument sonst nicht macht. Option 1 ist richtig, sobald es
einen Windows-Lauf gibt, der automatisch läuft — das wäre eine CI, und die gibt es bisher nicht.

**Was mit CLAUDE.md und DESIGN passiert, sobald entschieden ist:** CLAUDE.md 4 beschreibt heute nur den
macOS-Weg und sagt über die `.bat`-Dateien „sind aber nicht mehr der Weg". DESIGN 2 nennt macOS als Ziel.
Beides gehört geändert, nicht ergänzt — zwei Plattformen, die gleichberechtigt beschrieben sind, oder eine
führende und eine zweite, je nach Option.


---

### D-129, Umsetzung vom 2026-10-27 · Option 3 gefahren: vorbereitet, nicht umgeschaltet
**Betrifft:** D-129. **Entscheidung des Nutzers: Option 3.**

Die vier von hier aus belegbaren Posten sind abgearbeitet. Was bleibt, braucht eine Windows-Maschine.

**1. `/utf-8` für MSVC, an allen vier Zielen.** `shufflefx_source_encoding()` in `CMakeLists.txt` setzt
`$<$<CXX_COMPILER_ID:MSVC>:/utf-8>` — auf Clang und GCC kostet das nichts, weil beide UTF-8 ohnehin
annehmen. **Und es hat einen Wächter:** `tests/EncodingTests.cpp` prüft `theme::utf8 ("LÖSEN").length() == 5`.
Unter einer falschen Codepage kämen die zwei Bytes des `Ö` als zwei Zeichen an, und die Zahl wäre nicht 5 —
der Test geht rot, bevor irgendetwas auf einen Bildschirm kommt. Das steht jetzt auch dort.

**2. Drei Bildprüfungen sind zu Vergleichen im selben Lauf geworden, nicht zu weicheren Zahlen.** Das ist
der Unterschied, auf den es ankommt: eine Schwelle zu lockern, weil eine andere Plattform andere Zahlen
liefert, wäre das Verschieben einer Grenze. Stattdessen sagen die drei jetzt etwas, das von der
Schriftrasterung nicht abhängt.

| Prüfung | vorher | jetzt | gemessen |
|---|---|---|---|
| Kettenleiste zeichnet ein Rezept | `painted > 200` | heller Anteil im Tab gegen den Spalt daneben | 406 gegen 0 |
| Glue hat kein Entfernen-Kreuz | `ink < 10` | Glues Ecke gegen die Ecke eines Tabs, das ein Kreuz hat | 0 gegen 13 |
| Time-Panel zeigt beide Slots | `ink > 40` | letzte Zelle gegen eine Zelle darunter, wo nichts gezeichnet wird | 958 gegen 0 |

**Ein Fund dabei, und er betrifft die alte Fassung.** Die erste Prüfung zählte *deckende* Pixel in einem
Bereich, der durchgehend deckend ist — die Zahl war die Größe der Fläche und keine Aussage über Tinte. Sie
hätte auch auf einem Tab ohne jeden Text bestanden. Aufgefallen ist das erst, als der Vergleichsbereich
ebenfalls 100 % deckend herauskam. Die Prüfung misst jetzt Helligkeit und trennt 406 gegen 0.

**3. Die drei `.bat`-Skripte zeigen wieder auf die heutigen Ordner** — `build-release`, und bei
`regen_golden.bat` `build-debug`, passend zu den `.sh`-Gegenstücken, die seit Phase 1 so heißen.

**4. Eine absolute Schwelle bleibt, mit Begründung.** `StageViewTests` prüft den Textschatten unter den
Knoblabels mit `inked > 20`. Sie hat ihre Kontrolle bereits im selben Lauf — der Vergleichswert ist der
dunkelste Punkt der Ränder desselben Streifens —, und der Kontrollfall ist dokumentiert: ohne Schatten
zählt sie **0**, mit Schatten **47**. Das ist die erste Prüfung, die auf Windows anzusehen ist; eine
vorsorgliche Lockerung ohne Messung wäre genau das, was CLAUDE.md verbietet.

**Nicht gemacht, weil es von hier nicht geht:** ob MSVC übersetzt, was Clang übersetzt. Und die Prüfung aus
D-09 — `regen_golden.bat` auf einem MSVC-Build, erwartet wird Byte-Gleichheit aller drei Golden-Dateien.

**Die Zielentscheidung steht weiter aus.** Erst wenn dort einmal gebaut wurde, lässt sich sagen, ob
„beide Plattformen grün" eine Zusage ist, die wir halten können, oder eine, die wir nur aufschreiben.

---

### D-129, erster MSVC-Build vom 2026-11-09 · ERGEBNIS · übersetzt, grün nach einer Testkorrektur
**Betrifft:** D-129, D-09, `tests/ModulePanelTests.cpp`. **Die Zielentscheidung bleibt beim Nutzer.**

**Anlass:** Der Release-Workflow (`.github/workflows/release.yml`, `windows-latest`) baut VST3, Standalone
und Tests und veröffentlicht nur bei grünen Tests. Der erste Lauf für v0.1.0 scheiterte an genau einer
Prüfung. Danach lokal nachgefahren: Windows 11, VS 2022 Build Tools (MSVC 14.44), `cmake -S . -B build -A x64`,
Release — derselbe Weg wie der Workflow.

**1. MSVC übersetzt, was Clang übersetzt.** Alle drei Ziele (`ShuffleFX_VST3`, `ShuffleFX_Standalone`,
`ShuffleFX_tests`) und `ShuffleFX_golden` bauen ohne einen einzigen Fehler und ohne Warnung aus `src/`.
`/utf-8` wirkt: der Wächter in `EncodingTests.cpp` ist grün.

**2. Ein Testfehler, und er lag im Test, nicht im Panel.** „The dot marks an edit, not a lock" zählte
0 cyanfarbene Pixel in jeder Zelle, auch dort, wo der Punkt gezeichnet sein musste (`marked == 1` → `0 == 1`).
Ursache: JUCE 8 legt auf Windows für `juce::Image` ein **Direct2D**-Bild an
(`NativeImageType::create` in `juce_Direct2DImage_windows.cpp`), auf macOS ein CoreGraphics-Bild. Direct2D
sammelt die Zeichenbefehle und schreibt sie erst ins Bild, wenn der `juce::Graphics`-Kontext endet. Der Test
las die Pixel, **während `g` noch lebte** — als einziger aller Bildtests; alle anderen schließen den Kontext
in einem Block oder geben das Bild per `return` zurück. Korrektur: der Kontext steht jetzt in einem eigenen
Block. Auf macOS ändert sich dadurch nichts, weil CoreGraphics ohnehin sofort in den Speicher schreibt.

**Die Lehre ist unangenehmer als der Fehler:** die erste Hälfte des Tests („gesperrt heißt kein Punkt") war
auf Windows grün, **ohne irgendetwas zu sehen** — null Pixel erfüllen `cyan == 0` immer. Erst die zweite
Hälfte, die einen Punkt *verlangt*, hat das aufgedeckt. Genau der Fall aus CLAUDE.md 1.3: eine Prüfung, die
nur Abwesenheit verlangt, braucht ein Gegenstück, das Anwesenheit verlangt.

**Nachweis, dass die Prüfung jetzt anschlägt (auf Windows):** korrigiert zählt die Depth-Zelle 16 cyanfarbene
Pixel, `marked == 1`. Mutationsprobe gegen die naheliegende Fehlimplementierung — `field.edited = set != nullptr`,
also jeder gespeicherte Wert gilt als Änderung: 10 von 13 Prüfungen rot (neun Punkte im gesperrten Panel,
dazu `marked == 1`). Zurückgenommen.

**3. Ergebnis der Suite, Release, MSVC:** 357 Testfälle — 356 bestanden, 1 „failed as expected"
(`AutogainStatistics`, absichtlich so markiert). Der einzige noch absolute Pixelschwellwert aus der Umsetzung
oben, der Textschatten in `StageViewTests` (`inked > 20`), ist auf Windows **bestanden**; die Zahl selbst ist
nicht ausgelesen.

**4. D-09 ist eingelöst.** `tools\regen_golden.bat all build Release` auf dem MSVC-Build, danach `cmp` gegen
die Blobs aus `HEAD`: `hashes_v1.json` (22012 Byte), `distributions_v1.json` (8985 Byte) und
`recipes_v1.json` (73814 Byte) sind **byte-gleich**. `git status` meldet sie trotzdem als geändert — nur
wegen der Zeilenenden (der Generator schreibt LF, der Checkout hat CRLF); `git diff` ist leer.

**5. Was noch nicht sauber ist — Befunde, nicht behoben:**

- **MSVC-Warnungen unter `/W4`, alle im Testcode.** CLAUDE.md 1.3 verlangt null. `AutogainStatisticsTests.cpp:486`
  C4244 (`__int64` → `long`), `SeedTests.cpp:178` C4389 (signed/unsigned in `==`), `DistributionTests.cpp:257`
  und `RecipeGoldenTests.cpp:31` C4702 (unerreichbarer Code hinter `FAIL`, das MSVC als werfend erkennt), und
  neunmal C4459 in `juce_SmoothedValue.h` — eine globale `sampleRate` in Testdateien verdeckt den
  JUCE-Parameter. Kein Fehler, aber auf Clang nicht sichtbar gewesen.
- **Ein Testlauf überschreibt `docs/screenshots/`.** Sieben PNGs, auf Windows mit DirectWrite gerastert. Für
  diesen Lauf zurückgesetzt; wer auf Windows testet, darf sie nicht mitcommitten.
- **Debug ist auf Windows nicht gebaut.** Nur Release, wie im Workflow.

**Die Zielentscheidung — gleichwertig oder zweitrangig — steht weiter aus**, ist jetzt aber treffbar: es gibt
einen Windows-Lauf, und er läuft automatisch mit jedem Release-Tag.

### D-130 · Formen aus dem gemeinsamen Designsystem · ENTSCHIEDEN 2026-11-11
**Betrifft:** DESIGN.md 12.6, `src/gui/Theme.h/.cpp`, ChainBar, HeaderBar, ModulePanel, SeedMenu.

**Entscheidung des Nutzers:** Alle eigenen Plugins und Apps bekommen ein gemeinsames Designsystem.
ShuffleFX **behält Farben und Schriften** (Archivo, JetBrains Mono, Lavendel/Amber/Cyan) und übernimmt
nur die Formen:

- **Eckenrundungen** statt „2 px überall": `cornerSmall` 4 (Marken), `cornerMedium` 8 (Standard: Tabs,
  Felder, Formvorschau), `cornerLarge` 10 (Seed-Menü als Dropdown), `cornerExtraLarge` 16 (Dialoge),
  `cornerFull` = Höhe/2 für Standard-Buttons (Kopfleiste, Slot-Pille, Menü-Buttons).
- **Gezeichnete Symbole auf einem 20 × 20-Raster mit 1,5 px Strich** (`size::iconGrid`, `size::iconStroke`,
  `theme::iconCell`): Chevrons, Kreuz und Plus mit runden Enden. Die Schloss-Marke bleibt Scheibe gegen Ring
  (DESIGN.md 10.2) — nur der Ring hat jetzt den gemeinsamen Strich.

Die Werte stehen als eigene Tokens in `theme::size`, nicht als Abhängigkeit auf den Designsystem-Code: die
Tests und Werkzeuge hängen weiter nur an diesem Repo.

### D-131 · Hersteller „Faderhaus" · ENTSCHIEDEN 2026-11-12
**Betrifft:** DESIGN.md (Tabelle „Name"), `CMakeLists.txt` (`COMPANY_NAME`).

**Entscheidung des Nutzers:** Alle eigenen Plugins erscheinen in der DAW unter dem Hersteller **Faderhaus** — dem
Hub, über den sie installiert und aktualisiert werden —, damit man sie im Plugin-Browser gesammelt findet.
`COMPANY_NAME` wechselt von `Private` auf `Faderhaus`.

Nur der angezeigte Herstellername ändert sich. Manufacturer-Code `Mipe` und Plugin-Code `Shfx` (D-29.10) bleiben,
damit bestehende Projekte ShuffleFX weiter finden; die Seeds und der Golden-Seed-Test sind nicht betroffen.

### D-132 · Name in der DAW „FH ShuffleFX" · ENTSCHIEDEN 2026-11-15
**Betrifft:** DESIGN.md (Tabelle „Name"), `CMakeLists.txt` (`PLUGIN_NAME`).

**Entscheidung des Nutzers:** Alle eigenen Plugins tragen in der DAW das Präfix **FH** (Faderhaus), damit man sie von
den eingebauten Plugins unterscheidet. Gesetzt wird nur `PLUGIN_NAME "FH ShuffleFX"`; `PRODUCT_NAME` bleibt
`ShuffleFX`, damit Bundle `ShuffleFX.vst3`, Standalone-Datei und Faderhaus-Katalog unverändert passen. Codes `Mipe`/`Shfx`
bleiben (D-29.10), Seeds und Golden-Seed-Test sind nicht betroffen.

### D-133 · GUI „Effekt-Rack" ersetzt die Synthwave-Bühne · ENTSCHIEDEN 2026-11-17
**Betrifft:** DESIGN.md 12 (neu geschrieben), `src/gui/*` (neu), `src/PluginEditor.*`, `src/dsp/ScopeTap.h`,
`assets/fonts`, `CMakeLists.txt`, die GUI-Tests.

**Entscheidung des Nutzers:** Er hat bei Claude Design ein komplettes Redesign beauftragt und umsetzen lassen.
Die Synthwave-Optik (Sonne, Gitterboden, Sterne, Wellenwände, Tab-Leiste, Overlay-Panel) entfällt ganz. An ihre
Stelle tritt ein Studio-Rack: Kopfleiste, Master-Spalte, ein Einschub pro Modul, offenes Modul im Rack,
Seeds-Popover, Menü „MODUL EINSETZEN", Fußzeile. Vorlage sind `SHUFFLEFX_UI_REDESIGN.md` und der Prototyp
`ShuffleFX_Prototyp_Main.dc.html` (bei Abweichungen gilt der Prototyp). DSP, Parameter, Seed-Logik und Kette
bleiben unverändert, das Fenster bleibt 960 × 626.

**Was dabei anders ist als im Handoff, und warum:**

1. **AUTO-LOCK nach Handänderung gibt es nicht.** Der Prototyp sperrt ein Modul automatisch, sobald ein Regler
   bewegt wird. Das hieße, die Override-Regel aus 10.2 zu ändern (von Hand gesetzte Werte verfallen beim
   Shuffle, wenn das Modul nicht gesperrt ist) — Logik, nicht Oberfläche. AUTO-LOCK (gestrichelt) zeigt deshalb
   den impliziten Lock, den es gibt: ein von Hand hinzugefügtes Modul. Eine Handänderung zeigt der Cyan-Punkt
   am Regler und EDIT am Seed-LCD. Soll eine Handänderung künftig wirklich sperren, ist das eine eigene
   Entscheidung über 10.2.
2. **Echte Parameter statt Platzhalter.** Auf der Platte stehen die ersten vier Felder ohne die Form-Auswahl,
   im offenen Modul alle. Die acht echten Shapes bekommen acht Formtasten (4 × 2 statt 3 × 2).
3. **Time hat Slots, keine 16 freien Steps** (D-15). Die 16 Steps zeigen, wo im Takt die Slots spielen
   (Position und Länge), und ein Klick setzt die Position des ersten Slots auf einen der sechs erlaubten
   Starts. Die Modustasten sind die sechs echten Modi (3 × 2 statt 2 × 2).
4. **Glue hat keine gewürfelten Werte** (D-114): statt GLUE/SÄTTIGUNG/CEILING steht auf der Platte, dass Glue
   über Width im Master gesteuert wird.
5. **Entfernte Module** stehen nach der Kette (vor dem freien Slot), nicht an ihrem alten Platz: die Kette
   kennt für sie keine Position mehr.
6. **Fußzeile:** BUDGET zeigt das Budget des Modus (z. B. 75/100) auf zehn Segmenten, nicht x/10. KETTE zählt
   wie bisher ohne Glue, der Nenner ist die Rack-Grenze 5.
7. **Seeds-Menü:** SEED KOPIEREN kopiert den modifizierten Seed (ohne Änderungen ist das der Seed). Der
   frühere zweite Kopierknopf und Favoriten mit eigenem Namen entfallen; ein Favorit per Stern heißt wie
   sein Seed. Dafür kam `ShuffleFXProcessor::saveFavoriteSeed` dazu.
8. **Barlow (normal)** für die Menü-Beschreibungen wurde nicht geladen; dort steht Archivo, das schon
   eingebettet war. Barlow Condensed 600/700/800 kam neu dazu (aus github.com/google/fonts, OFL beigelegt, mit
   Zustimmung des Nutzers). Archivo Bold wird nicht mehr gebraucht und ist entfernt.
9. **Animation:** Step- und Form-Playhead laufen auf 120 BPM der Editor-Uhr, nicht im Takt des Hosts.

**Signal-Display und Pegel lesen echtes Audio** über `ScopeTap` (`src/dsp/ScopeTap.h`): der Prozessor liest
den Puffer vor und nach der Engine, schreibt nur Atomics und gibt nichts zurück — dieselbe Form wie der
Analyzer (D-103). Allokationsfrei; Ein- und Ausgang laufen über denselben Chunk-Zähler.

**Tests:** Die Tests der alten Komponenten (ChainBar, ModulePanel, StageView, StageControls, Header, Layout,
Theme) sind ersetzt durch `RackGuiTests.cpp` und die angepassten Fälle in `OverrideWiringTests.cpp`. Was sie
festhielten und weiter gilt, prüfen die neuen Tests gegen das Rack: Treffer und Bild aus denselben
Rechtecken, nichts überlappt, Glue ohne Schloss/Kreuz/Griff, Bypass als ein Zustand an drei Stellen,
Punkt = Änderung und nicht Lock, Slider erreichen beide Enden des Bearbeitungsbereichs, ein Zug = ein
Undo-Schritt, Einfügepunkt beim Umsortieren. Bildtests schreiben keine Dateien mehr nach
`docs/screenshots/` — Screenshots der Windows-Fassung werden nicht committet; die PNGs dort zeigen die alte
Optik.

**Test-Build:** `-DPB_TEST_BUILD=ON` baut „FH ShuffleFX (test)" mit Herstellercode `Pbts` (Konvention aus
FH Kit), den `collect-vsts.ps1` nach `Common Files\VST3\Faderhaus\Test` sammelt.

### D-134 · Hörtest-Rückmeldungen: Lock, Hinzufügen, Modus, Raten, Presets · ENTSCHIEDEN 2026-11-19
**Betrifft:** DESIGN.md 5.2, 7.5, 10.2, 10.3, 12.5, 13a; `core/OverrideRules`, `core/RecipeGenerator`,
`core/Seed`, `core/Recipe.h`, `core/SeedDelta`, `persist/Preset` (neu), Prozessor, Seeds-Menü.

**Auftrag des Nutzers** (Hörtest, über die Hauptsession). Sechs Punkte; was jeweils die Ursache war:

1. **Ein gesperrtes Modul kam nach dem Shuffle mit anderen Werten zurück.** Zwei Ursachen. Bei Time hielt das
   Schloss die Slot-Felder, nicht die Slot-*Anzahl*, und `applyTo` setzte die Länge (Index in die Liste ihres
   Modus) vor dem Modus, also unter dem Modus des neuen Seeds gekappt. Und ein von Hand hinzugefügtes Modul
   (AUTO-LOCK) speicherte gar keine Werte: es zog sie aus dem Sub-Seed, der sich mit jedem Seed ändert.
   Jetzt: `slots` im Override, Modi zuerst, und `overrides::forShuffle` schreibt die Werte hinzugefügter
   Module in den Override, bevor gewürfelt wird.
2. **Raten nicht langsamer als 1/4** (die langsamste war 1/2). Neu: 1, 2 und 4 Takte, mit Gewicht 0 — nur
   von Hand erreichbar. Eine gewichtete Wahl über elf Optionen mit drei Nullen geht exakt den Weg der Wahl
   über acht, und die Raten-Arithmetik des Generators (Verwandtschaft, TapeStop-Ausschluss) bleibt auf den
   ersten acht (`numGeneratorRates`). **Kein Generator-Versionssprung, die Golden-Dateien bleiben unverändert**
   (Golden-Test grün). Das Delta-Format steigt auf Version 2, weil eine Rate jetzt über 0..10 quantisiert
   wird; Version 1 wird weiter gelesen, mit 0..7.
3. **Einsetzen eines Moduls nahm manchmal ein anderes heraus.** Der Generator setzte hinzugefügte Module vor
   der Auswahl; ihre Kosten oder ihre Klasse verdrängten ein gezogenes Modul, und die Kopplungen verschoben
   die Werte der übrigen — das, was DESIGN 10.5 seit D-111 ausschließt. Jetzt erzeugt er die Kette ohne sie
   und setzt sie danach über `drawModule` dazu (Schritt 10). Dazu: ein Lock ändert die Auswahl nur, wenn
   das gesperrte Modul sonst fehlt — vorher konnte schon das Sperren eines vorhandenen Moduls über das Budget
   ein anderes verdrängen.
4. **Reihenfolge per Drag & Drop:** gibt es seit dem Rack (D-133) am Griff jedes Einschubs; der Hörtest lief
   noch auf 0.2.2. Keine Änderung.
5. **Bearbeitete Seeds speichern, benennen, als Datei weitergeben.** Seeds-Menü: Namensfeld mit SPEICHERN
   (Favorit unter Namen), EXPORT und IMPORT einer `.shufflefx`-Datei (DESIGN 13a). Sie enthält zusätzlich die
   Werte bitgenau, die fünf Host-Parameter und die gespielte Reihenfolge.
6. **Shuffle änderte den Modus.** Der nächste Seed kam aus `splitmix64` samt der beiden Modus-Bits. Jetzt
   `seed::nextForShuffle`: neuer Seed, gleicher Modus.

**Tests** (`LockAndAddTests.cpp`): Lock über fünf Shuffles für jedes Modul vieler Seeds, Time eingeschlossen;
hinzugefügtes Modul über Shuffles; Hinzufügen lässt jedes vorhandene Modul drin und mit gleichen Werten;
Sperren ändert die Auswahl nicht; Shuffle behält den Modus; Preset in frischer Instanz byte-gleich; Raten.
**Probe:** die Tests für 1, 3 und 6 liefen zuerst gegen den alten Code (die neuen Funktionen mit altem
Verhalten) und waren rot — 20, 1235 und 597 Fehlschläge, das hinzugefügte Modul 201; der Preset-Test war
ohne die bitgenauen Werte rot (20). `Locking Time stores its slots` zählt jetzt 13 Einträge (die
Slot-Anzahl kam dazu).

Nebenbei: die Favoriten-Tests teilten sich einen festen Temp-Ordner und störten sich unter `ctest -j`;
jeder Testfall hat jetzt seinen eigenen.

### D-135 · Zweiter Hörtest: Lock hält das ganze Modul; von Hand wählbare Optionen · ENTSCHIEDEN 2026-11-20
**Betrifft:** DESIGN.md 5.2, 10.2; `core/OverrideRules` (`holdLocks`), Prozessor (`refreshRecipe`),
`core/Recipe.h`, `core/SeedDelta` (Format 3), `dsp/RecipeApplier`, `dsp/ShuffleEngine`.

**Rückmeldung:** „Bei einem gelockten Effekt sind die Werte eingefroren, aber der Lowpass wird manchmal zum
Highpass, und beim Reverb wechselt trotzdem die Art."

**Befund.** Über den einfachen Weg — sperren, shuffeln — hielt das Schloss seit D-134 bereits alles, auch Typ
und Auswahlen; der Test dafür (alle Module vieler Seeds, fünf Shuffles) war und ist grün. Lücken gab es auf
drei anderen Wegen, und alle drei treffen das ganze Modul samt Typ:

1. **Ein von Hand eingesetztes Modul (AUTO-LOCK) trug bis zum nächsten Shuffle keine Werte.** Sie kamen aus
   dem Sub-Seed. `forShuffle` schrieb sie beim Shuffle fest — ein **Stil-Wechsel** ändert den Seed aber auch,
   und dort wurde das Modul unter dem Schloss komplett neu gewürfelt.
2. **RESET auf einem gesperrten Modul** leerte den Override; das Schloss hielt danach nichts mehr, und der
   nächste Shuffle würfelte alles neu.
3. **Doppelklick auf einen Wert** (zurück auf den Seed-Wert) nahm genau diesen Wert aus dem Schloss — beim
   Typ-Regler also den Typ.

**Entscheidung.** Nicht drei Stellen flicken, sondern die Regel umdrehen: **jedes gesperrte oder eingesetzte
Modul trägt jederzeit den vollständigen Satz seiner Werte.** `overrides::holdLocks` füllt nach jeder Änderung
(`refreshRecipe`) auf, was fehlt, aus dem, was gerade spielt; vorhandene Werte bleiben. Damit ist es egal,
was den Seed später bewegt. RESET und Doppelklick setzen auf den Wurf des aktuellen Seeds zurück, und das
Schloss hält ab dann diesen Stand. Der modifizierte Seed-String ändert sich dadurch nicht: Werte, die dem
Wurf gleichen, schreibt das Delta ohnehin nicht.

**Offen und benannt:** Ein Seed-String trägt kein Schloss (das Delta hat kein Feld dafür). Ein geladener
Favorit kommt mit seinen Werten, aber ungesperrt. Und das Delta fasst höchstens 63 Werte — mit vier und mehr
gesperrten Modulen nach einem Shuffle kann ein kopierter Seed Werte verlieren; die Preset-Datei (13a) nicht.

**Test:** `A lock holds the whole module, whatever moves the seed` — eingesetztes Modul über alle vier Stile
mit je einem Shuffle; gesperrtes Modul nach RESET und nach Doppelklick auf den ersten Wert über vier Shuffles
und einen Stil-Wechsel. **Probe:** mit wirkungslosem `holdLocks` rot (1580 Fehlschläge, nur dieser Test).

**Klang (Auftrag: „welche weiteren Effekte könnten gut klingen, ohne bestehende Seeds zu brechen").**
Jede Änderung an Ranges, Gewichten oder Modulen ist ein Generator-Versionssprung und lässt alte Seeds anders
klingen (GOLDEN_REGEN 0). Eingebaut ist deshalb nur, was **von Hand** erreichbar ist und nie gewürfelt wird —
Optionen mit Gewicht 0 am Ende einer Liste, wie die Raten in D-134:

| Modul | Neu von Hand | Warum |
|---|---|---|
| Filter | Typ **Notch** | mit Sweep der hohle, wandernde Klang einer Phaser-Stufe; kostet nichts (LP + HP derselben Zelle) |
| Delay | **1/8T, 1/4T, 1/4D** | Triolen und die punktierte Viertel fehlten; alle kürzer als die halbe Note, für die die Leitung ausgelegt ist |
| Modulation | Rate **4/1, 8/1** | langsame Chorus-/Phaser-Fahrten über mehrere Takte |

Golden-Dateien unverändert. Delta-Format 3, weil die drei Listen länger wurden; 1 und 2 werden weiter
gelesen, jede über die Listen ihres Stands (`optionsInVersion`). Test: `Options added for the hand are never
rolled and old seeds still read` und `A notch takes the band out and keeps the rest`.

**Vorschläge, die einen Versionssprung brauchen** (nicht eingebaut; nach den Tabellen beurteilt, nicht
gehört): Bitcrush-Bits zur Mitte gewichten (6–7 Bit sind hart), RingMod seltener oder mit kleinerem Mix
(Frequenz ohne Tonbezug), Noise-Level 3–6 dB tiefer, Flanger mit mehr Feedback als Chorus/Phaser (0–30 % ist
für einen Flanger wenig), Reverb-Mix nach Typ (Hall kleiner als Room), Delay 1/16 seltener, Notch und Triolen
in die Würfel-Gewichte. Neue Module: Formant-/Vokalfilter, gestimmter Kamm/Resonator, Shimmer oder
Reverse-Reverb, Freeze/Granular, Frequency Shifter, Mehrband-Kompression vor Glue.

### D-136 · Englisch als Standard, Deutsch wählbar · ENTSCHIEDEN 2026-11-20
**Betrifft:** DESIGN.md 12.7; `src/i18n/` (neu), alle `gui/`-Dateien, Editor, `tools/PbI18nTest.cpp`, CMake.

**Auftrag des Nutzers:** Englisch ist Standard, Deutsch kommt über die Einstellung aller Faderhaus-Plugins
(`%APPDATA%\Faderhaus\settings.json`, `pluginLanguage`). Vorlage FH Kit `I18N.md`, „kopieren statt neu erfinden".

ShuffleFX hat einen eigenen Editor ohne Kit, also der Weg „ohne Kit": `PbI18n.h/.cpp` als Kopie nach
`src/i18n/`, eigenes Wörterbuch `Strings.cpp`, das Prüfwerkzeug als Kopie in `tools/` und als ctest
`translations`. Umschalter: zwei Tasten EN / DE in der Fußzeile statt des Zahnrad-Menüs — das Kit-Menü ist
ein JUCE-Popup und passt nicht ins Rack-Design; die Tasten schreiben dieselbe Datei über `setLanguage`.
Der Editor ist `pb::i18n::Listener` und liest nach einem Wechsel alles neu.

**Kompatibel bleibt**, was gespeichert ist: Seed-Strings, Preset-Dateien, Parameter-IDs, Override-Schlüssel.
Die Namen der Modulklassen im Kern („Zeit", „Ton" …) bleiben, wie sie sind, und dienen als Schlüssel.
Tests (`LanguageTests.cpp`): Standard Englisch, Deutsch nach Wahl, Dezimaltrennzeichen, Seed-String und
Preset-Datei in beiden Sprachen byte-gleich. Jeder Testfall beginnt in Englisch und schreibt keine Datei.

### D-137 · Dritter Hörtest: Anzeige des Typs, Platz eines gesperrten Moduls, Ziehen am Namen · ENTSCHIEDEN 2026-11-21
**Betrifft:** DESIGN.md 8, 10.2, 12.4; `gui/ModuleModel` (`buildUnits`), `core/Overrides.h` (`place`),
`core/OverrideRules` (`pinLocks`, `holdLocks`, `reorder`), `persist/StateChunk`, `gui/RackView`.

**Rückmeldung** (nach `e6358af`; der Test-Build im Testordner war nachweislich dieser Stand, Prüfsumme gleich):

1. „Bei einem gelockten Reverb wird beim Shufflen immer noch die Art umgestellt."
2. „Ein gelocktes Modul wandert beim Shufflen von seiner Position weg, bis es ganz oben steht."
3. „Reihenfolge per Drag & Drop — der Griff reicht nicht oder wird nicht gefunden."

**1 war ein Anzeigefehler, kein Klangfehler.** Die Zeile unter dem Modulnamen (HALL, HP 1/4T, 1/8) und die
WET-Segmente baute `buildUnits` aus dem **gewürfelten** Rezept. Unter einem Schloss spielt aber der Override:
der Hall blieb ein Hall, und das Rack schrieb ROOM darunter. Die Regler daneben lasen schon das gespielte
Rezept, deshalb fiel es zwei Runden lang nicht auf — die Tests aus D-134 und D-135 prüften, was die Engine
bekommt, und das stimmte. `buildUnits` bekommt jetzt beide Rezepte: das gewürfelte sagt, was im Rack steht und
in welcher Reihenfolge, das gespielte, was es anzeigt. Derselbe Fehler traf jede Handänderung am Typ.

**2 hatte zwei Ursachen.** Das Schloss fragte nach der Position im **vorigen** Rezept. Kam eine kürzere Kette,
wurde die Position gekappt — und beim nächsten längeren Wurf war die gekappte die „vorige". Die Position ging
also nur nach oben, nie zurück. Dazu eine von Hand gezogene Reihenfolge: sie nennt nur die Module, die es
beim Ziehen gab, alles Neue kommt dahinter, und ein gesperrtes Modul stand nach einem Shuffle sofort vorn.
Jetzt hält das Schloss seinen Platz selbst (`ModuleOverride::place`, im Projekt gespeichert), und
`pinLocks` setzt das Modul als letzten Schritt dorthin — nach dem Generator und nach der gezogenen
Reihenfolge. **Damit hat das Schloss Vorrang vor den Reihenfolge-Regeln aus DESIGN 8** (kehrt D-113 für
gesperrte Module um): der Nutzer verlangt ausdrücklich, dass ein gesperrtes Modul bleibt, wo es ist. Der
Generator selbst ist unverändert, die Golden-Dateien auch.

Ist die neue Kette kürzer als der gehaltene Platz, steht das Modul an ihrem Ende; der Platz bleibt gemerkt.
Ein Ziehen setzt den Platz aller gesperrten Module neu — sonst zöge man ein Modul an einem gesperrten vorbei
und das Schloss schöbe es zurück.

**3:** Der Griff war 14 × 44 px und fehlte im schmalen Streifen ganz (sobald ein Modul offen ist, sind die
anderen Streifen). Jetzt trägt der ganze linke Block eines Einschubs — Griff und Namensfeld — und der Name
eines Streifens. Ein Druck ohne Bewegung (unter 5 px) bleibt der Klick, der öffnet; dafür öffnet der Name
jetzt beim Loslassen statt beim Drücken. Sichtbar: greifende Hand über der Fläche, der getragene Einschub mit
Schatten und Amber-Rand, der alte Platz als leerer Schacht, Amber-Linie am Ziel. Das Ziel kommt aus den Mitten
der Einschübe statt aus einem festen Raster, das mit einem offenen Modul dazwischen nicht stimmte.

**Tests:** `A locked module stays on its place in the chain` (jedes Modul vieler Seeds, zwölf Shuffles, mit
und ohne gezogene Reihenfolge), `The rack shows what a locked module plays, not what the seed rolled`,
`A unit is carried by its name, and a click on the name still opens it` (voller Einschub, Klick, Streifen).
**Probe:** gegen das alte Verhalten rot — 2856, 453 und 4 Fehlschläge, sonst kein Test.

**Hinweis für den Hörtest:** Neben dem Test-Build „FH ShuffleFX (test)" liegt das veröffentlichte
`ShuffleFX.vst3` (0.2.2) im Faderhaus-Ordner. Es heißt in FL „FH ShuffleFX" und hat keine dieser Korrekturen.

### D-138 · Sprachwahl nur noch in der Faderhaus-App · ENTSCHIEDEN 2026-11-26
**Betrifft:** DESIGN.md 12.7; `gui/FooterBar`, `tests/LanguageTests.cpp`. Ändert D-136 im Punkt Umschalter.

**Auftrag des Nutzers:** Die Sprache aller Faderhaus-Plugins wird nur noch in der Faderhaus-App gewählt (Einstellungen →
Plugin-Sprache); jede Sprachauswahl verschwindet aus den Plugins. Das FH Kit hat sein Zahnrad schon entfernt.

Die Tasten EN / DE in der Fußzeile sind weg, mit `mouseDown`/`mouseMove` und `languageBounds`. Sonst bleibt
die Fußzeile, wie sie war; der Platz hinter dem Budget bleibt frei. Gelesen wird weiter dieselbe Datei
(`%APPDATA%\Faderhaus\settings.json`, `pluginLanguage`); der Editor ist `pb::i18n::Listener` und liest nach
einer Änderung alles neu. Das Plugin schreibt die Datei nicht mehr.

**Test:** `The panel has no language switch: the Faderhaus app chooses` klickt die ganze Fußzeile ab (alle 2 px, nach
einem Zeichnen) und verlangt, dass die Sprache Englisch bleibt und keine Datei geschrieben wird; die
Einstellungsdatei zeigt für die Dauer des Falls auf eine Wegwerfdatei. **Probe:** gegen die alte Fußzeile rot
(Sprache wurde Deutsch, Datei geschrieben, 2 Fehlschläge), mit der neuen grün.

### D-139 · Marke Faderhaus: Name, Hersteller, Bundle, Einstellungsdatei · ENTSCHIEDEN 2026-12-06
**Betrifft:** DESIGN.md Kopf und 12.7; `CMakeLists.txt`, `i18n/PbI18n.*`, `tests/LanguageTests.cpp`, Release-Assets.
Ändert D-131 und D-132.

**Auftrag des Nutzers:** Die Marke der eigenen Plugins heißt jetzt **Faderhaus**, das Präfix in der DAW **FH**.
Die früheren Einträge in dieser Datei nennen deshalb schon den neuen Namen.

- `PLUGIN_NAME` und `PRODUCT_NAME` sind `FH ShuffleFX`, `COMPANY_NAME` ist `Faderhaus`. Damit heißen auch Bundle
  und Standalone `FH ShuffleFX.vst3` / `FH ShuffleFX.exe`, die Release-Assets `FHShuffleFX.vst3.zip` und
  `FHShuffleFX-Standalone.zip`. Die Codes `Mipe`/`Shfx` bleiben, gespeicherte Projekte finden das Plugin weiter.
- Die gemeinsame Sprachdatei ist `%APPDATA%\Faderhaus\settings.json`. Gibt es sie noch nicht, liest das Plugin die
  Datei des alten Markenordners, damit die gewählte Sprache mitkommt (Baustein `PbI18n` neu aus dem Kit kopiert).
- Der Editor zeichnet kein Markenkürzel; an der Oberfläche ändert sich nichts.

**Test:** `The setting is the one all Faderhaus plugins share` verlangt den Faderhaus-Ordner, außer es liegt nur
die alte Datei vor. **Probe:** nicht ausgeführt. Auf dem Bau-Rechner gibt es nur die alte Datei; dann liefern
alter und neuer Baustein denselben Pfad, die Probe wäre grün. Der Fall „neue Datei vorhanden“ ist dort nicht prüfbar.

### D-140 · Seeds und Favoriten tragen das Schloss · ENTSCHIEDEN 2026-12-06
**Betrifft:** DESIGN.md 10.2, 12.5, 13; `core/OverrideRules` (`forSeedLoad`), `persist/Favorites` (`chain`),
Prozessor (`setSeedText`, `saveFavorite`, `loadFavorite`), `gui/SeedMenu`, Editor. Schließt den in D-135 offen
benannten Punkt.

**Auftrag des Nutzers:** Wer Teile sperrt und dann einen Seed oder Favoriten lädt bzw. speichert, verlor die
Sperre, oder sie wurde nicht mitgespeichert. D-135 hatte das benannt: „Ein Seed-String trägt kein Schloss
(das Delta hat kein Feld dafür). Ein geladener Favorit kommt mit seinen Werten, aber ungesperrt."

**Ursache.** `setSeedText` ersetzte alle Overrides durch die des eingefügten Strings. Ein Seed-String trägt nach
D-117 kein Schloss, also war jedes Schloss danach weg, und das gesperrte Modul spielte, was der neue Seed
würfelt. Ein Favorit war nur ein Seed-String und lief denselben Weg.

**Entscheidung, zwei Regeln:**

1. **Ein Seed lässt gesperrte Teile in Ruhe**, genau wie ein Shuffle (10.2). Beim Laden eines Seed-Strings,
   ob eingetippt, eingefügt oder aus dem Verlauf, behält jedes gesperrte, hinzugefügte oder entfernte Modul
   seinen Override samt Werten und Platz (`overrides::forSeedLoad`, das `forShuffle` benutzt); eine gezogene
   Reihenfolge bleibt, wenn der String keine eigene mitbringt. Alles andere kommt aus dem String, auch wenn er
   für ein gesperrtes Modul eigene Werte nennt: das Schloss gewinnt. Ohne Schloss lädt der String wie bisher.
   **D-117 bleibt:** das Delta-Format ändert sich nicht, ein Seed-String trägt weiterhin kein Schloss.
2. **Ein Favorit speichert die Kette mit ihren Sperren und stellt sie beim Laden wieder her.** Neben dem
   Seed-String steht in `favorites.json` das Feld `chain`: dasselbe Dokument wie der Projekt-State (Seed, Locks,
   Änderungen, Reihenfolge, 13). Ein solcher Favorit lädt genau den gespeicherten Stand, mit seinen Schlössern
   und ohne die des Moments davor — ein Favorit ist ein gespeicherter Arbeitsstand, kein Seed. Favoriten ohne
   `chain` (ältere Einträge, der Stern an einer Verlaufszeile) laden ihren Seed-String und folgen Regel 1.
   Nebenbei hält der Favorit damit Werte, die das Delta ab 64 Einträgen verlieren konnte (D-135).

**Kompatibel:** ältere `favorites.json` lesen sich unverändert; ältere Plugin-Versionen ignorieren das
unbekannte Feld `chain` und laden den Seed-String. Golden-Dateien, Seed- und Delta-Format unverändert.

**Tests:** `Loading a seed leaves what is locked alone` (gesperrte, hinzugefügte und entfernte Module vieler
Seeds, ein glatter Seed und ein Seed mit eigener Änderung am gesperrten Modul), `Without a lock, loading a seed
plays exactly that seed`, `A favourite brings its locks back` (über die Datei, in einer anderen Kette geladen,
danach ein Shuffle), `A favourite keeps the chain with its locks, and older rows still read`.
**Probe:** mit `forSeedLoad`, das nur den geladenen String zurückgibt (das alte Verhalten), wird `Loading a seed
leaves what is locked alone` rot (bricht am ersten `REQUIRE` ab: Schloss weg), sonst kein Test. Mit einer
Favoriten-Datei ohne `chain` werden die beiden Favoriten-Tests rot. Die Kette des Favoriten ist das Projekt-
Dokument und rundet wie dieses auf sechs Nachkommastellen; der Vergleich prüft deshalb auf 1e-6 relativ.
Ganze Suite grün (`ctest`, 334 Tests).

### D-141 · Farb-Ebene: 24 färbende Effekte, Colour pro Modus, Generator-Version 6 · ENTSCHIEDEN 2026-12-09
**Betrifft:** DESIGN.md 4.1, 5.3 (neu), 12.4a (neu); `core/Colour`, `core/Variety`, `dsp/colour/ColourStage`,
`ModuleChain` (Aufruf vor Glue), `ShuffleEngine`, Prozessor (Version, Colour-Parameter, Shuffle), `StateChunk`
(`colourLock`), `gui/ColourBar`, Layout (Fenster 718 hoch), `Strings.cpp`.

**Auftrag des Nutzers:** Mehr Farbe und Abwechslung: Effekte, die den Klang grundsätzlich ändern (Spektral-
Freeze, Granular, Formant, Resonator in der Tonart, Ring/Shift, Crush mit Aliasing, Folder, Bandleiern,
Radio/Telefon, Chop, Oktaver, Exciter, Sub, Multiband, Ensemble, Shimmer, Gated Reverb, Vocoder, Pumpen,
Jet). Wie stark und wie bunt, soll der Modus bestimmen, ausdrücklich und von Hand übersteuerbar. Jeder Shuffle
soll anders klingen, Beinahe-Dubletten der letzten Ergebnisse verworfen, pegelsicher. Seeds, Locks, Favoriten,
Presets und Parameter-IDs bleiben; **alte Projekte klingen gleich**.

**Optionen:**
1. *Zwölf neue Module im `ModuleId`-Enum.* Volle Bürger (Panel, Lock pro Modul, Hinzufügen). Aber: das Delta hat
   4 Bit Modul-ID (Platz für vier weitere), Glue steht auf Index 11 in Rezepten, Golden-Dateien und Presets, der
   Generator müsste versioniert neu gebaut und im Python-Spiegel nachgezogen werden, und jede Ordnungs-,
   Klassen- und Kontrastregel bekäme neue Fälle. Wochen, und jedes released Rezept wäre in Gefahr.
2. *Neue Varianten in den bestehenden Modulen.* Gewichte wären versionsabhängig, Parametertabellen auch —
   derselbe Eingriff in den freigegebenen Vertrag, nur verteilt.
3. *Eine eigene Farb-Ebene neben dem Modul-Rezept* (gewählt). Eigener Generator mit eigenen Sub-Seeds (`"colour"`),
   eigene Stufe direkt vor Glue, nur ab Generator-Version 6. Das Modul-Rezept jedes Seeds bleibt bytegleich.

**Entscheidung: Option 3.**
- **Version 6.** `currentGeneratorVersion` 5 → 6. Der Seed behält seine Version durch Änderungen, Modus-Wechsel,
  Undo und das Laden; nur SHUFFLE springt auf die aktuelle. Ein „V5-"-Seed, ein Projekt aus 0.3.0, jeder ältere
  Favorit und jeder Verlaufseintrag hat **keine** Farb-Ebene. Vorher schrieb der Prozessor jeden geladenen Seed
  mit der aktuellen Version zurück; das hätte ein 0.3.0-Projekt beim Laden still auf V6 gehoben, und ist
  behoben (`seedVersion`). Das Delta schreibt die Version des Rezepts statt der aktuellen.
- **Modus → Farbe** (DESIGN 5.3): Subtle 0.30 / 2 Effekte / schmale Intensität / wenig Modulation; Rhythmic 0.55
  / 3 / Raster-Effekte, schnelle Raten; Dirty 0.75 / 3 / Verzerrung und Lo-Fi; Chaos 1.00 / 4 / alles, auch die
  Reihenfolge gewürfelt. Ein Effekt pro Familie (zwölf Familien, wie die Klassen in 7.3).
- **Colour** ist ein Host-Parameter (`colour`, neu) mit `colourAuto` (neu, Default an: folgt dem Modus) und
  `colourKey` (neu: Seed oder C..B). Wie Amount gehört Colour nicht in den Seed: es ist ein Performance-Regler
  (4.5), und der Seed legt fest, was bei jedem Colour-Wert spielt. Bestehende Parameter-IDs und -Reihenfolge
  unverändert; die drei neuen sind angehängt.
- **Lock der Ebene** in `ChainState::colourLock` (Seed-String der gehaltenen Ebene). Hält über Shuffle, Modus und
  geladene Seeds; Favoriten mit `chain` tragen es mit (D-140). Im Chunk nur geschrieben, wenn gesetzt — ein
  Chunk ohne Lock ist bytegleich zu 0.3.0. Der Seed-String trägt es nicht (D-117 bleibt).
- **Beinahe-Dubletten** (`core/Variety`): ein Fingerabdruck aus aktiven Modulen mit Typ und den Farb-Effekten mit
  Familie; Jaccard-Abstand. SHUFFLE geht den deterministischen Weg von `nextForShuffle` weiter, bis ein Kandidat
  ≥ 0.5 von jedem der letzten 8 Ergebnisse entfernt ist (höchstens 16 Kandidaten, sonst der entfernteste). Was
  ein Seed bedeutet, ändert sich dadurch nicht, nur welcher als nächster kommt.
- **Pegelsicher**: Abgleich pro Slot (−12/+6 dB, 1.5 s), weiche Decke ≤ 1.0 auf dem nassen Signal, danach
  Glue-Autogain und Limiter wie immer.

**Golden-Dateien**: `recipes_v1.json` und `hashes_v1.json` ändern **nur** das Versionsfeld bzw. die Präfixe der
Seed-Strings — der Modul-Generator ist unberührt (GOLDEN_REGEN 4, Prüfung dort). Der Python-Spiegel kennt die
Version; die Farb-Ebene hat **noch keinen** Python-Spiegel. Das ist offen und benannt: ihre Absicherung sind
derzeit die C++-Tests (Determinismus, Blockgrößen-Unabhängigkeit, Familienregel).

**Offen (Hörtest):** die Modus-Profile und die Gewichte der 24 Effekte sind nach Gefühl gesetzt und stehen zum
Gegenhören an, wie D-05 für die Module. Der Kandidat aus D-127 (Shaper-Rate auf Drive) gilt sinngemäß für Pump.

**Nachtrag 2026-12-09 (Klarstellung des Nutzers):** Es gibt keine Projekte mit FH ShuffleFX, Rückwärts-
kompatibilität ist nicht nötig. Folge: die Farb-Ebene gilt für **jeden** Seed (`firstColourGeneratorVersion`
= 1, die Konstante bleibt als einzige Stelle für eine spätere Grenze); der Test „alter State lädt identisch"
entfällt und wird durch einen Rundlauf-Test des Chunks ersetzt. Die Versionsführung des Seeds (`seedVersion`)
bleibt, weil sie richtig ist und nichts kostet. Plugin-Code `Shfx` bleibt, damit FL dasselbe Plugin erkennt.
Ein tieferer Umbau (Modul-Pool und Modi direkt neu fassen, etwa D-126 umsetzen) ist damit erlaubt, aber nicht
Teil dieses Schritts.

### D-142 · Farb-Effekte als normale Module; Entfernen nur für dieses Ergebnis; Lock ohne Neuwürfeln · ENTSCHIEDEN 2026-12-09
**Betrifft:** DESIGN.md 4.1, 5.3, 7.2, 8, 10.2, 12.4a (entfällt); `Recipe.h` (vier Module, Klasse Farbe),
`RecipeGenerator` (Gewichte, Farb-Profil, Ordnung), `OverrideRules` (`afterShuffle`, `forSeedLoad`, `remove`),
`core/Colour` (nur noch Effekt-Tabelle und Profile), `dsp/colour/ColourModule` (neu), `ColourStage` (nur noch der
Effekt-Prozessor), `ShuffleEngine`, Prozessor (Colour-Parameter und Farb-Lock entfernt), GUI (ColourBar entfernt,
Fenster wieder 626 hoch), Variety, Tests.

**Rückmeldung des Nutzers (wörtlich):** „bei shuffle fx sollte am besten wenn man ein modul entfernt das nur für
diesen seed kurz entfernt sein und nicht für den nächsten wenn man wieder shufflet. wenn man ein feature locked
kann man immer noch selber die position davon verschieben und auch noch selber bearbeiten aber es wird nicht neu
geshufflet beim nächsten shuffle. und die color sachen müssen auch mit in die normale chain und auch bearbeitbar
werden wie der rest auch schon."

**Entscheidung:**
1. **Entfernen gilt nur für das aktuelle Ergebnis.** `afterShuffle` (und damit `forShuffle`, `forSeedLoad`)
   lässt `removed` fallen; innerhalb desselben Seeds hält es weiter (Re-Roll, Sperren, Bearbeiten anderer Module).
   `remove` nimmt ein Schloss auf dem Modul mit. Hebt die Zeile „bleibt draußen, implizit gelockt" aus 10.2 auf.
2. **Lock = nicht neu würfeln, Platz und Werte vom Nutzer.** War schon fast so (D-135, D-137): `pinLocks` setzt
   gesperrte Module nach allen Regeln auf ihren Platz, Ziehen schreibt den Platz, Bearbeiten den Wert. Neu:
   die **gezogene Reihenfolge verfällt beim Shuffle** (hebt D-116 auf) — Shuffle ordnet die ungesperrten Module
   neu, gesperrte bleiben, wo der Nutzer sie hingezogen hat.
3. **Farb-Effekte sind Module.** Vier statt zwölf oder 24: das Delta hat 4 Bit Modul-ID (16 Werte), 11 + 4 + Glue
   = 16 passt genau, und ein Type-Wähler pro Gruppe ist dasselbe Muster wie Distortion. Gruppen nach Klangrolle
   (Grain, Tone, Lo-Fi, Motion, DESIGN 5.3); höchstens ein Effekt pro Gruppe gleichzeitig. Die Modus-Logik bleibt
   als Gewichtung: Modul-Gewichte, Typ-Gewichte aus `colourFxInfo`, Stärke-/Mix-/Kurven-Profil. Die Profil-Bereiche
   sind die der Ebene beim Colour-Default des Modus (0.35 + 0.65 · Colour), damit ein Modus ungefähr so stark färbt
   wie vorher.
4. **Entfallen:** Farb-Ebene, Host-Parameter `colour`, `colourAuto`, `colourKey`, Farb-Lock im Chunk, Preset-Felder,
   die COLOUR-Einheit. Die Tonart ist jetzt der Parameter Key/Scale jedes Farb-Moduls (ein Wurf pro Seed).
   Alte Projekte müssen nicht laden (Nutzer, D-141 Nachtrag); Plugin-Code `Shfx` bleibt.
5. **Version 7.** Jedes Rezept ändert sich (vier Module mehr im Pool, Glue auf Index 15); Golden-Dateien neu.
   Der Python-Spiegel kennt die Farb-Module **nicht** — offen, wie schon die Ebene.

**Undo/Redo und Projekt:** nichts Neues nötig — ein Undo-Schritt ist der ganze `ChainState` (Seed + Overrides),
und die Overrides der Farb-Module sind gewöhnliche Modul-Overrides (Schlüssel `grain`, `tone`, `lofi`, `motion`).

**Offen (Hörtest):** Gewichte der Farb-Module pro Modus und die Profile.


### D-143 · Jeder Shuffle eine gute, farbige Kette: Archetypen, Sweet Spots, Klangprüfung · ENTSCHIEDEN 2026-12-10

**Anlass (Nutzer):** "shuffle fx brauch jeweils mehr colorful chains momentan wenn man was shufflet ist die
warscheinlichkeit sehr hoch das es nicht gut klingt aber es soll immer ein schönes colorful randomized ergebnis
geben mit guten effekten und einer schönen effekt chain"

**Messung vorher** (Version 7, 1000 Shuffles je Modus über die Probe unten, ohne Neuwürfeln): Subtle 67.6 %,
Rhythmic 53.5 %, Dirty 58.8 % bestanden (Chaos nicht zu Ende gemessen). Häufigste Gründe: Pegel bleibt mehr als
3 dB unter dem Eingang (Gate- und Farb-Stapel, die das Autogain mit +6 dB nicht zurückholen darf, D-18), Tiefpass
nimmt die Höhen, Nachklang, der nicht abklingt.

**Entscheidung:**
1. **Ketten-Archetypen** statt freier Auswahl (DESIGN 7.2): sechs Ketten-Ideen je Modus, Plätze in musikalischer
   Reihenfolge, Modus-Gewichte wählen pro Platz. Jede Idee hat Farbe und endet in Raum/Zeit; höchstens ein
   harter Verzerrer pro Idee, höchstens zwei Farb-Module pro Kette (gesperrte/hinzugefügte zählen nicht).
   Chaos hat meist vier statt fünf Plätze.
2. **Reihenfolge nach Stufen** (DESIGN 8): Gate/Time/Grain/Pitch, dann Dreck, dann Filter/Tone/Noise, dann
   Bewegung, Delay/Reverb zuletzt; der Shuffle mischt nur innerhalb einer Stufe. Chaos darf ein Nachbarpaar
   tauschen, nie den Raum am Ende. Die Vorrangregeln aus 8 gelten danach wie bisher; gesperrte Module behalten
   ihren Platz.
3. **Sweet Spots** (`applySweetSpots`): Gate-Tiefe, -Mix und -Duty, Tiefpass-Untergrenze, Hochpass-Obergrenze,
   Resonanz, Reverb-Decay, Delay-Feedback je Modus enger; Grain-Mix ×0.65, Motion Gated/Pump-Mix ×0.75, in Chaos
   jeder Modul-Mix ×0.8; nach einem Gate kein Gated/Pump (außer Chaos); Farb-Profile von Rhythmic, Dirty und
   Chaos etwas zurückgenommen. Die Bereiche selbst bleiben: von Hand ist jeder Wert erreichbar.
4. **Klangprüfung nach jedem SHUFFLE** (`dsp/QualityCheck`): jeder neue Kandidat wird offline über eine interne
   Probe gerendert (2 Takte Drums + Akkorde bei 120 BPM, dann 1.5 s Stille, 22.05 kHz) und gegen die trockene
   Probe gemessen. Durchgefallen ist: nicht endlich; Clipping; Pegel (K-gewichtet wie das Autogain, nach dem
   Einschwingen) mehr als ±3 dB vom Eingang; zweiter Takt > 6 dB lauter als der erste (Rückkopplung); Nachklang
   nach 1 s über −15 dB oder über −32 dB und dabei kaum abklingend (< 6 dB von 0.25 s bis 1 s, Dauerton);
   Bass-Anteil > 12 dB weniger; Höhen-Anteil > 15 dB weniger; 2–6 kHz-Anteil > 9 dB mehr (Härte); Bass > 9 dB mehr.
   Fällt ein Kandidat durch, kommt der nächste auf demselben deterministischen Weg; bis zu 12 Renders, je 4
   parallel; danach gewinnt der beste. Gesperrte Module sind in jedem Kandidaten unverändert drin.
5. **Pegel:** Das Autogain (Glue) bleibt wie in D-18 (+6/−9 dB); die Prüfung sorgt dafür, dass gewählte Ketten
   innerhalb dessen liegen, was es angleichen darf. Lauter kann damit nicht "besser" wirken.
6. **Version 8**, Golden-Dateien neu. Der Python-Spiegel kennt Archetypen, Sweet Spots und Farb-Module nicht.

   Findet sich unter den neuen Kandidaten keiner, der besteht, werden auch die ähnlicheren angehört (die
   entferntesten zuerst): eine gute, etwas ähnliche Kette schlägt eine neue, die nicht klingt.
   Jede Prüfung baut eine **frische Engine**: mit `prepare` auf der alten überlebte Zustand, dieselbe Kette maß
   einmal 0.0 und beim nächsten Mal 0.1 dB über der Schwelle (Test "same report for the same recipe").

**Messung nachher** (Version 8, 1000 Shuffles je Modus, `ShuffleFX_tests "[.quality-stats]"`):

| Modus | ohne Neuwürfeln | nach der Prüfung |
|---|---|---|
| Subtle | 96.0 % | 100 % |
| Rhythmic | 82.6 % | 100 % |
| Dirty | 90.6 % | 100 % |
| Chaos | 78.6 % | 100 % |

Chaos bleibt knapp unter 80 %: die übrigen Fehlschläge sind 4–5 dB zu leise nach dem Autogain (D-18 lässt
+6 dB) und Grain-Scatter, das nach dem Ende weiter Körner aus dem Puffer spielt (Nachklang ohne Abklingen).
Hörbeispiele: `[.examples]` mit `SHUFFLEFX_EXAMPLES_DIR` (10 je Modus + trockene Probe, 22.05 kHz).

**Kosten:** ein Render 120–160 ms (Release, ein Kern); ein Shuffle wartet typischerweise einen Stapel von vier
parallelen Renders.

**Offen:** Hörtest der Archetypen und Sweet Spots; der Python-Spiegel (seit D-142); Zustand, der in der
Engine ein `prepare` überlebt (nur gefunden, nicht gesucht).

### D-144 · Entfernen lässt einen freien Platz; Zurückholen sperrt nicht · ENTSCHIEDEN 2026-12-22

**Anlass (Nutzer):** "wenn man ein modul entfernt steht dort restore was ok ist aber der plus button um andere
module hinzuzufügen verschwindet einfach. wenn man etwas restored sind diese ge auto locked was gefixt werden muss"

**Ursachen:** (1) Die Rack-Grenze von fünf zählte entfernte Module mit. (2) Der Generator schloss ein entferntes
Modul von der Auswahl aus, und sein Archetyp-Platz zog sofort einen Ersatz: die Kette blieb gleich lang, der
Platz war wieder belegt. (3) ZURÜCKHOLEN rief `overrides::add`, und Hinzufügen ist ein implizites Lock.

**Entscheidung:**
1. Entfernte Module zählen nicht zur Rack-Grenze und gelten im Menü nicht als "in Kette".
2. Ein entferntes Modul wird **nach** der Auswahl herausgenommen. Sein Platz bleibt leer, die Auswahl der anderen
   ändert sich nicht (vgl. D-134 für das Hinzufügen). Seeds ohne Entfernung sind unberührt, die Golden-Dateien
   und die Generator-Version bleiben. **Folge:** ein mit 0.4.0 gespeichertes Projekt, in dem ein Modul entfernt
   ist, verliert den damals nachgezogenen Ersatz.
3. `overrides::restore` nimmt die Entfernung zurück, ohne Lock. Würde der Seed das Modul allein nicht ziehen (von
   Hand hinzugefügt oder durch ein Lock gehalten), trägt es `restored`: es ist da, und der nächste Shuffle lässt
   es los. Im Seed-String steht es als hinzugefügt, weil das Format dafür nur ein Bit hat.
4. Zurückholen geht auch bei voller Kette; das Rack zeigt dann Streifen (12.4). Reicht der Platz nicht für alle
   entfernten Einschübe, werden die letzten nicht gezeigt; im Menü sind sie weiter wählbar.

### D-145 · Slot Machine: eine Walze pro Modul, 1 bis 8, und die neue Oberfläche · ENTSCHIEDEN 2026-12-22

**Anlass (Nutzer):** "ich möchte das das komplette desing aussieht wie bei einer slot maschine im 3d look"; bis
zu acht Module; "das erst dann auch für diese gespinnt wird das heißt am besten sieht man gelichzeitig immer nur
soviele module wie man hat"; Hebel rechts als langer Spin, Shuffle-Taste als INSTANT; an den Rändern Bilder "wie
bei casino maschinen". Freigegeben ist die rote Variante des Entwurfs.

**Entscheidung, Kern (Generator-Version 9, Delta-Format 4):**
1. **Ein Seed zieht 1 bis 8 Module, gleich verteilt** (`RecipeGenerator::reelCountOf`). Die Anzahl wird genau
   eingehalten. Sie ersetzt Zielanzahl (D-49) und Budget (D-05); `limitsFor` ist entfallen.
2. **SHUFFLE behält die Anzahl.** Es prüft nur Seeds, die so viele Module ziehen, wie Walzen stehen. So bleibt ein
   Seed eine vollständige Beschreibung, und ein Spin verliert oder gewinnt keine Walze.
3. **Hinzugefügt ist nicht gesperrt.** Ein eingesetztes oder zurückgeholtes Modul steht als letzte Walze vor
   Glue und dreht beim nächsten Spin mit. `restored` ist in `added` aufgegangen. Das hebt D-134 (implizites Lock) auf.
4. **Loslassen ändert nichts am Klang.** Ein losgelassenes Modul spielt bis zum nächsten Spin weiter (`released`).
5. **Der Stil gilt für den nächsten Spin** (`ChainState::nextMode`), nicht mehr für die Kette, die steht.
6. **Lange Ketten werden trockener gemischt:** ab dem fünften Modul sinkt jeder gewürfelte Mix, bis 0,65 bei acht
   (`applyCrowding`). Ein Handgriff am Regler erreicht weiter alles.
7. **Delta-Format 4:** Platz für acht Walzen mit allen Werten; Format 3 schnitt nach 63 Werten still ab. Welche
   Module dazu- oder wegkommen, liest der Encoder aus der Kette statt aus den Markierungen. Alte Formate werden gelesen.
8. **RANDOM** im Menü zieht nach den Gewichten des Stils (`suggestModule`), gehasht wie alles andere.

**Entscheidung, Oberfläche (ersetzt D-133):** siehe DESIGN 12. Vorgerenderte 3D-Bilder statt gezeichneter
Platten; Blatt 1414 x 820, das Fenster skaliert es als Ganzes. Die Bilder werden je Bildschirmskala einmal
heruntergemittelt, weil der Renderer beim Verkleinern Pixel auslässt. Archivo entfällt, DSEG14 (OFL) kommt für
die Ziffern dazu. Links und rechts der Walzen füllen Leuchttafeln mit den Modul-Symbolen der Walzen den Platz, bis fünf Walzen (zuerst Casinobilder; der
Nutzer: "sollten vlt auch die aus der slot mashine sein").

**Nachtrag 2026-12-23, INSTANT ist ein Schalter.** Der Nutzer: "wenn man instant shuffle drückt soll das einfach nur
aktiv sein nicht selber der button sein der button bleibt der hebel." Die Taste löst nichts mehr aus und heißt nie
mehr STOP; sie sagt, ob der Hebel kurz oder lang dreht (DESIGN 12.2). Der Zustand steht als `instantSpin` im
Projekt-Chunk und fehlt im Vergleich von `ChainState`, damit Undo ihn nicht anfasst.

**Nachtrag 2026-12-23, der Hebel löst sofort aus.** Der Nutzer: "wenn ich den hebel schnell drücke dann soll auch der
shuffle sofort da sein". Ein Klick wartete bisher, bis der Hebel unten war (0,3 s), ein leicht verrutschter Klick tat
nichts, und während eines Spins war der Hebel tot. Jetzt gilt DESIGN 12.2.
Offen: `shuffle()` selbst rechnet auf dem PC des Nutzers 340 bis 480 ms (fünf Walzen, zwölf Läufe), wegen der Klangprüfung
(D-143), und so lange steht das Bild. Gelöst mit D-146.
Dabei gefunden: die Bewegungsunschärfe der Walzen maß immer ab dem Start des Spins statt ab dem letzten Bild.

**Gemessen:** Klangprüfung, alle Stile, 1 bis 8 Module, je fünf Läufe: nach der Prüfung besteht jeder Shuffle, im
Mittel vier Renderings pro Shuffle. Ohne Prüfung bestehen bei 6 bis 8 Modulen 20 bis 100 % sofort.

**Folgen:** Seeds vor Version 9 rendern nach den neuen Regeln (D-74, D-141). `check_golden.py` ist seit D-142
nicht nachgezogen und bleibt rot; die C++-Golden-Dateien sind neu erzeugt.

**Tests:** `ReelCountTests.cpp`, `MachineGuiTests.cpp` (ersetzt `RackGuiTests.cpp`), dazu angepasste Fälle.
Bilder für `docs/screenshots` erzeugt das Ziel `ShuffleFX_screenshots`.

### D-146 · Der nächste Shuffle wird vorausgerechnet · ENTSCHIEDEN 2026-12-23

**Anlass (Nutzer):** "wenn ich den hebel schnell drücke dann soll auch der shuffle sofort da sein". Nach D-145 wartete
ein Klick noch auf die Klangprüfung (D-143), auf dem Message-Thread.

**Entscheidung:**
1. **`NextShuffle` rechnet `pickShuffle` auf einem eigenen Thread.** Das geht, weil die Auswahl eine reine Funktion ihrer
   Frage ist: Seed mit Stil, zuletzt Gehörtes, was der Shuffle behält, stehendes Rezept. Die Antwort zählt nur, solange
   die Frage exakt dieselbe ist. Ergebnis und Prüfung sind bitgleich, nur der Zeitpunkt ist ein anderer.
2. **Vorbereitet wird nur bei offenem Editor,** leise (ein Thread, niedrige Priorität, ein Kandidat nach dem anderen),
   wenn 300 ms Ruhe war; nach einem Shuffle sofort. AMOUNT und Griffe an freien Walzen ändern die Frage nicht.
3. **Ist beim Klick nichts bereit, drehen die Walzen trotzdem los** (`SlotMachine::spinBlind`), gerechnet wird mit normaler
   Priorität auf bis zu vier Threads. Kommt die Antwort, übernimmt der geplante Spin die Trommeln, wo sie sind.
4. **Klicks, bevor der Shuffle da ist, sind ein Shuffle.** Ein Wechsel von Stil oder HOLD zählt noch für ihn; Seed laden,
   Undo und Projekt laden verwerfen ihn, der Editor beim Schließen auch.
5. **Vorbereitet ist nicht gespielt:** weder Verlauf noch Undo noch Variantenliste erfahren davon.
6. **Tests und Werkzeuge bekommen eigene Dateien** für Verlauf und Favoriten (zweiter Konstruktor). Das Bildwerkzeug
   schrieb bisher in den Verlauf des Nutzers.

**Verworfen:** nur asynchron rechnen, ohne Vorbereitung. Die Walzen drehten sofort, der Klang käme weiter zu spät.

**Gemessen** (PC des Nutzers, fünf Walzen, zwölf Läufe, ein Lauf des Tests `[.shuffle-timing]`): Klick vorbereitet 2 bis 5 ms bis
zum neuen Klang; unvorbereitet kehrt der Klick in unter 0,1 ms zurück, der Klang kommt nach 150 bis 410 ms. Eine
Vorbereitung kostet einen Kern 0,1 bis 0,6 s Rechenzeit.

**Tests:** `NextShuffleTests.cpp`, `tests/plugin/ShuffleTests.cpp` (neues Ziel `ShuffleFX_plugin_tests`, mit echtem Prozessor
und Editor), dazu die blinden Walzen in `MachineGuiTests.cpp`.

### D-147 · Ein Shuffle verwandelt den Klang: Stärke-Fenster und Mindestveränderung · ENTSCHIEDEN 2026-12-25

**Anlass (Nutzer):** die Effekte sollen "den sound besonders stark" verändern: rhythmisch, zerhackt, deutlich hörbar.

**Ursache:** die Sweet Spots und Abschläge aus D-143 und D-145 hielten jede Kette sicher und damit leise: Grain-Mix
mal 0,65, in Chaos jeder Mix mal 0,8, Distortion höchstens 55 % und Pitch höchstens 60 % nass, 30 % aller Pitch-Module
ohne Verschiebung, Time nur am Taktende und oft nur jeden zweiten oder vierten Takt.

**Maß:** `changeDb` in der Klangprüfung (DESIGN 7.2a). Die unberührte Probe misst 0,65.

**Entscheidung (Generator-Version 10):** DESIGN 7.2a. Subtle bleibt der milde Modus, ist aber auch hörbarer.
Welche Modi stärker werden sollen, hat der Nutzer offengelassen; diese Lesart steht zum Hörtest.

**Gemessen** (Median von `changeDb`, geprüfte Shuffles, vorher 24 und nachher 14 je Feld):

| Module | Subtle | Rhythmic | Dirty | Chaos |
|---|---|---|---|---|
| 1 | 2,6 → 4,7 | 3,7 → 6,3 | 2,8 → 7,4 | 3,1 → 8,8 |
| 4 | 6,6 → 7,1 | 6,4 → 10,3 | 7,2 → 11,1 | 8,2 → 12,3 |
| 8 | 8,2 → 8,0 | 7,9 → 10,7 | 9,1 → 12,6 | 8,4 → 11,9 |

Alle 448 Shuffles bestanden die Klangprüfung (Pegel, Clipping, Rückkopplung, Nachklang, Bass, Höhen, Härte).
Im Mittel 4 bis 8 statt 4 bis 4,5 Renderings pro Shuffle.

**Ranges** sind nur nach oben erweitert und nur bei Prozentwerten. Deren Editier-Bereich ist ohnehin 0 bis 100 %,
Delta-Format und gespeicherte Handwerte bedeuten also dasselbe wie vorher.

**Folgen:** Seeds älterer Versionen klingen nach den neuen Regeln, also stärker (D-74). Der Seed-Text ist mit
"V10-" ein Zeichen länger.

**Verworfen:** nur die Obergrenzen anheben (die schwachen Würfe blieben); das Autogain weiter als +6 dB heben (holt bei
langen, stark schneidenden Ketten das Rauschen mit hoch).
