# SHUFFLE//FX — Design-Dokument

Version 2.3 · Stand: 2026-09-14 · Status: verbindliche Grundlage für die Umsetzung

Änderungen gegenüber 1.0 stammen aus den Entscheidungen D-01 bis D-46 in `docs/DECISIONS.md` und sind im
Text mit „(D-xx)" markiert.

Dieses Dokument beschreibt das Plugin vollständig: Zweck, Architektur, Seed-System, Module, Generator-Regeln,
Zustand, GUI und Tests. Alles, was hier steht, ist Ergebnis der Designphase und gilt als entschieden.
Offene Punkte sind explizit als solche markiert. Änderungen an diesem Dokument gehen vor Änderungen am Code.

---

## 1. Ziel

Ein VST3-Effekt für FL Studio (macOS, privat genutzt), der auf Knopfdruck einen **Seed** erzeugt und daraus
eine **musikalisch brauchbare, maßvolle Effektkette** ableitet — Time-Effekte im Stil von Gross Beat,
taktsynchrone Shaper im Stil von ShaperBox, dazu Delay, Reverb, Filter, Distortion, Noise usw.

Kernversprechen:

1. **Gleicher Seed = gleicher Klang.** Immer, überall, auch beim Offline-Export.
2. **Nie over the top.** Ein hartes Limit an aktiven Modulen, Budget, enge Wertebereiche, Ausschlussregeln.
3. **Alles editierbar.** Jedes Modul kann angeklickt, verändert, gesperrt, entfernt oder hinzugefügt werden.
   Änderungen liegen als Overrides über dem Seed; der Seed selbst bleibt unangetastet.
4. **Teilbar.** Ein Seed ist ein kurzer String. Eine editierte Version ist ein etwas längerer String.

---

## 2. Technik-Stack

| Bereich | Entscheidung |
|---|---|
| Framework | JUCE 8.x (GPL, privat OK) |
| Build | CMake ≥ 3.22, C++20 |
| Format | VST3, Standalone-App für Debugging. **Kein AU** — die DAW lädt VST3, und ein zweites Format wäre ein zweiter Prüflauf, der nichts fängt (D-79) |
| Plattform | **macOS** als Ziel. Entwickelt, gebaut, getestet und gehört auf derselben Maschine (D-01, aufgelöst 2026-09-12). Windows bleibt später möglich, ist aber keine Abnahmebedingung; was dafür nachzuholen wäre, steht in D-09 und D-79 |
| Host-Ziel | FL Studio für macOS |
| Tests | Catch2 v3 via FetchContent (gepinnt), eigenes Konsolen-Target in `ctest`; `pluginval` als Binary aus GitHub-Release (D-29.8) |
| Name | Plugin-Name in der DAW `FH ShuffleFX` (D-132, D-139; seit 0.3.0 auch Produkt-/Bundle-Name: `FH ShuffleFX.vst3`, `FH ShuffleFX.exe`), Hersteller `Faderhaus` (D-131, D-139, vorher `Private`), Manufacturer-Code `Mipe`, Plugin-Code `Shfx` (D-29.10) |

Keine externen DSP-Bibliotheken außer `juce::dsp`. Alle Module werden selbst geschrieben, mit den unter
Abschnitt 6 genannten Referenzen als Grundlage. Grund: volle Kontrolle über Determinismus und Latenz.

---

## 3. Architektur

```
PluginProcessor                 Audio-Thread, RT-safe
 ├─ ChainState                  aktueller Zustand (Seed, Overrides). Amount, Mix, In/Out, Width
 │                              stehen hier **nicht**: sie sind Host-Parameter (4.5, D-80)
 ├─ RecipeGenerator             Seed → Recipe (reine Logik, keine Audio-Abhängigkeit, testbar)
 ├─ ModuleChain                 Array von Modulen in aktueller Reihenfolge
 │    └─ IEffectModule          Interface: prepare / process / reset / setParams / getLatency
 ├─ TailManager                 Crossfade alt/neu beim Shuffle (doppelte Raum-Instanzen)
 ├─ Analyzer                    3 Bänder + Envelope-Follower → lock-free → GUI (D-103)
 └─ Clock                       BPM, PPQ, Transport, Bar-Clock, Fallback-Clock

PluginEditor                    GUI-Thread
 ├─ StageView                   Szene: Himmel, Sonne, Waveform-Wände, Gitter, Knobs
 ├─ ModulePanel                 aufklappbare Detailseite eines Moduls
 ├─ ChainBar                    Tabs in Kettenreihenfolge
 ├─ SeedMenu                    Seed-Feld, History, Favoriten, Copy
 └─ Theme                       Farben, Typo-Skala, Zeichenfunktionen

Persistence
 ├─ StateChunk (JSON)           im FL-Projekt, via get/setStateInformation
 ├─ favorites.json              ~/Library/Application Support/ShuffleFX/
 └─ history.jsonl               dieselbe Stelle (Auto-Log der letzten 500 Shuffles)
```

Trennung, die eingehalten werden muss:

- `RecipeGenerator` weiß nichts von Audio. Er nimmt Seed + Modus + Locks und liefert ein `Recipe`
  (POD-Struktur). Er ist die einzige Quelle für Zufall zur Konfigurationszeit.
- Module bekommen ihre Parameter gesetzt und verarbeiten Audio. Sie würfeln nie selbst — mit einer
  Ausnahme: Laufzeit-Zufall (Noise, Probability) kommt aus `hash(seed, moduleId, sampleIndex, channel)`,
  siehe 4.4 — die Songposition in **Samples**, nicht in PPQ-Ticks (D-16).
- Die GUI liest den Zustand, schreibt Overrides, ruft `shuffle()` auf. Sie berührt keine Audio-Objekte.

---

## 4. Seed-System

### 4.1 Format

```
V1-K7M3-QXE            Pure Seed
V1-K7M3-QXE*7FA2C1     Modified Seed (Seed + Base32-kodiertes Override-Delta)
```

- `V3` = Generator-Version, der Stand dieses Builds. Wird erhöht, wenn sich Module, Ranges, Gewichte oder Regeln so ändern, dass
  ein alter Seed anders klingen würde. Das Plugin muss alle Versionen rendern können, **die je releast
  wurden** — nicht jede, die je existiert hat. Version 1 war nie releast und ist mit D-73 stillgelegt: ein
  `V1-`-String parst weiter, rendert aber nach den aktuellen Regeln (D-74). Ab dem ersten Release gilt der
  Satz wörtlich, und dann muss vor dem nächsten Sprung ein versionierter Generator-Pfad existieren.
  Der Vorgang eines Versionssprungs steht in `docs/GOLDEN_REGEN.md`.
- 7 Zeichen Crockford-Base32 (Alphabet `0123456789ABCDEFGHJKMNPQRSTVWXYZ`, ohne I, L, O, U), also 35 Bit (D-02).
  Bitlayout: `[2 Bit Modus][30 Bit Zufall][3 Bit Prüfsumme]`. Die oberen 32 Bit sind der Seed-Wert, die
  Prüfsumme sind die niedrigsten 3 Bit von `splitmix64(seed32)`. Stimmt sie nicht, ist die Eingabe ungültig
  und wird rot markiert (D-03).
- Der Modus (Subtle/Rhythmic/Dirty/Chaos) ist Teil des Seeds: die obersten 2 Bit der 32-Bit-Zahl. Das
  Modus-Dropdown schreibt genau diese 2 Bit um, die unteren 30 Bit bleiben unverändert („derselbe Wurf in
  anderem Charakter", Modi direkt vergleichbar). Ergebnis ist ein neuer Seed-String mit History-Eintrag,
  undo-fähig. Umgekehrt setzt eine Seed-Eingabe das Dropdown (D-04).
- **Version 7 (D-142)**: die 24 Farb-Effekte sind vier Module der Kette (5.3); das Rezept jedes Seeds ändert
  sich damit. Ein Seed behält seine Version durch Änderungen, Modus-Wechsel und Laden; nur SHUFFLE springt
  auf die aktuelle. (Version 6 hatte sie als eigene Ebene, D-141.)
- Eingabe ist case-insensitiv, Bindestriche optional. Der Decoder nimmt `O`→`0` und `I`/`L`→`1` tolerant an.
  Ein fehlendes `V1-`-Präfix wird als aktuelle Version gelesen, damit ein blanker Seed-Körper einfügbar ist (D-30).
- Modus-Zuordnung der oberen 2 Bit: `0 = Subtle, 1 = Rhythmic, 2 = Dirty, 3 = Chaos`. Die Zahlen sind Teil des
  Seed-Vertrags und werden nicht umsortiert (D-30).

### 4.2 Sub-Seeds pro Modul

Kein sequenzieller Zufallsstrom. Jedes Modul und jede Entscheidung bekommt einen eigenen Sub-Seed:

```cpp
uint64_t subSeed(uint32_t seed, const char* moduleId, uint32_t purpose)
{
    uint64_t h = splitmix64(seed);
    h = splitmix64(h ^ fnv1a64(moduleId));
    h = splitmix64(h ^ purpose);
    return h;
}
```

Die drei Eingaben werden **nacheinander eingefaltet**, nicht mit XOR zusammengeworfen. XOR ist kommutativ:
die ursprüngliche Formel lieferte `subSeed(a, id, b) == subSeed(b, id, a)` für jedes Paar, Seed 0 mit
Purpose 1 und Seed 1 mit Purpose 0 hätten also identische Einstellungen ergeben. Das Verketten beseitigt
die Symmetrie (D-32).

Daraus wird pro Modul ein eigener PRNG (PCG32, XSH-RR) instanziiert. Folge: Wenn ein Modul
gesperrt ist und der Rest neu gewürfelt wird, ändern sich nur die anderen Module. Und für **jedes** Modul
existiert immer eine passende Einstellung, auch wenn es nicht ausgewählt wurde — die wird benutzt, wenn der
Nutzer es manuell hinzufügt.

Kein `std::rand`, kein `juce::Random` mit Zeit-Seed, kein `std::random_device` irgendwo im Generator.

### 4.3 Reihenfolge der Entscheidungen

Der Generator arbeitet in fester Reihenfolge, jede mit eigenem `purpose`-Wert:

1. Globaler Swing (0–18 %): 40 % der Seeds exakt 0, sonst `lowBiased`. Swing verschiebt
   die Achtel-Offbeats um s × ⅓ Achtel nach hinten (FL-/MPC-Konvention, 100 % = Triolenposition), umgesetzt
   als stückweise lineare Verzerrung der Beat-Phase in der Bar-Clock. Wirkt nur auf Shaper-Phasen, nicht auf
   Time-Slots oder Delay-Zeiten (D-14).
2. **Zielanzahl Module**, gewichtet je Modus (D-49). Sie allein entscheidet, wie voll ein Recipe wird.
3. Time-Variante (Mode je Slot) aus Times eigenem Sub-Seed — **vor** der Modulauswahl, damit die Kosten
   30/45 bekannt sind (D-07)
4. Modul-Auswahl (Budget + Klassen + Cap, siehe 7)
5. Pro Modul: Variante, dann Parameter in der Reihenfolge der Parameter-Tabelle (Time: übrige Slot-Felder)
6. Rate-Verwandtschaft zwischen Shapern (jeder weitere Shaper bezieht sich auf den ersten, siehe 7.5)
7. Kopplungen aus 7.4 (Korrekturen an bereits gewürfelten Werten)
8. Kettenreihenfolge (siehe 8)
9. Wahrnehmungs-Dämpfung (7.7)
10. Kontrast-Regel (7.6)

Ein Durchlauf, keine Iteration (D-36). Die Kontrast-Regel ist der **letzte** Schritt und wird nicht erneut
geprüft. Würde ihre Skalierung theoretisch die Dämpfung aus Schritt 8 neu auslösen, bleibt das ohne Folge —
die Kontrast-Regel gewinnt. Die *Einschränkungen* aus 7.4 (etwa „keine Rate kürzer als 1/8 bei TapeStop")
sind kein eigener Schritt: sie wirken in Schritt 4 als Filter auf die Wertemenge, bevor gezogen wird.

Die Reihenfolge ist Teil des Vertrags. Wer sie ändert, erhöht die Generator-Version.

Der Generator rechnet ausschließlich mit Integer-Arithmetik auf dem PRNG-Ausgang und speichert jeden
Parameter **quantisiert als Integer** (8–12 Bit, dieselbe Quantisierung wie später das Modified-Seed-Delta).
Gezogen wird immer ein **Index** in `[0, steps)`, nie ein Wert; die Verteilungsform gilt für den Index. Die Umrechnung in
Float geschieht erst im `RecipeApplier`. Damit sind Golden-Datei und Seed-Delta zwischen MSVC und clang
bitidentisch (D-09).

### 4.4 Laufzeit-Determinismus

Alles, was zur Laufzeit zufällig ist (Noise-Samples, Motion-Probability, Vinyl-Crackle-Timing), wird aus
der **Songposition** abgeleitet, nicht aus einem laufenden Zufallsstrom:

```cpp
float noiseSample(uint32_t seed, uint32_t moduleId, int64_t sampleIndex, int channel)
{
    return toFloat(splitmix64(subSeed(seed, moduleId, 0x4E015E) ^ (uint64_t(sampleIndex) * 0x9E37 + channel)));
}
```

Damit ist Takt 17 immer identisch — Echtzeit, Offline-Bounce, Loop. `sampleIndex` ist die Songposition in
Samples bei der aktuellen Samplerate (D-16). Er wird **einmal pro Block** aus der PPQ-Position bzw.
`timeInSeconds` des `AudioPlayHead` berechnet und innerhalb des Blocks nur inkrementiert, damit an
Blockgrenzen weder Sprünge noch Drift entstehen. Ein PPQ-Tick (1/960 Viertel) wäre mit ≈ 25 Samples zu grob
und ergäbe Sample-and-Hold statt weißem Rauschen. Folge: Noise ist bitidentisch pro (Seed, Samplerate),
über Sampleraten hinweg nur spektral identisch (siehe 11.1). Für Shaper-Phasen und Slot-Grenzen bleibt die
PPQ-Position maßgeblich. Bei gestopptem Transport läuft eine interne Fallback-Clock ab 0 weiter (siehe 11.3).

### 4.5 Was ein Seed festlegt und was nicht

| Aus dem Seed | Nicht aus dem Seed |
|---|---|
| Aktive Module, Reihenfolge, Varianten, alle Parameterwerte, Swing | Amount, Global Mix, In/Out Gain, Width (Glue) |

Amount und Mix sind Performance-Regler. Sie werden mit dem Projekt gespeichert, aber nicht im Seed kodiert.

Ranges (D-24): In Gain und Out Gain −24…+12 dB, Default 0.0 dB, Skala linear in dB, Raster 0.1 dB.
Width 0–200 %, Default 100 % (0 % = Mono, 100 % = unverändert). Amount 0–100 %, Global Mix 0–100 %, Default
je 100 %. Doppelklick setzt den Default.

Alle fünf sind **`AudioProcessorParameter`** und damit automatisierbar (D-80). Sie sind die einzige Quelle
der Wahrheit für diese Werte: weder `ChainState` noch der State-Chunk halten eine zweite Kopie, weil sonst
beim Laden die Reihenfolge entscheidet, in der ein Host Parameter und Chunk einspielt. Der Audio-Thread
liest sie einmal pro Block atomar und glättet sie über dieselben 20 ms wie jeden Modulparameter; Amount
löst dabei das Rezept neu auf, weil er jeden Wert darin skaliert.

---

## 5. Signalkette

Zwölf Module. Reihenfolge wird pro Seed gewürfelt (siehe 8); die Nummern hier sind die Reihenfolge des
`ModuleId`-Enums, nicht die Klangposition. **Pitch steht deshalb an 11 und nicht dort, wo es klingt:** es
kam als zwölftes Modul dazu (D-121) und wurde hinten angehängt, weil sein Index in Recipe-Daten und
Golden-Dateien steht. Wo es in der Kette landet, sagt Regel 6 in Abschnitt 8 — nach Filter, vor Distortion.

| # | Modul | Typ | Klasse | Kosten |
|---|---|---|---|---|
| 1 | Time | Slot-basiert (Buffer) | Zeit | 30 / 45, zweiter Slot +15 (D-39) |
| 2 | Gate | Shaper | Dynamik | 25 |
| 3 | Filter | Shaper | Ton | 20 |
| 4 | Character | Statik | Dreck | 20 |
| 5 | Distortion | Statik | Dreck | 30 |
| 6 | Noise | Statik + Follower | Textur | 20 |
| 7 | Space | Shaper | Bewegung | 15 |
| 8 | Modulation | Statik | Bewegung | 20 |
| 9 | Delay | Statik | Raum | 20 |
| 10 | Reverb | Statik | Raum | 25 |
| 11 | Pitch | Statik (Delayline-Überblendung) | Höhe | 30 |
| 12 | Glue | Statik, immer an | — | 0 |

**Shaper** = Modul mit taktsynchroner Kurve, die einen Parameter moduliert. **Statik** = feste Werte.
Alle Shaper laufen an einer gemeinsamen Bar-Clock mit gemeinsamem Swing.

### 5.1 Gemeinsames Modul-Interface

```cpp
struct IEffectModule
{
    virtual void prepare(double sampleRate, int maxBlock, int numChannels) = 0;
    virtual void reset() = 0;                                  // Buffer leeren, kein Reallocate
    virtual void setParams(const ModuleParams&) = 0;           // glättet intern (≈20 ms)
    virtual void process(juce::AudioBuffer<float>& wet, const ClockInfo&) = 0;
    virtual int  getLatencySamples() const = 0;                // muss konstant sein
};
```

Hier stand einmal ein `hasTail()`, das Delay und Reverb mit `true` beantworteten. Es ist am 2026-09-14
gestrichen worden: **D-21 überblendet die ganze Kette**, nicht nur die Raum-Module, also muss der
TailManager nie wissen, welches Modul nachklingt. Elf Module haben es gepflegt und niemand hat es gelesen
(D-94). Der Hinweis steht hier, damit es nicht aus derselben Überlegung wieder entsteht, aus der es
ursprünglich kam.

Jedes Modul erhält den **Wet-Pfad**. Das Dry/Wet-Mischen macht die `ModuleChain` außen, damit es überall
identisch ist. Ausnahme: Filter und Glue haben keinen Mix-Regler (Phasenproblem, siehe 9.3).

### 5.2 Modulbeschreibungen und Randomizer-Ranges

Alle Ranges gelten für Amount = 100 %. Zeitwerte immer in ms oder Notenwerten, nie in Samples.

Die Spalte „Verteilung" nennt eine von vier Formen (D-34). Der Begriff „Beta" wird nicht mehr benutzt, er
stand an verschiedenen Stellen für verschiedene Formen.

| Form | Konstruktion | Ergebnis |
|---|---|---|
| `uniform` | ein Zug | flach |
| `centred` | Mittel aus zwei Zügen | Dreieck, Spitze in der Mitte, Extremwerte selten |
| `lowBiased` | Minimum aus zwei Zügen | fallend, Spitze am unteren Rand |
| `highBiased` | Maximum aus zwei Zügen | steigend, Spitze am oberen Rand |

Gezogen wird ein quantisierter Index, nicht ein Wert. **Hat ein Parameter eine logarithmische Skala, wird
auch im logarithmischen Raum gezogen** — beim Filter-Cutoff 800–8000 Hz liegt die Mitte damit bei 2530 Hz,
nicht bei 4400 (D-34). Ob linear oder logarithmisch abgebildet wird, steht in der Spalte „Verteilung".

#### Time (Gross-Beat-artig)

Ringbuffer über 2 Takte. Ein oder zwei Slots pro Takt: Position, Länge, Verhalten. Semantik (D-15):
**Length** ist die Grain- bzw. Segmentlänge (Repeat-Loop, Reverse-Abschnitt). Die **Slot-Dauer** reicht von
Position bis Taktende oder bis zum nächsten Slot — Repeat 1/8 ab Beat 3.5 wiederholt das Achtel also
dreimal. Der **Mode gilt pro Slot**. Slots enden am Taktende; Ausnahme TapeStop darf in den nächsten Takt
hineinlaufen, weil die Stille danach zum Effekt gehört.

| Parameter | Werte / Range | Gewichtung |
|---|---|---|
| Mode | Repeat, Stutter, Reverse, HalfSpeed, TapeStop, Scratch (pro Slot) | 32 / 22 / 18 / 12 / 10 / 6 (%) |
| Every | Slot spielt in jedem 1., 2. oder 4. Takt (D-15) | 40 / 40 / 20 (%) |
| Position | Liste: 3.0, 3.5, 3.75, 4.0, 4.5, 4.75 (Beat im Takt) | zum Taktende hin gewichtet |
| Length | 1/16, 1/8, 1/4 (Repeat/Stutter); 1/4, 1/2 (Reverse/Half); 1/4…1/1 (TapeStop); 1/16, 1/8 (Scratch = Slot-Dauer) | |
| Speed | Stutter: Beschleunigung 1.0–2.5×; TapeStop: Bremsdauer als **Anteil der Slot-Dauer, 0.25–1.0** statt in Millisekunden (F-3); Scratch: fest 2× rückwärts | `centred` |
| Smooth | Crossfade an Slot-Grenzen 2–15 ms | |
| Mix | 100 % (Time-Effekte klingen mit Dry darunter fast immer falsch) | fix |
| Kosten | Repeat/Stutter/Reverse/Half = 30; TapeStop/Scratch = 45. Ein **zweiter Slot kostet +15** (D-39), also 45 bzw. 60 | |

Scratch (D-15): Der Lesezeiger läuft über die Slot-Dauer vorwärts, kehrt bei der Hälfte um, läuft mit 2×
rückwärts und dann wieder vorwärts bis zum Slot-Ende. Die Geschwindigkeit folgt einer Sinus-Halbwelle, damit
die Richtungswechsel nicht knacken; an den Umkehrpunkten Crossfade wie bei den anderen Varianten.

Regeln: Ein zweiter Slot wird je Modus mit fester Wahrscheinlichkeit versucht (D-47) — Subtle 0 %,
Rhythmic 25 %, Dirty 25 %, Chaos 40 %. Subtle hat damit immer genau einen Slot; alle anderen Modi dürfen
zwei haben. Das ersetzt die frühere Regel „max. 1 Slot in Subtle/Rhythmic". Zwei Slots überlappen nie, und zwar
durch Konstruktion (D-40): Slot 1 wird normal gezogen, Slot 2 nur aus den Positionen, die nach dem Ende von
Slot 1 liegen, mit denselben relativen Gewichten. Bleibt keine Position übrig, entfällt Slot 2 und die
+15 Kosten gehen ans Budget zurück. Kein Verwerfen, kein Neuwurf.
TapeStop und Scratch gelten als „selten" — im Modus Subtle nie.
Taktart: die Positionsliste setzt 4/4 voraus. Die Taktlänge kommt vom Host; Slots, deren Position außerhalb
des Takts liegt, werden nicht gespielt. Shaper laufen unabhängig davon in Beats (D-15).

#### Gate (Volume-Shaper)

| Parameter | Range | Verteilung |
|---|---|---|
| Shape | aus Shape-Bibliothek (siehe 6) | Gate-Gewichte |
| Rate | 1/2, 1/4, 1/8, 1/16, 1/4T, 1/8T, 1/4D, 1/8D; von Hand zusätzlich 1, 2 und 4 Takte (D-134) | siehe Rate-Gewichte 7.5 |
| Depth | 35–85 % als dB-Tiefe: Gain(dB) = −Depth × 36 dB (85 % ≈ −31 dB, 35 % ≈ −13 dB), Kurve auf der dB-Achse (D-20) | `centred` |
| Phase | 0, 25, 50, 75 % | 60 / 15 / 15 / 10 |
| Smooth | 5–40 % der Zykluslänge | `centred` |
| Mix | 60–100 % | `highBiased` |

#### Filter (Filter-Shaper)

| Parameter | Range | Verteilung |
|---|---|---|
| Type | LP 45 %, HP 35 %, BP 20 %; **Notch** nur von Hand (Gewicht 0, D-135): Tiefpass plus Hochpass derselben Zelle, Cutoff-Bereich wie BP, Amount blendet wie bei LP/HP | |
| Cutoff | LP 800–8000 Hz · HP 60–600 Hz · BP 300–3000 Hz | `centred`, **log** |
| Resonance | Q 0.7–2.5 | `lowBiased` |
| Sweep | 0–40 % Modulationstiefe (100 % = 3 Oktaven, also 0–1.2 Okt.), **symmetrisch um den gewürfelten Cutoff mit ±halber Tiefe** (D-29.1, D-64). Bei 1258 Hz und vollem Sweep also 831–1906 Hz, Spanne 1.2 Oktaven. Der gewürfelte Wert bleibt damit der geometrische Mittelwert, und die Intensitätsformel aus D-51 stimmt weiter | 35 % Chance auf 0 |
| Shape / Rate | wie Gate, wenn Sweep > 0 | |
| BP blend | 0.35–1.00, **nur beim Bandpass wirksam** | `centred`, **log** |
| Mix | keiner (Filter ist immer 100 % im Pfad) | |

**BP blend (D-73).** Tiefpass und Hochpass können über ihre Grenzfrequenz mild sein — ein Tiefpass bei
8 kHz tut fast nichts. Ein Bandpass kann das nicht: er entfernt an jeder Grenzfrequenz fast alles außer
einem schmalen Band, und weil der Filter keinen Mix hat (9.3), steht er immer voll im Pfad. Der Blend ist
der Griff, den er sonst nicht hätte: 1.0 ist der reine Bandpass, 0.35 lässt zwei Drittel des Eingangs
zurück. Zurückgemischt wird dabei **nicht** eine parallele Trockenkopie, sondern der aus den eigenen drei
Filterausgängen rekonstruierte Eingang `hp + 2R·bp + lp` (9.1, D-62) — deshalb kann nichts kammfiltern und
9.3 bleibt gewahrt. Der Wert wird für jeden Filtertyp gewürfelt und nur vom Bandpass gelesen; im Panel
gehört er bei LP und HP ausgegraut. Amount interpoliert ihn gegen 0.

Überblendet wird mit **konstanter Leistung**, `cos(b·π/2)` auf der Rekonstruktion und `sin(b·π/2)` auf dem
Bandpass (D-75). Linear wäre der Pegel in der Mitte eingebrochen — bei b = 0.67 auf ein Drittel — weil ein
Bandpass kaum Breitbandenergie beiträgt. Die Folge ist eine gewollte **Bandbetonung**: im Durchlassband
tragen beide Pfade dasselbe Signal, die Verstärkung am Mittelpunkt ist `cos(b·π/2) + sin(b·π/2)·Q`, also
3 dB mehr als bei linearer Überblendung. Ein milder Bandpass hebt sein Band leicht an, statt es nur
anteilig durchzulassen (Zahlen in `docs/DSP_NOTES.md` 2.7).

Filtertyp: State Variable Filter (TPT/Zavalishin) für stabile Modulation. 12 dB/Okt.
Koeffizienten: der modulierte Cutoff wird **pro Sample** ausgewertet, `g = tan(π·fc/fs)` alle **16 Samples**
neu berechnet und dazwischen linear interpoliert. Bei Blockrate wäre ein 1/16-Sweep bei 174 BPM nur ein
einziger Koeffizientenwechsel pro Zyklus (D-65).
Grenzen: der Cutoff wird **nach** der Modulation auf 20 Hz bis 0.45 × Samplerate geklemmt, nicht davor
(D-65). Mit den dokumentierten Ranges greift die Klemme nie — LP moduliert höchstens auf 12126 Hz, HP
mindestens auf 40 Hz — sie ist ein Sicherheitsnetz gegen Overrides.
Koeffizienten: der modulierte Cutoff wird **pro Sample** ausgewertet, `g = tan(π·fc/fs)` alle **16 Samples**
neu berechnet und dazwischen linear interpoliert. Bei Blockrate wäre ein 1/16-Sweep bei 174 BPM nur ein
einziger Koeffizientenwechsel pro Zyklus (D-65).
Grenzen: der Cutoff wird **nach** der Modulation auf 20 Hz bis 0.45 × Samplerate geklemmt, nicht davor
(D-65). Mit den dokumentierten Ranges greift die Klemme nie — LP moduliert höchstens auf 12126 Hz, HP
mindestens auf 40 Hz — sie ist ein Sicherheitsnetz gegen Overrides.

#### Character (leichte Sättigung)

| Parameter | Range |
|---|---|
| Type | Tape 45 %, Tube 30 %, SoftClip 15 %, Downsample-mild 10 % |
| Drive | 1–8 dB |
| Tone | −3…+3 (Tilt um 1 kHz) |
| Age (Tape) | 0–40 % (Wow/Flutter-Tiefe, Höhenverlust) |
| Mix | 30–70 % |

#### Distortion (aggressiv)

| Parameter | Range |
|---|---|
| Type | HardClip 25, Foldback 25, Waveshaper 20, Bitcrush 20, RingMod 10 (%) |
| Drive | 4–18 dB |
| Bits (Bitcrush) | 6–12, **ganzzahlig** (D-54) |
| Rate (Bitcrush) | Downsample-Faktor 2–8, **ganzzahlig** (D-54) |
| Freq (RingMod) | 40–400 Hz, `uniform` **log**. Kein Bezug zum Host-Tempo: der Generator kennt es nicht und dürfte nicht davon abhängen (D-41) |
| Tone | −6…+3 |
| Pre/Post-Filter | 50 / 50 |
| Mix | 20–55 % |

Oversampling 4× (`juce::dsp::Oversampling`, FIR equiripple), **immer aktiv**, auch wenn Distortion
bypassed ist — sonst schwankt die Latenz (siehe 11.2).

#### Noise

| Parameter | Range |
|---|---|
| Type | Vinyl 35, TapeHiss 25, Pink 15, StaticBurst 15, Radio 10 (%) |
| Level | −40…−24 dBFS Peak. Vinyl und StaticBurst enden bei **−32 dBFS**: als Einzelereignisse tragen sie viel weiter als ein flächiges Bett (F-5) |
| Follow | 50–100 % Anteil des Follower-Pegels: `level × lerp(1, follower, follow)`; Noise folgt dem Eingangspegel (D-29.11) |
| Tone | Tilt −6…+6 |
| Density | Vinyl: 0.2–3 Events/s (frei) · StaticBurst: taktsynchron 1/8–1/2 (D-16) |
| Mix | 100 % (Noise wird addiert, nicht gemischt) |

Noise-Samples aus `hash(seed, moduleId, sampleIndex, channel)` (4.4). Follower: Attack 5 ms, Release 120 ms.

#### Space (Pan/Width-Shaper)

| Parameter | Range |
|---|---|
| Shape / Rate | Shape wie Gate, bevorzugt Sine, Swing, Offbeat. Rate nur **1/2, 1/4, 1/8** — schnellere Raten bringen beim Panning nur Unruhe (F-7). Eine über 7.5 abgeleitete Rate wird in diese Menge zurückgeholt |
| Width | 100–140 % (M/S) |
| Pan amount | 10–45 % |
| Phase | 0–100 % |
| Mix | 40–100 % |

#### Modulation

| Parameter | Range |
|---|---|
| Type | Chorus 50 %, Phaser 30 %, Flanger 20 % — genau **eine** pro Seed |
| Rate | synced 1/1, 1/2, 2/1 oder free 0.1–2 Hz (50 / 50); von Hand auch **4/1 und 8/1** (Gewicht 0, D-135) |
| Depth | 15–50 % |
| Feedback (Phaser/Flanger) | 0–30 %. Chorus hat keinen Feedback-Parameter; er erscheint bei Chorus weder im Recipe-Listing noch im Panel (F-1) |
| Spread | 0–100 % (L/R-Phasenversatz) |
| Mix | 25–55 % |

Chorus: 2–3 Stimmen, modulierte Delaylines 5–25 ms, kubische Interpolation. Phaser: 4–8 Allpass-Stufen.
Flanger: 0.5–8 ms mit Feedback, Feedback begrenzt, DC-Blocker.

#### Delay

| Parameter | Range |
|---|---|
| Time | 1/8 30, 1/4 25, 1/8D 20, 1/16 10, 3/16 10, 1/2 5 (%); von Hand auch **1/8T, 1/4T, 1/4D** (Gewicht 0, D-135) |
| Feedback | 15–50 % |
| Lo cut (Feedback-Pfad) | 80–300 Hz |
| Hi cut (Feedback-Pfad) | 3–9 kHz |
| Ping-pong | 50 % Chance |
| Mix | 12–35 % |

Interpolierte Delayline (Lagrange 3. Ordnung). Zeitänderungen werden geglättet (kein Zipper).

#### Reverb

| Parameter | Range |
|---|---|
| Type | Room 40 %, Plate 35 %, Hall 25 % |
| Size | 0.3–0.8 |
| Decay | Room 0.6–1.8 s · Plate 1.0–3.0 s · Hall 1.8–5.0 s |
| Damping | 30–70 % |
| Predelay | 0–40 ms (Hall bis 60) |
| Mix | 8–30 % |

Algorithmus v1: Schroeder-Moorer-Netz für alle drei Typen mit **drei Profilen im Modul** — nicht nur mit
drei Wertebereichen. Je Typ unterscheiden sich die **Kammlängen**, die **Allpass-Diffusion** und das
**Damping**:

| | Kammlängen | Diffusion | Damping | Klangbild |
|---|---|---|---|---|
| Room | × 0.70 | 0.64 | × 0.85 | kurze Zeiten, hohe Echodichte, früher Anstieg |
| Plate | × 0.90 | 0.66 | × 0.30 | mittlere Zeiten, sehr hohe Dichte von Anfang an, hell |
| Hall | × 1.35 | 0.42 | × 1.20 | lange Zeiten, langsamer Aufbau der Dichte, stärkeres Damping |

Der Typ-Faktor geht in die RT60-Rechnung ein, damit „gleicher Decay" bei allen drei Typen dieselbe Zeit
bedeutet und der Typ nicht heimlich die Ausklingzeit verschiebt.

**Korrektur zu D-19 (2026-09-13).** D-19 hat diese Profile 2026-09-10 entschieden und DESIGN hat sie
behauptet — **gebaut waren sie nie**. Bis D-99 leitete `paramRange` aus dem Typ nur die Bereiche für Decay
und Predelay ab; `ReverbModule` bekam den Typ nie zu sehen. Gemessen bei gleichem Decay und gleichem
Predelay lagen Room, Plate und Hall **2.4e-05** relativer Energie auseinander, also in der Quantisierung
eines einzigen Parameterschritts: es war dreimal derselbe Hall. Nach dem Bau sind es 0.56 (Room gegen
Plate) und 0.84 (Plate gegen Hall), gegen eine Schwelle von 0.05. Der Test dazu steht in `tests/ParameterEffectTests.cpp`.

Das ist derselbe Befund wie bei `hasTail()`, dem Laufzeit-Hash, `NoiseModule::toneDb`, den beiden
Distortion-Parametern und `minimumDeque` — eine Zusage, die nur in einem Dokument stand (D-98, D-101).

FDN (4–8 Lines) für Room/Hall nach v1; Generator und Golden-Datei sind davon unberührt. Kein Convolution.

#### Glue (immer an, immer letztes Glied)

| Parameter | Wert |
|---|---|
| Width | kein Seed-Anteil. Performance-Regler 0–200 %, Default 100 %, siehe 4.5 (D-08, D-24). Glue hat damit keinen gewürfelten Parameter |
| Reihenfolge | **Width → Autogain → Limiter** (D-69). Käme Width nach dem Limiter, könnte die M/S-Verbreiterung den Ceiling wieder überschreiten |
| Autogain | an; RMS-Vergleich Dry vs. Wet über 400 ms, asymmetrisch max. +6 dB / −9 dB, Release 250 ms, zusätzlich 2 s Glättung der Korrektur, damit Gate und Time nicht gegenkompensiert werden (D-18) |
| Ceiling | −0.3 dBFS, Soft-Knee-Limiter, 1 ms Lookahead → geht in die konstante Latenz ein |

---

### 5.3 Farb-Module (D-142, vorher Farb-Ebene D-141)

24 färbende Effekte, verteilt auf **vier normale Module** der Kette, Klasse *Farbe* (mehrere gleichzeitig
erlaubt, wie Raum). Jedes hat einen **Type**, der einen seiner Effekte wählt — wie Distortion oder Reverb:

| Modul | Typen |
|---|---|
| Grain | Freeze, Smear, Scatter, Cloud, Chop |
| Tone | Vowel, Vocoder, Resonator, Ring, Shift, Sub, Octaver |
| Lo-Fi | Crush, Radio, Phone, Warble, Fold, Multiband, Exciter |
| Motion | Ensemble, Jet, Shimmer, Gated, Pump |

Gleiche Parametertabelle für alle vier (`colourParam`): Type, A, B, C (Makros; ihre Bedeutung hängt vom Typ ab
und steht im Panel als Name, z. B. FREEZE/DRIFT/LENGTH), Mix, Shape, Shape rate, Shape depth, Shape phase,
Target (Kurve auf A oder B), Key (C…B), Scale (Dur/Moll). Resonator, Ring und Vocoder spielen in der Tonart;
Key und Scale sind **ein Wurf pro Seed**, alle Farb-Module eines Seeds stehen in derselben Tonart. Sie sind
verschiebbar, entfernbar, sperrbar, hinzufügbar und in jedem Wert editierbar wie jedes Modul; Amount zieht
A, Mix und die Kurventiefe gegen null. Im Modul: Pegelabgleich auf den Eingang (−12/+6 dB, 1.5 s) und eine
weiche Decke, danach blendet die Kette wie überall.

**Was der Modus für die Farbe bedeutet** — drei Stellen, alle zum Nachstimmen:

- **Wie oft**: die Modul-Gewichte (7.2), letzte vier Spalten. Subtle wenig (Tone, Motion), Rhythmic Grain und
  Motion, Dirty Lo-Fi, Chaos alle vier häufig. Farb-Module konkurrieren mit den übrigen um Plätze und Budget.
- **Welcher Effekt**: der Type wird mit den Modus-Gewichten aus `colourFxInfo` gezogen (Subtle bevorzugt
  Exciter, Ensemble, Warble, Shimmer, Vowel, Resonator, Sub; Rhythmic Chop, Pump, Scatter, Gated, Jet; Dirty
  Crush, Fold, Multiband, Radio, Phone, Ring; Chaos Freeze, Smear, Scatter, Cloud, Vocoder, Shift, Octaver).
- **Wie stark und wie bewegt** (`colourProfileFor`):

| Modus | Stärke A | Mix | Kurve an | Kurventiefe |
|---|---|---|---|---|
| Subtle | 8–30 % | 25–50 % | 45 % | 10–35 % |
| Rhythmic | 21–55 % | 40–80 % | 85 % | 40–90 % |
| Dirty | 38–80 % | 45–85 % | 70 % | 25–70 % |
| Chaos | 50–100 % | 60–100 % | 95 % | 40–100 % |

Reihenfolge außerhalb von Chaos: Grain vor Lo-Fi vor Motion (Regeln aus 8).

**Abwechslung:** SHUFFLE verwirft Ergebnisse, die den letzten acht zu ähnlich sind (Fingerabdruck aus Modulen
mit Typ, die Farb-Module eingeschlossen, Jaccard ≥ 0.5), höchstens 16 Kandidaten auf dem festen Weg von `nextForShuffle`.



Kurven über einen Zyklus (0–1), gewürfelt wird der Archetyp, dann Variation.

**Seit Generator-Version 5 hat jedes Modul eine Shape** außer Time und Glue (D-127). Gate, Filter und
Space tragen ihre seit Phase 3, mit eigenen Gewichten und in ihre eigenen Parameter verwoben — Gates Tiefe
*ist* seine Depth, Filters ist sein Sweep. Die sieben dazugekommenen tragen einen angehängten Block aus
fünf Werten: Shape, Rate, Depth, Phase, Curve.

Der Satz, der hier bis Version 4 stand — „nur die drei Shaper haben eine Shape, Character und Distortion
sind statische Module" (D-35) — gilt nicht mehr. Was daran richtig bleibt: **die Shape ist immer da und
wartet auf ihre Tiefe.** Bei Depth 0 ist sie bitgenau folgenlos, und das Panel zeigt sie trotzdem — man
dreht die Tiefe hoch, und die Form wirkt.

**Duty und Steps werden für die sieben nicht gewürfelt**, sondern stehen fest (0.5 und 4), dazu eine feste
Glättung von 2 % des Zyklus. Der Grund ist das Seed-Delta: es gibt vier Bit für die Parameter-ID, also
sechzehn Parameter pro Modul, und Modulation liegt mit fünf Shaper-Werten bei fünfzehn.

Gewichte pro Modul (0 = nie):

| Shape | Beschreibung | Gate | Filter | Space |
|---|---|---|---|---|
| RampDown | Sidechain-Pump | 30 | 12 | 4 |
| RampUp | Swell | 8 | 18 | 4 |
| Pulse | An/Aus-Block | 18 | 4 | 6 |
| Sine | weiches Wobble | 6 | 26 | 30 |
| Staircase | Stufen | 4 | 14 | 4 |
| DoubleHit | zwei kurze Dips | 14 | 2 | 4 |
| Offbeat | nur auf Achtel-Offbeats | 14 | 4 | 20 |
| Swing | ungerade Phasenlage | 6 | 20 | 28 |

**Variation als echte Recipe-Felder** (D-35), gewürfelt nach der Shape, im Modul-Panel unter der
Shape-Vorschau editierbar:

| Feld | Range | Gilt für | Verteilung |
|---|---|---|---|
| Curve | Exponent 0.6–1.8 | alle Shapes | `centred` |
| Duty | 25–60 % | nur Pulse | `centred` |
| Steps | 3 oder 4 | nur Staircase | 50 / 50 |

Kurven werden als 256-Punkt-Tabelle gebaked und linear interpoliert. Konkrete Formeln (D-63), Phase
`p ∈ [0,1)`, Ergebnis in `[0,1]`, `c` = Curve, `d` = Duty, `n` = Steps:

| Shape | Formel |
|---|---|
| RampDown | `pow(1 − p, c)` |
| RampUp | `pow(p, c)` |
| Pulse | `p < d ? 1 : 0` |
| Sine | `0.5 + 0.5·cos(2πp)` |
| Staircase | `1 − floor(p·n)/(n−1)` |
| DoubleHit | `1` minus zwei erhobene Kosinus-Dips bei 0.25 und 0.75, Breite `d/2` |
| Offbeat | `frac(2p) < 0.5 ? 1 : 0` — offen auf dem Beat, geschlossen dazwischen |
| Swing | `0.5 + 0.5·cos(2π(p − 1/6))` — ein Sechstel, nicht ein Drittel: eine volle Triole liest sich als Taktverschiebung, nicht als Groove |

Der Exponent `c` wirkt nur auf die beiden Rampen: bei Pulse und Offbeat wäre er wirkungslos, bei Sine und
Swing würde er die Form unkenntlich machen.

---

## 7. Generator-Regeln

### 7.1 Modi

| Modus | Max. Module | Budget | Charakter |
|---|---|---|---|
| Subtle | 3 | 65 | Filter, Space, Reverb bevorzugt; kein TapeStop/Scratch, keine Distortion. Budget 65 statt 50, weil sonst nie drei Module passen (D-06) |
| Rhythmic | 4 | 100 | Gate und Time hoch gewichtet |
| Dirty | 4 | 100 | Character/Distortion hoch gewichtet |
| Chaos | 5 | 150 | alle Gewichte flacher, Ausschlüsse gelockert, Time darf hinter Raum |

Modul-Gewichte pro Modus (D-05, 0 = nie). „Gewichtete Zufallsreihenfolge" in 7.2 = wiederholtes gewichtetes
Ziehen ohne Zurücklegen, eigener `purpose` pro Zug. Justierung nach der 20-Recipes-Stichprobe in Phase 2,
danach eingefroren.

| Modul | Subtle | Rhythmic | Dirty | Chaos |
|---|---|---|---|---|
| Time | 4 | 30 | 12 | 20 |
| Gate | 8 | 30 | 12 | 20 |
| Filter | 30 | 18 | 15 | 20 |
| Character | 10 | 8 | 30 | 20 |
| Distortion | 0 | 6 | 30 | 20 |
| Noise | 6 | 6 | 12 | 20 |
| Space | 26 | 10 | 8 | 20 |
| Modulation | 14 | 8 | 10 | 20 |
| Delay | 18 | 18 | 12 | 20 |
| Reverb | 26 | 10 | 8 | 20 |
| Pitch | 6 | 8 | 12 | 20 |

**Die Pitch-Spalte ist die einzige in dieser Tabelle, die noch nie gehört wurde** (D-121,
Generator-Version 4). Sie ist nach der Form der Distortion-Spalte gesetzt — selten, wo der Modus
zurückhaltend ist, häufig, wo er es nicht ist — eine Stufe milder, weil eine Quinte auffälliger ist als
etwas Dreck. Sie steht ausdrücklich zum Gegenhören an, zusammen mit den übrigen Gewichten.

### 7.2 Auswahl-Algorithmus

> **Seit D-143 (Version 8) wählt der Generator über Ketten-Archetypen.** Ein Seed zieht zuerst eine
> Ketten-Idee seines Modus (`archetype`), eine kurze Liste von Plätzen in musikalischer Reihenfolge — etwas,
> das schneidet oder zerhackt, Dreck, Spektrum, Bewegung, am Ende Raum oder Zeit. Jeder Platz nennt die Module,
> die ihn füllen dürfen; die Modus-Gewichte aus 7.1 wählen unter ihnen (`archetypeSlot + Platz`). Jede Idee
> hat mindestens einen färbenden Platz und endet in Raum oder Zeit, höchstens ein harter Verzerrer, höchstens
> zwei Farb-Module. Budget, Klassen, Limit und gesperrte Module gelten weiter wie unten; die Zielanzahl unten
> wird nicht mehr benutzt, die Länge der Idee ersetzt sie. Danach Sweet Spots je Modus und die
> Reihenfolge nach Stufen (8). Nach jedem SHUFFLE hört die Klangprüfung jeden Kandidaten an (alles in D-143).

Die **Zielanzahl** aus Schritt 2 von 4.3 bestimmt, wie viele Module aufgenommen werden; das Budget ist
nur noch eine Obergrenze und kein Antrieb (D-49). Wird die Zielanzahl wegen Budget oder Klassenkonflikten
nicht erreicht, bleibt das Recipe kleiner. Es wird **nicht** nachgefüllt.

| Modus | Zielanzahl |
|---|---|
| Subtle | 1 → 15 %, 2 → 45 %, 3 → 40 % |
| Rhythmic | 2 → 25 %, 3 → 45 %, 4 → 30 % |
| Dirty | 2 → 25 %, 3 → 45 %, 4 → 30 % |
| Chaos | 3 → 30 %, 4 → 40 %, 5 → 30 % |

> **Diese Tabelle ist abgelöst und noch nicht ersetzt** (D-126, entschieden 2026-09-20). Künftig gilt für
> **alle vier Modi dieselbe** Verteilung — 3 → 30 %, 4 → 35 %, 5 → 25 %, 6 → 10 % —, dazu `maxModules`
> überall **6** und ein gemeinsames Budget von **140**. Die Modi unterscheiden sich danach nur noch über
> die Gewichte in 7.1, nicht mehr über Anzahl und nicht mehr über Kosten.
>
> Sie steht noch hier, weil die Änderung jedes Rezept trifft und deshalb im Sammelsprung liegt
> (`docs/GOLDEN_REGEN.md` Punkt 2b), nicht weil noch etwas offen wäre.
>
> **Warum 140 und nicht mehr:** gemessen trifft erst ein Budget um 170 die Verteilung auf den Punkt — dort
> greift das Budget aber nur noch in einem von tausend Rezepten und formt nichts mehr. Bei 140 kommt sechs
> auf 6 bis 10 % statt exakt 10, dafür bleibt „ein teures Modul kostet dich ein anderes" wahr. Mit den
> **alten** Budgets erreichte Subtle höchstens drei Module; die neue Verteilung wäre dort vollständig
> wirkungslos gewesen. Zahlen in D-126.
>
> **Offen bleibt dabei eine Frage, die keine Zahl ist:** Subtles Zurückhaltung kam zur Hälfte aus dem
> kleinen Budget. Ob die Gewichte sie allein tragen, wird beim Bauen geprüft; fällt die Antwort nein aus,
> werden die **Gewichte** schärfer und nicht das Budget kleiner (GOLDEN_REGEN 2b).

```
verbleibend = Budget − Kosten(gesperrte aktive Module)
aktiv = gesperrte aktive Module
für Modul in gewichteter Zufallsreihenfolge (Gewicht aus Modus):
    wenn |aktiv| ≥ Zielanzahl: stop
    wenn Klasse(Modul) bereits in aktiv: weiter    (Ausnahme: Raum, siehe 7.3)
    wenn Kosten(Modul) > verbleibend: weiter
    wenn Ausschlussregel greift: weiter
    aktiv += Modul; verbleibend −= Kosten
Glue immer aktiv, kostet 0, zählt nicht gegen MaxModule.
```

### 7.3 Klassen

Klassen: Zeit (Time) · Dynamik (Gate) · Ton (Filter) · Dreck (Character, Distortion) · Textur (Noise) ·
Bewegung (Space, Modulation) · Raum (Delay, Reverb) · **Höhe (Pitch)**.

Pitch hat eine **eigene Klasse Höhe** (D-121), aus demselben Grund wie Noise seine eigene hat: es
konkurriert mit keinem anderen Modul um denselben Platz. Es verschiebt die Tonhöhe, und das tut sonst
nichts in der Kette — es zu Bewegung zu zählen hieße, es gegen Space und Modulation auszuspielen, obwohl
es etwas anderes macht als beide.

Pro Klasse ein Modul, Ausnahme Raum: Delay **und** Reverb dürfen zusammen, teilen sich dann ein
Wet-Budget von 45 % (Delay-Mix + Reverb-Mix ≤ 45 %). Bei Überschreitung werden beide Mixe **proportional**
herunterskaliert (D-12).

Noise hat eine **eigene Klasse Textur** (D-45). Es formt nicht den vorhandenen Klang, sondern addiert eine
Schicht, konkurriert also nicht mit Sättigung um denselben Platz. Ohne diese Trennung könnte der Modus
Dirty nie ein Sättigungsmodul *und* Noise enthalten, was seiner Beschreibung in 7.1 widerspricht.

### 7.4 Ausschlüsse und Kopplungen

- Chorus, Phaser, Flanger: nur einer (bereits durch Modulation-Modul erzwungen).
- TapeStop oder Scratch aktiv → kein Shaper mit Periode kürzer als 1/8, also weder 1/16 noch 1/8T; 1/8D
  bleibt erlaubt (D-13).
- Time aktiv → Gate-Depth × 0.6.
- Delay-Feedback > 35 % → Reverb-Mix × 0.7.
- Gate mit RampDown, Depth > 60 % → Delay-Mix-Range wird von 12–35 % auf 12–45 % erweitert (füllt die
  Lücken); der bereits gewürfelte Wert wird linear umskaliert, kein Neuwurf. Das Raum-Budget aus 7.3 bleibt
  bindend (D-12).
- Noise + Reverb beide aktiv → Noise-Level −4 dB.
- Distortion + Gate beide aktiv → Distortion-Mix × 0.75.

**Kandidat, noch nicht gebaut** (D-127, wartet auf das Gegenhören): *Shaper-Rate auf Distortion-Drive und
Noise-Level nicht langsamer als 1/8.* Grund: Glue regelt mit 250 ms Abfall (D-18) und zieht eine langsamere
Bewegung wieder heraus, während der Limiter die lauten Phasen kappt — aus rhythmischem Drive wird
rhythmisches Pumpen. Falls der Hörtest das bestätigt, ist die Antwort diese Regel und **keine** Änderung am
Autogain: das Autogain macht das Richtige.

**Grundsatz für alle Kopplungen und Dämpfungen** (D-48): Ein Faktor oder Offset wirkt auf den
**quantisierten Index**, nicht auf den fertigen Wert. Der Wert bleibt damit immer innerhalb der in 5.2
dokumentierten Range und fällt nie unter deren Minimum. `Gate-Depth × 0.6` skaliert also den Index zum
unteren Rand der Range 35–85 % hin; `Noise-Level −4 dB` wird auf einer 16-dB-Range in ein Viertel der
Indexschritte umgerechnet.

Vorrang: 7.4 ist die spezifische Regel. Für Paare, die hier bereits behandelt sind (Noise/Reverb,
Distortion/Gate), greift 7.7 **nicht** zusätzlich (D-11).

### 7.5 Rate-Gewichte und -Verwandtschaft

Rate-Gewichte (alle Shaper): 1/4 = 30, 1/8 = 30, 1/2 = 12, 1/16 = 12, 1/4D = 5, 1/8D = 5, 1/4T = 3, 1/8T = 3; 1 Takt, 2 Takte, 4 Takte = 0 — nur von Hand erreichbar, der Generator zieht sie nie, jeder Seed klingt wie vorher (D-134).

**Höchstens zwei Raten pro Rezept** (D-127, Generator-Version 5). „Erster" Shaper = Reihenfolge der
Modultabelle, nicht Kettenposition; seit Version 5 zählt **jedes aktive Modul mit Shaper**, also alle bis
auf Time und Glue.

1. Der erste Shaper würfelt die **Basisrate**.
2. **Einmal pro Rezept** wird eine **Abweichung** gezogen: doppelt oder halb, je 50 %.
3. Jeder weitere Shaper nimmt mit 70 % die Basis und mit 30 % genau diese eine Abweichung — jeder mit
   eigenem Zug, und immer auf den ersten bezogen, nie auf den vorigen (D-38 behält diese Hälfte).

Damit enthält ein Rezept die Basis und höchstens eine zweite Rate, **unabhängig davon, wie viele Shaper
laufen**. Die alte Regel (70/15/15 mit einer eigenen Abweichung je Shaper) war für zwei bis drei Shaper
gedacht; bei elf wichen im Mittel 3.3 ab, und drei gleichzeitige Raten sind Unruhe statt Groove.

**Die Filter-Ausnahme aus D-13 entfällt.** Sie zählte den Filter nur mit Sweep > 0, weil eine unhörbare
Rate keine Ankerrate sein soll. Seit jedes Modul eine Kurve hat, die auf ihre Tiefe wartet, muss die
Verwandtschaft für die Tiefe gelten, die der Nutzer **später** aufdreht — eine Rate, die beim Drehen an
einem Regler hörbar wird und zu nichts passt, wäre genau der Fehler, den die Regel verhindern soll.

Doppelt/halb bleibt in derselben Familie (1/4D → 1/8D, 1/4T → 1/8T); fällt das Ergebnis aus der
Rate-Liste, wird auf den nächsten Listenwert geclampt. Nie punktiert gegen gerade. Chaos hebt diese Regel auf.

### 7.6 Kontrast-Regel

Mindestens ein aktives Modul (außer Glue) muss eine Intensität < 40 % haben. Intensität = Mittelwert aus
normiertem Mix und normiertem Kennwert, jeweils innerhalb seiner Randomizer-Range (D-10):

| Modul | Kennwert | Besonderheit |
|---|---|---|
| Time | Length (lang = intensiv) | Mix fix 100 % → Intensität = 0.5 + 0.5 × Length, praktisch nie Kandidat |
| Gate | Depth | |
| Filter | Cutoff-Reichweite | kein Mix. Intensität = 0.5 × Reichweite + 0.25 × Resonance + 0.25 × Sweep (D-51). Reichweite: LP = Abstand des Cutoffs unter 20 kHz in Oktaven, HP = Abstand über 20 Hz, beide durch 10 Oktaven normiert und auf 0–1 begrenzt; BP = 0.6 × BP blend, weil ein zahmer Bandpass nicht so stark zählen darf wie ein voller (D-73) |
| Character | Drive | |
| Distortion | Drive · bei **Bitcrush** stattdessen Bits und Downsample-Rate | Bitcrush: Intensität = 0.5 × Zerstörung + 0.25 × Mix + 0.25 × Drive, wobei Zerstörung = 0.5 × (1 − Bits-Anteil) + 0.5 × Rate-Anteil. Drive ist für Bitcrush fast bedeutungslos (D-53) |
| Noise | Level | Mix fix 100 % → Intensität = normiertes Level |
| Space | Pan amount | |
| Modulation | Depth | |
| Delay | Feedback | |
| Reverb | Decay (innerhalb der Typ-Range) | |

Wenn nach dem Würfeln keins darunter liegt, wird das Modul mit der geringsten Intensität auf 35 % skaliert:
Mix **und** Kennwert werden mit demselben Faktor zu ihrem Range-Anfang hin skaliert, bis die Intensität 35 %
erreicht.

Die Regel ist eine **Soll-Regel** (D-37). Sie greift nur, wenn mindestens **zwei** Nicht-Glue-Module aktiv
sind, und nur für Module, die 35 % überhaupt erreichen können. Time kann es nicht, weil sein Mix bei 100 %
festliegt und seine Intensität nie unter 50 % fällt. Ein Filter kann es nur, wenn schon seine
Cutoff-Reichweite allein unter der Schwelle liegt: die Reichweite lässt sich nicht in eine Richtung
skalieren, weil ein tieferer Tiefpass-Cutoff den Eingriff *verstärkt* statt ihn zu senken (D-51). Der
Skalierungsfaktor rechnet deshalb über dem nicht skalierbaren Sockel: `f = (0.35 − Sockel) / (Intensität − Sockel)`. Ist kein Modul erreichbar, wird die Regel übersprungen
und das Recipe bleibt unverändert. Das ist ein gültiges Ergebnis, kein Fehler. Sie ist der letzte Schritt
in 4.3 und wird nicht erneut geprüft.

### 7.7 Wahrnehmungs-Dämpfung

Paare, die um denselben Wahrnehmungsraum konkurrieren, dämpfen das zweite Modul um 30 % (Mix). „Zweites"
= das in der Kettenreihenfolge (Schritt 6) spätere Modul. Gilt für **Delay/Modulation** und
**Space/Modulation** und **Noise/Distortion**. Noise/Reverb und Distortion/Gate sind bereits in 7.4 geregelt
und werden hier nicht noch einmal gedämpft (D-11). Hat das zweite Modul keinen Mix-Regler (Noise), wird
stattdessen sein Level um 3 dB gesenkt.

Das Paar Noise/Distortion kam mit der eigenen Klasse für Noise dazu (D-45): vorher schloss die gemeinsame
Klasse Dreck die Kombination aus, jetzt ist sie möglich, und beide besetzen die oberen Mitten und Höhen.
Noise/Character bleibt bewusst ungedämpft — Bandsättigung mit Bandrauschen ist eine zusammengehörige Farbe,
und beide sind per Range mild.

---

## 8. Kettenreihenfolge

Wird pro Seed gewürfelt. Regeln:

1. **Glue ist immer letztes Glied.** Nicht verhandelbar.
2. Gesperrte Module behalten ihren absoluten Slot-Index. Ungesperrte füllen die freien Slots in gewürfelter
   Reihenfolge. Ist der Index größer als die neue Kettenlänge, wird das Modul hinten angehängt, vor Glue (D-26).
3. Time steht in Subtle/Rhythmic/Dirty **vor** Delay und Reverb. In Chaos darf es dahinter.
3a. Noise steht **nach** Distortion und nach Character (F-6). Rauschen erst addieren und dann verzerren
    macht es deutlich lauter und härter, als sein Level-Wert vermuten lässt. In Chaos entfällt die Regel.
4. Distortion und Filter: ihre relative Reihenfolge wird explizit gewürfelt (50/50) und im Recipe als
   Flag `distPreFilter` gespeichert, weil es klanglich stark auffällt.
5. Delay und Reverb: analog `delayPreReverb` (60 % pre).
6. **Pitch steht vor Distortion** (D-121). Verschobenes Material zu verzerren klingt besser als
   verzerrtes zu verschieben, und diese Hälfte der Regel gilt immer, egal wie Regel 4 ausgefallen ist.
   „Nach dem Filter" ist die zweite Hälfte und gilt **nur bei `distPreFilter == false`**: sonst steht
   Distortion schon vor Filter und Pitch vor Distortion, also Pitch ohnehin vor Filter — die Gegenforderung
   würde den Graphen zum Kreis schließen, und das paarweise Richten liefe nicht mehr zusammen.

**Die Regeln gewinnen, das Lock hält die Position nur, soweit es geht** (D-113, kehrt D-42 um). Beim
Shuffle in dieser Reihenfolge:

1. Gesperrte Module werden auf ihre gemerkte Position gesetzt.
2. Die ungesperrten füllen die freien Plätze in gewürfelter Reihenfolge. Ist ein gemerkter Index größer als
   die neue Kettenlänge, wird das Modul hinten angehängt, vor Glue (D-26).
3. Die Regeln 1 bis 5 laufen darüber, wie über jede andere Reihenfolge. Verletzt eine gesperrte Position
   eine Regel, **wird sie verschoben**.

**Seit D-137 hat das Lock das letzte Wort über seinen Platz.** Die drei Schritte oben laufen weiter im
Generator, aber danach setzt `overrides::applyOrder` jedes gesperrte oder eingesetzte Modul auf den Platz, den
sein Schloss hält (`ModuleOverride::place`, gezählt von oben ohne Glue) — auch gegen eine Regel und gegen
eine von Hand gezogene Reihenfolge. Die übrigen Module behalten ihre Reihenfolge untereinander und füllen die
Plätze darum. Ist die neue Kette kürzer als der gehaltene Platz, steht das Modul an ihrem Ende; der Platz
wird dabei **nicht vergessen**, beim nächsten längeren Wurf steht es wieder dort. Gesetzt wird der Platz beim
Sperren und Einsetzen (wo das Modul gerade steht) und bei jedem Ziehen (für alle gesperrten neu).

**Der Grund:** ein Lock ist eine Bitte, keine Garantie über die Kette hinweg. Wer Time auf Platz 5 sperrt
und danach Delay und Reverb auf 3 und 4 bekommt, hat „Time vor Raum" verletzt — und diese Regel existiert,
weil das Ergebnis sonst meistens schlecht klingt.

**Zwei Stufen, und das ist der Unterschied zwischen „lass das so" und „ich will das so":**

| | Hält die Position | Gegen die Regeln |
|---|---|---|
| **Lock** | wenn möglich | nein, die Regel verschiebt |
| **Manuelles Verschieben** (Positions-Override) | immer | ja, die ausdrückliche Handlung schlägt die Regel |

**Wird eine gesperrte Position verschoben, zeigt die GUI das an** — sie korrigiert nicht still. Ein
Schloss, das wortlos etwas anderes tut, als es verspricht, ist schlimmer als keines.

Die Flags `distPreFilter` und `delayPreReverb` werden in jedem Fall gewürfelt und gespeichert. Regel 1
bleibt unberührt: Glue ist letztes Glied, ein Lock auf seine Position wird ignoriert.

Die Reihenfolge ist Teil des Recipes und damit Teil des Seeds. Manuelles Umsortieren ist ein Override.

---

## 9. Amount, Mix und Modul-Mix

Drei Ebenen:

| Regler | Wirkt auf | Speicherort |
|---|---|---|
| Modul-Mix | ein Modul, parallel um dieses Modul | Recipe (gewürfelt) bzw. Override |
| Amount | alle Seed-Werte, skaliert zu Neutralwerten | Projekt-State, nicht im Seed |
| Global Mix | ganze Kette, parallel um alles | Projekt-State, nicht im Seed |

### 9.1 Amount interpoliert zu Neutralwerten

```
effektiv = lerp(neutral, wert, amount)
```

Jeder Parameter fällt in genau **eine von drei Klassen** (D-61). Die Zählwerte stehen dabei, damit beim
Lesen sichtbar ist, dass die Tabelle vollständig ist: von 45 gerangeten Parametern sind **26 skaliert,
6 unverändert, 13 wirkungslos**. Die beiden neuen sind Pitch Detune und Pitch Mix (D-121); Pitch Semitones
ist eine Auswahl und hat deshalb keinen Neutralwert. Auswahlparameter (Type, Shape, Rate-Liste, Ping-pong …) haben keinen
Neutralwert, sie sind Indizes in eine Liste.

| Klasse | Verhalten bei Amount → 0 | Parameter | Anzahl |
|---|---|---|---|
| **skaliert** | interpoliert zum Neutralwert | Mix aller Module → 0 · **Pitch Detune → 0** · Gate Depth → 0 · Filter Cutoff LP → 20 kHz, HP → 20 Hz, **BP über Ausgangsgewichte, siehe unten** · Filter Resonance → Q 0.7 · Filter Sweep → 0 · **Filter BP blend → 0** · Character/Distortion Drive → 0 dB · Character Age → 0 · **Tone → 0** (Character, Distortion, Noise) · Noise Level → −80 dB · Space Pan amt → 0 · **Space Width → 100 %** · Modulation Depth → 0 · Modulation Feedback → 0 · Delay Feedback → 0 | 26 |
| **unverändert** | bleibt stehen | RingMod-Freq · Noise Density · Modulation Rate free · Reverb Size, Decay, Predelay. Dazu alle Notenwerte und Positionen, die als Auswahl gespeichert sind: Rate, Time, Position, Length, Every, Swing | 6 |
| **wirkungslos bei Neutral** | braucht keinen Neutralwert, weil der modulierte Parameter schon auf 0 steht | Gate Smooth, Curve, Duty · Filter Curve, Duty · Noise Follow · Space Phase, Curve, Duty · Modulation Spread · Delay Lo cut, Hi cut · Reverb Damping | 13 |

Drei Werte, die in der ersten Fassung dieser Tabelle fehlten oder falsch waren (D-61):

- **Tone ist bei 0 neutral, nicht in der Range-Mitte.** Tone ist ein Tilt um 1 kHz; 0 heißt flach. Bei
  Distortion mit −6…+3 wäre die Mitte −1.5, also eine Absenkung.
- **Space Width ist bei 100 % neutral.** Width 0 bedeutet Mono und damit den stärksten Eingriff, den das
  Modul kann. Wörtlich nach der alten Tabelle wäre Amount 0 ein Mono-Schalter gewesen.
- **Ein Bandpass wird durch Verschieben des Cutoffs nie neutral** (D-62). Er ist an jedem Cutoff ein
  Bandpass. Stattdessen nutzt Amount die Identität des SVF: für `k = 1/Q` gilt exakt
  `hp + k·bp + lp = Eingang`, der Eingang ist also eine Linearkombination der eigenen Filterausgänge.
  Amount interpoliert die Ausgangsgewichte vom reinen Typ — `(0,1,0)` für BP — nach `(1, k, 1)`, was den
  Eingang bitgenau rekonstruiert. Das ist **kein Parallelpfad**, sondern eine andere Gewichtung derselben
  Zustandsvariablen; es gibt nichts, was kammfiltern könnte, und 9.3 bleibt gewahrt. Der Mechanismus gilt
  für alle drei Typen, damit Amount 0 überall exakt neutral ist und nicht nur fast.
  Seit D-73 ist derselbe Mechanismus auch als **Recipe-Parameter** greifbar: der BP blend steht in dieser
  Tabelle als skaliert mit Neutralwert 0 und ist der einzige Griff, den Amount an einem Typ ohne neutrale
  Grenzfrequenz hat. Der Wert, den der Applier ausrechnet, enthält Amount also bereits; der Filter darf ihn
  kein zweites Mal damit multiplizieren.

Glue hat keinen Seed-Parameter (D-08); Amount berührt es nicht. Limiter und Autogain laufen bei jedem
Amount, auch bei 0 — sie sind ein Sicherheitsnetz, kein Effekt.

Zeit- und Raumgrößen skalieren nicht. Amount wirkt auch auf manuelle Overrides („skaliert alles").

Sonderfälle (D-27): Time-Mix folgt Amount trotz des festen 100 %-Werts (bei 50 % also halb dry — bewusst
einfach und vorhersehbar). Noise-Level interpoliert in dB gegen −∞ mit Floor −80 dB. Cutoff interpoliert
logarithmisch.

### 9.2 Anzeige

Der Knob zeigt den gesetzten Wert; ein dünner Ring außen zeigt den nach Amount wirksamen Wert.
Dreht der Nutzer bei Amount < 100 % einen Regler, wird der **gesetzte** Wert als Override gespeichert,
nicht der skalierte.

**Im gebauten Panel ist es kein Ring, sondern ein Streifen.** Die Modulparameter sind Slider geworden, nicht
Knobs (12.4), und ein Ring um einen Slider gibt es nicht. Die Anzeige ist deshalb ein dünner Balken über der
Spur, der dort endet, wo der Wert nach Amount noch ankommt, mit einem kurzen Strich als Markierung. Die
Aussage ist dieselbe: **der Kopf sagt, was gesetzt wurde, der Streifen sagt, was das Audio erreicht.**

Gezeichnet wird er nur, wenn die beiden auseinanderliegen — bei Amount 100 % sieht das Panel aus wie ohne
ihn. Der wirksame Wert kommt aus `RecipeApplier`, derselben Klasse, die die Kette fragt; die Regel aus 9.1
ein zweites Mal in der GUI nachzubauen hieße, zwei Fassungen davon zu pflegen.

**Auswahlparameter und Time-Slots tragen keinen Streifen.** Ein Auswahlparameter ist ein Index in eine
Liste und hat keinen Neutralwert; jede Slot-Einstellung steht in 9.1 in der Klasse „unverändert".

### 9.3 Module ohne Mix-Regler

Filter und Glue. Grund: paralleler Dry-Pfad um ein Filter erzeugt Kammfilter-Färbung. Filter regelt
seine Intensität über Cutoff/Resonance/Sweep, Glue über Width.

### 9.4 Latenzkompensation im Dry-Pfad

**Jedes Modul meldet seine eigene Latenz, und die Kette verzögert den modul-eigenen Dry-Pfad um genau
diesen Betrag** (D-85). Die Summe über alle **registrierten** Module — nicht nur die aktiven — wird als
konstante Plugin-Latenz gemeldet, und der globale Dry-Pfad wird um genau diese Summe verzögert.

Die Modul-Latenz ist konstant für eine Samplerate und hängt **nicht** davon ab, was der Seed gewürfelt hat:
Characters Tape-Delayline läuft bei jedem Typ und bei Age 0, sonst schwankte die gemeldete Plugin-Latenz mit
dem Seed. Latenz haben derzeit Glue (1 ms Limiter-Lookahead) und Character (3 ms Tape), dazu ab Phase 5 der
Oversampler der Distortion.

Die frühere Sonderlösung — „für Distortion mischt die Chain innerhalb des oversampelten Pfads" — entfällt.
Sie löste denselben Fall für genau ein Modul; die allgemeine Regel löst ihn für alle, auch für die, die
später dazukommen. Ohne sie ist eine Mischung aus verzögertem Wet und unverzögertem Dry ein Kammfilter:
gemessen 240 dB Spreizung im Spektrum gegen 2.6·10⁻⁶ dB mit Kompensation. 
Die gemeldete Latenz ist ganzzahlig, die echte des FIR ist es nicht: JUCEs zweistufiger Equiripple liegt bei
**59.5 Samples**. Der halbe Sample wird **nicht** ausgeglichen (D-90). Er erzeugt keinen Kammfilter — die
erste Auslöschung läge bei der Samplerate selbst —, sondern eine leichte Höhenneigung von rund −0.5 dB bei
10 kHz. Ihn mit einem Allpass zu begradigen würde oben eigene Phasenfehler einhandeln, also bleibt er stehen
und ist hier benannt.

Ist Distortion inaktiv, steht das Modul trotzdem in der Kette, direkt vor Glue, mit der Identität als
Kennlinie (D-17). Es *muss* dort stehen, weil seine Latenz in der Summe gezählt wird: ein Modul, dessen
Latenz gemeldet, dessen Pfad aber übersprungen wird, meldet eine Verzögerung, die es nicht gibt, und der
globale Dry-Pfad liefe dem Wet voraus.

---

## 10. Overrides, Locks, Sharing

### 10.1 Datenmodell

```json
{
  "version": 2,
  "seed": "V2-K7M3-QXE",
  "overrides": {
    "order": ["time","gate","filter","delay","glue"],
    "modules": {
      "filter": { "locked": true, "params": { "cutoff": 840 } },
      "reverb": { "removed": true, "locked": true },
      "noise":  { "added": true,  "locked": true }
    }
  }
}
```

Overrides enthalten nur Abweichungen. Der Basis-Seed bleibt immer erhalten. `version` ist die Schema-Version
des State-Chunks; die Generator-Version steht im Seed-String (D-29.5).

**Die fünf Performance-Regler stehen nicht mehr hier** (Schema-Version 2, D-80). Sie sind
`AudioProcessorParameter`, der Host speichert und stellt sie selbst wieder her. Eine zweite Kopie im Chunk
hätte das Ergebnis davon abhängig gemacht, ob ein Host erst die Parameter oder erst den Chunk einspielt, und
das ist pro Host verschieden. Ein Chunk der Version 1 lädt weiter; seine `amount`-, `globalMix`-, `inGain`-,
`outGain`- und `width`-Felder werden wie jedes unbekannte Feld ignoriert.

### 10.2 Verhalten beim erneuten Shuffle

| Nutzeraktion vorher | Beim nächsten Shuffle |
|---|---|
| Modul manuell hinzugefügt | bleibt, implizit gelockt, **mit seinen Werten** (D-134) |
| Modul manuell entfernt | **darf wieder vorkommen**: Entfernen gilt nur für das aktuelle Ergebnis (D-142). Innerhalb desselben Seeds bleibt es draußen |
| Reihenfolge von Hand gezogen (Modul ungelockt) | wird neu gewürfelt; nur gesperrte Module behalten ihren Platz (D-142) |
| Parameter editiert (Modul ungelockt) | Modul wird neu gewürfelt, Override verfällt |
| Modul explizit gelockt | wird **nicht neu gewürfelt**: bleibt in der Kette, an dem Platz, den der Nutzer ihm gegeben hat (auch per Ziehen, D-137), und behält **alles, was es spielt**: Typ, Modus, jede Auswahl, Slots, Rate, jeden Wert (D-135). Verschieben und Bearbeiten bleiben erlaubt und werden gehalten (D-142) |
| Bypass | ist kein Override, wird beim Shuffle aufgehoben |

Implizite Locks werden in der GUI gedämpft dargestellt und sind mit einem Klick lösbar. „Unlock all"
hebt alle Locks auf, löscht aber keine Overrides.

**Was ein Lock hält und was nicht** (D-112). Der Generator würfelt die Parameter **jedes** aktiven Moduls
aus dem Seed neu; ein Lock ändert daran nichts. Es hält die **Zugehörigkeit** (das Modul bleibt drin) und
die **Position** (soweit die Regeln aus 8 es zulassen). Die **Werte** hält es nur, wenn sie als Override
gespeichert sind.

Daraus folgt eine Pflicht für die GUI: **wer ein Lock setzt, schreibt die aktuellen Werte des Moduls in
`Overrides::params`.** Sonst verspricht das Schloss etwas, das es nicht hält — beim nächsten Shuffle stünde
das Modul zwar noch da, klänge aber anders.

**Ein Shuffle behält den Modus** (D-134). Der nächste Seed wird aus dem aktuellen abgeleitet (D-76), und
die beiden Modus-Bits bleiben dabei stehen: welche Module erscheinen dürfen, entscheidet der Modus, und den
wählt nur der Nutzer (Stil-Schalter, `setMode`).

**Das Rack zeigt, was spielt** (D-137): die Variantenzeile unter dem Modulnamen und die WET-Segmente lesen
das gespielte Rezept, nicht den Wurf des Seeds. Unter einem Schloss oder nach einer Handänderung sind das zwei
verschiedene Dinge.

**Ein Lock hält das ganze Modul, jederzeit** (D-135). Jedes gesperrte oder von Hand eingesetzte Modul trägt
nach jeder Änderung den vollständigen Satz seiner Werte im Override (`overrides::holdLocks`, aufgerufen in
`refreshRecipe`). Damit kann nichts, was den Seed später bewegt — Shuffle, Stil-Wechsel — einen Teil davon neu
würfeln. RESET und der Doppelklick auf einen Wert setzen ein gesperrtes Modul auf das zurück, was der
**aktuelle** Seed würfelt, und das Schloss hält ab dann diesen Stand. Ein Seed-String trägt kein Schloss
(D-117), **lässt aber gesperrte Teile in Ruhe**: beim Laden eines Seeds behalten gesperrte, hinzugefügte und
entfernte Module ihren Override wie bei einem Shuffle (`overrides::forSeedLoad`, D-140). Ein Favorit speichert
die ganze Kette mit ihren Schlössern (`chain`) und kommt beim Laden so zurück, wie er gespeichert wurde.

**Was ein Lock hält, hält es vollständig** (D-134). Das Schloss schreibt alle Werte in den Override,
bei Time auch die **Anzahl der Slots** (`slots`), und `applyTo` setzt bei Time zuerst die Modi und dann
Länge und Rest — sonst wurde eine Länge unter dem Modus des neuen Seeds gekappt. Ein **manuell
hinzugefügtes** Modul trägt das implizite Lock (AUTO-LOCK in der GUI) und hält seine Werte genauso: beim
Shuffle werden sie in den Override geschrieben (`overrides::forShuffle`), bevor der Sub-Seed des neuen Seeds
etwas anderes würfeln kann.

**Ein Lock ändert die Auswahl nur, wenn es muss** (D-134). Der Generator wählt zuerst, als wäre nichts
gesperrt. Nur wenn dabei ein gesperrtes Modul fehlt — nach einem Shuffle der Normalfall —, wählt er neu mit
den gesperrten Modulen vorneweg; dann zählen sie gegen Budget und Max-Module. Ein Modul zu sperren, das schon
in der Kette ist, ändert am Rest also nichts. Die GUI zeigt das verbleibende Budget.

### 10.3 Limit ist Generator-Regel, nicht Nutzer-Regel

Der Nutzer darf manuell über Max-Module hinausgehen. Keine Sperre im Generator; das Rack hält fünf
Modul-Einschübe, mehr bietet das Menü „MODUL EINSETZEN" nicht an (12.4).

**Hinzufügen nimmt nichts heraus** (D-134). Der Generator erzeugt die Kette ohne die hinzugefügten Module
und setzt sie danach dazu (`RecipeGenerator::generate`, Schritt 10, über `drawModule`). Sie zählen nicht
gegen Ziel, Budget oder die Ein-Modul-pro-Klasse-Regel. Vorher wurden sie vor der Auswahl gesetzt, ihre Kosten
oder ihre Klasse verdrängten ein gezogenes Modul, und die Kopplungen verschoben die Werte der anderen — genau
das, was 10.5 ausschließt. Ihr Platz: der Slot, den sie vorher hatten, sonst vor Glue, so weit verschoben,
wie die Reihenfolgeregeln aus 8 es verlangen, die sie nennen. Nur das neue Modul bewegt sich.

### 10.4 Bypass vs. Remove

Bypass: Modul stumm, Werte und Position bleiben, Slot bleibt belegt. Bypass wird im Projekt-State
gespeichert, nie im Seed (D-29.4). Remove: Modul raus, Slot frei, das Modul ist nur noch über den
Plus-Button erreichbar (12.3). Beides undo-fähig.

**Bypass ist kein Override.** Es setzt kein implizites Lock, es überlebt keinen Shuffle, und der Generator
erfährt nichts davon — sonst wäre der nächste Wurf ein anderer, nur weil jemand verglichen hat. Geprüft
statt geglaubt: `overrides::locksFor` bekommt für ein stummes Modul keinen einzigen gesetzten Eintrag.

**Und es greift wirklich in der Kette, nicht nur in der Anzeige.** `applyTo` nimmt das Modul aus der
Reihenfolge; `ShuffleEngine` liefert danach bitgenau dasselbe wie eine Kette, in der das Modul nie stand.
Die naheliegende Fehlimplementierung — Bypass nur als Anzeigeflagge — ist als Mutationsprobe gefahren und
macht genau diese Prüfung rot.

**Zwei Bedienelemente, ein Zustand** (D-125): der Punkt im Tab (12.3) und der BYPASS-Knopf im Panel (12.4)
lesen und schreiben beide `Overrides::bypassed`. Der Punkt existiert, weil der Knopf im Panel erst ein
Aufklappen kostet; beim Hören will man drei Module durchprobieren, ohne dreimal ins Panel zu gehen.

### 10.5 Manuell hinzugefügte Module

Bekommen **den Wurf, den der Sub-Seed für dieses Modul ergibt**, nicht Werksdefaults. Der Sub-Seed
existiert immer: jeder Parameter zieht aus `subSeed(seed, moduleId, paramBase + index)`, also aus einer
reinen Funktion von Seed, Modul und Index, auch wenn der Generator das Modul nie aktiviert hat.

**Darauf werden die Kopplungen angewandt — aber nur auf das neue Modul** (D-111). Die Ratenbeschränkung
aus 7.5 und die Dämpfungen aus 7.4 und 7.7 gelten für das Hinzugefügte, als wäre es Teil des Wurfs
gewesen, und zwar gegen die Module, die **gerade aktiv sind**, einschließlich anderer manuell
hinzugefügter. Wer erst Delay und dann Reverb dazuholt, bekommt bei Reverb die Dämpfung durch Delay.

**Was dabei nicht passiert, und das ist Absicht: die bestehenden Module bleiben unverändert.** Die
Kopplungen sind eigentlich gegenseitig — würde man den Generator mit dem neuen Modul erneut laufen lassen,
verschöben sich auch die Werte der anderen. Das wäre technisch konsistenter und würde die Erwartung
brechen: wer ein Modul dazuholt, erwartet „das passt zum Rest", nicht „der Rest ordnet sich neu". **Ein
Klick auf Reverb darf nicht das Gate leiser machen.** Die Asymmetrie ist der Preis dafür und sie ist der
richtige.

**Und sie wird nicht zurückgerechnet.** Wird ein manuell hinzugefügtes Modul später wieder entfernt,
bleiben die Werte der anderen, wie sie sind. Es gibt keinen Rückweg, weil es keinen Hinweg gab — die
anderen wurden nie angefasst.

Der Re-Roll-Button im Panel würfelt nur dieses Modul neu (neuer `purpose`-Zähler pro Re-Roll, im Override
gespeichert, damit reproduzierbar).

### 10.6 Modified-Seed-Kodierung

`V1-K7M3-QXE*<base32>` — das Delta ist ein kompaktes Binärformat: Liste aus (moduleId:4bit,
paramId:4bit, value:quantisiert 8–12 bit) plus Order-Permutation plus Add/Remove-Bits. Ziel: typische
Edits unter 12 Zeichen. Genaues Bitlayout wird in Phase 7 festgelegt und in `docs/SEED_FORMAT.md`
dokumentiert.

---

## 11. Audio-technische Anforderungen

### 11.1 Determinismus

- Gleicher Seed, gleiche Samplerate, gleiche Songposition → bitidentisches Ergebnis.
- Einschränkung Noise (D-16): Noise-Samples sind deterministisch pro (Seed, Samplerate), aber **nicht**
  bitidentisch über Sampleraten hinweg; dort ist nur die spektrale Charakteristik identisch. Das
  Seed-Versprechen gilt für alles andere unverändert. Der Samplerate-Invarianz-Test prüft Noise deshalb mit
  Spektrum-Toleranz, nicht per Hash.
- Bei unterschiedlicher Samplerate: klanglich identisch (alle Zeiten in ms/Notenwerten, Filterkoeffizienten
  aus Frequenzen berechnet, Oversampling-Faktor konstant).
- Kein Zustand darf von der Blockgröße abhängen. Test: Rendern mit 64 und 4096 Samples pro Block muss
  identisch sein.

### 11.2 Konstante Latenz

`getLatencySamples()` liefert die **Summe über alle registrierten Module**, unabhängig davon, welche
aktiv sind (9.4, D-85) — heute Oversampler, Limiter-Lookahead und Characters Tape-Delayline. Wird nur in
`prepareToPlay` gesetzt. Die Distortion-Stufe läuft **immer** durch den
Oversampler, auch bypassed — dann mit Identity-Funktion.

### 11.3 Transport

- Läuft der Transport: Bar-Clock aus `AudioPlayHead::PositionInfo` (ppqPosition, bpm, timeSig).
- Steht der Transport: Fallback-Clock läuft mit letztem bekannten BPM ab Phase 0 weiter, Shaper hörbar,
  **Time-Modul geht auf Bypass** (es braucht die echte Songposition), mit 20 ms Ein-/Ausblende statt hartem
  Schnitt. Der Fallback-Zustand ist nicht deterministisch; das ist akzeptabel, weil bei stehendem Transport
  nicht gerendert wird (D-29.2).
- Loop-Sprünge: Ringbuffer des Time-Moduls wird nicht geleert (Slot-Grenzen werden aus PPQ berechnet).

### 11.4 Fahnen beim Shuffle

Bei Änderung der Kette laufen alte und neue Kette **parallel** für 300 ms (Equal-Power-Crossfade).
**Die zweite Kette läuft nur während des Crossfades, nicht dauerhaft** (D-97). Die alte Kette wird nach dem
Shuffle noch 300 ms weitergerechnet, damit Fahnen ausklingen; danach wird sie zurückgesetzt und ruht. Die
Spitzenlast ist damit doppelt, die **Dauerlast unverändert** — als Verhältnis gemessen, Faktor 2.00
zwischen Ruhe und laufendem Crossfade, bei 64 Samples und allen Effektmodulen der damaligen Kette (elf, ohne Pitch). Absolute Prozentzahlen stehen
hier bewusst nicht mehr: sie sind zwischen Sitzungen nicht vergleichbar (D-101).

Zwei Festlegungen zur Bauform, die daraus folgen:

- **Zeigertausch, keine Zustandskopie.** Die auslaufende Kette *ist* die alte, nicht ein Abbild von ihr. Die
  neue wird frisch aufgebaut, die alte läuft aus. Eine Kopie müsste jeden Filterzustand, jede Delayline und
  jeden Hüllkurvenfolger mitnehmen, und was dabei vergessen wird, hört man als Knacks.
- **Beide Puffer werden in `prepareToPlay` angelegt**, nicht beim Shuffle. Rund 4 MB liegen also immer
  bereit, auch wenn nur eine Kette rechnet. Das ist die richtige Seite des Kompromisses: Speicher ist
  billig, Allokation im Audio-Thread ist verboten (CLAUDE.md).

Dafür existieren zwei **komplette** Ketten A/B (alle Module inklusive Oversampler), nicht nur Delay und
Reverb — sonst würden Modul-Wechsel bei den übrigen Modulen klicken. CPU kurzzeitig 2×, Latenz beider Ketten
identisch (D-21). Danach wird die alte Kette zurückgesetzt.
**Ein zweiter Shuffle während eines laufenden Crossfades wird zurückgehalten**, bis dieser fertig ist, und
startet dann sofort (D-100). Es gibt keine dritte Kette; die auslaufende fallen zu lassen wäre ein Sprung um
bis zu 0.707 und damit lauter als der Knacks, den der Aufbau vermeidet. Das **erste** Rezept nach
`prepareToPlay` wird ohne Crossfade übernommen — vorher existiert kein Klang, der zu schützen wäre.

Optional: „Shuffle am nächsten Takt" — Shuffle wird geplant und beim Taktwechsel ausgeführt.

Parameteränderungen innerhalb eines Moduls werden mit ~20 ms geglättet (`juce::SmoothedValue`).

### 11.5 RT-Sicherheit

Keine Allokationen, Locks, Logging oder Dateizugriffe in `processBlock`. Alle Buffer in `prepareToPlay`
dimensioniert. Übergabe GUI → Audio über atomare Parameter bzw. lock-free `AbstractFifo`.
Recipe-Wechsel: Der Generator läuft im Message-Thread, das fertige Recipe wird als Pointer-Swap
(atomic) übergeben.

### 11.6 Denormals, Grenzen

`juce::ScopedNoDenormals` in `processBlock`. Alle Feedback-Pfade mit Clamp. Kein NaN darf den Ausgang
erreichen (Assert in Debug, Flush in Release).

### 11.7 Stereo

Plugin ist stereo-in/stereo-out. Mono-Eingang wird auf beide Kanäle dupliziert.

---

## 12. GUI

**Effekt-Rack** (D-133, ersetzt die Synthwave-Bühne ab 2026-11-17). Referenz ist der HTML-Prototyp
`ShuffleFX_Prototyp_Main.dc.html` aus dem Handoff `SHUFFLEFX_UI_REDESIGN.md` (beide außerhalb des Repos, in
`PB Inspect/design-ergebnisse/ShuffleFX`); bei Abweichungen zwischen Handoff-Text und Prototyp gilt der Prototyp.
`docs/ui-mockup.html` beschreibt die alte Optik und ist nur noch Geschichte. Fenster 960 × 626 px (D-22),
nicht resizable in v1. DSP, Parameter, Seed-Logik und Kette sind vom Redesign nicht berührt.

### 12.1 Aufbau

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ SHUFFLE//FX · [SEED-LCD][SEEDS] · Undo Redo · SUBTLE|RHYTHMIC|DIRTY|CHAOS · ALLE LÖSEN · SHUFFLE │ 56
├────────────┬─────────────────────────────────────────────────────────────────┤
│ MASTER     │ Einschub Modul 1 (80)                                            │
│ Signal     │ Einschub Modul 2 (80)                                            │
│ Pegel L/R  │ ...                                                              │
│ GLOBAL MIX │ [+ MODUL EINSETZEN] (36, nur bei weniger als 5 Modulen)          │
│ 4 Regler   │ GLUE (80, immer zuletzt)                                         │
├────────────┴─────────────────────────────────────────────────────────────────┤
│ KETTE n/5 · BUDGET x/y                           48,0 kHz · LATENZ n SMP · ms │ 26
└──────────────────────────────────────────────────────────────────────────────┘
```

| Bereich | x | y | w | h |
|---|---|---|---|---|
| Kopfleiste | 0 | 0 | 960 | 56 |
| Master-Spalte | 12 | 68 | 240 | 520 |
| Rack | 264 | 68 | 684 | 520 |
| Fußzeile | 0 | 600 | 960 | 26 |

Die Rechtecke kommen aus `gui::Layout`; ein Test hält sie fest. Jede Komponente malt sich selbst und prüft
Treffer gegen **dieselben** Rechtecke, die sie malt (öffentliche `…Bounds`-Funktionen), damit Bild und Maus
nicht auseinanderlaufen.

### 12.2 Kopfleiste

Logo „SHUFFLE//FX" mit „EFFEKT-RACK" darunter · Seed-LCD (150 × 34) direkt an der Taste **SEEDS** — beide
öffnen das Seed-Menü — mit dem Tag **EDIT**, sobald der modifizierte Seed vom Seed abweicht · Undo/Redo
(30 × 30) · Stil-Schalter mit vier Segmenten (ersetzt die frühere Aufklappliste; schreibt den Modus) ·
**ALLE LÖSEN** (cyan, nur aktiv, wenn etwas gesperrt ist) · **SHUFFLE** (Amber, Würfel). Eine deaktivierte
Taste meldet nichts. SHUFFLE löst beim Loslassen aus; ein gehaltener Shuffle (D-100) lässt sie heller leuchten.

### 12.3 Master-Spalte

Titel mit Legende IN/OUT · **Signal-Display** 212 × 84: Eingang grau, Ausgang amber, aus `ScopeTap` (128
vorzeichenbehaftete Spitzen je 256 Samples, Ein- und Ausgang über denselben Zähler, nur atomare Übergabe,
liest nur) · zwei Pegelketten L/R (22 Segmente, −48 bis 0 dBFS, die obersten drei rot) · **Global Mix**
(118 px) mit LCD darunter · Amount, Width, In Gain, Out Gain (44 px).

Alle fünf sind Host-Parameter. Bedienung (unverändert aus D-123):

| Geste | Wirkung |
|---|---|
| **Senkrecht ziehen** | Wert ändern, hoch ist mehr. 140 px = ganzer Weg, Global Mix 200 px. Waagerechte Bewegung ändert nichts. |
| **Shift** | Feinmodus, Faktor 5; Umschalten mitten im Zug springt nicht. |
| **Doppelklick** | Default des Host-Parameters. |
| **Rechtsklick** | Parametermenü des Hosts (Automation, MIDI-Learn), nicht unseres. |

Ein Zug ist **eine** Geste (`beginChangeGesture`/`endChangeGesture`). Der Winkel ist nur Darstellung,
270° von −135°; Zeiger und Wertbogen kommen aus derselben Rechnung. Bei den Gains beginnt der Bogen bei 0 dB.

### 12.4 Rack

Zwei Schienen, darin ein **Einschub pro Modul**: zuerst die Kette in der Reihenfolge des Seed-Rezepts, dann
die von Hand entfernten Module, dann der freie Slot (solange weniger als fünf Modul-Einschübe da sind), Glue
immer zuletzt. **Die Kette, nicht der Katalog** (D-124): Module außerhalb der Kette erscheinen nur im Menü
„MODUL EINSETZEN".

**Vier Formen eines Einschubs:**

| Form | Höhe | Inhalt |
|---|---|---|
| voll | 80 | Ohren mit Schrauben, Griff, Namensfeld (LED, Name, Status-Tag, Variante, WET-Segmente), bis zu vier Regler, Tastenblock Bypass · Sperren · Neu würfeln · Entfernen |
| Streifen | 30 | wenn ein anderes Modul offen ist: LED, Name, Variante, Mini-WET, Tag, „ÖFFNEN", Sperren, Bypass |
| offen | Rest | Kopf mit Name, Variante, Tag, „SLOT n · KLASSE X", Tasten RE-ROLL, LOCK, BYPASS, RESET, Einklappen; darunter **alle** Felder als Slider (3 Spalten) und rechts die Form oder bei Time Modus und Steps |
| entfernt | 80/30 | Lüftungsblende, durchgestrichener Name, „ENTFERNT · FLIEGT BEIM NÄCHSTEN SHUFFLE RAUS", Taste ZURÜCKHOLEN |

Ein Klick auf den Namen öffnet das Modul, ein zweiter klappt es ein; es ist immer nur eines offen. Hält das
Rack mehr Einschübe, als in 80 px passen (von Hand über fünf hinaus plus entfernte), werden alle zu Streifen.

**Auf der Frontplatte** stehen die ersten vier Felder des Moduls ohne die Form-Auswahl (die hat im offenen
Modul eigene Tasten). Time zeigt die Länge und Every seines ersten Slots und davor eine Reihe aus 16 Steps:
ein Takt in Sechzehnteln, leuchtend, wo ein Slot spielt (Position und Länge aus dem Rezept). Glue hat keine
gewürfelten Werte und sagt stattdessen, dass es über Width im Master gesteuert wird (D-114).

**Regler und Slider** zeigen den Wert (Amber, bei bipolaren Bereichen ab der Mitte), den **Zufallsbereich**,
aus dem der Generator zieht (Amber 28 % bzw. das Band), und reichen weiter als dieser (`delta::editRange`,
D-114). Ein Wert, den der Nutzer gesetzt hat und der vom Seed abweicht, bekommt den **Cyan-Punkt** und
cyanen Text — ein Lock allein setzt keinen Punkt, obwohl er die Werte speichert (10.2). Regler: senkrecht
ziehen, 140 px. Slider: Klick springt an die Stelle, dann ziehen; die Beschriftungszeile gehört zur
Trefferfläche. Doppelklick setzt den einen Wert auf den Seed zurück. Ein Zug ist ein Undo-Schritt
(`finishEdit`).

**Offenes Modul, Form:** Vorschau 214 × 104 über einen Takt (Form, Rate, Kurve aus dem Rezept) und acht
Formtasten (4 × 2) für die acht Shapes. **Time:** sechs Modustasten (3 × 2) für den ersten Slot und 16 Steps
(8 × 2); ein Klick auf einen Step, an dem ein Slot beginnen kann (kleine Marke darunter), setzt die Position
des ersten Slots. Die Slot-Felder (Modus, Position, Länge, Every, Accel/Brake nur bei Stutter/TapeStop,
Smooth) stehen links als Slider, jeder Slot ab einer neuen Zeile.

**Zustände, die sich unterscheiden müssen** (Priorität STUMM vor GESPERRT vor AUTO-LOCK):

| Zustand | Rahmen | LED | Tag | Regler |
|---|---|---|---|---|
| aktiv | – | an | – | normal |
| gesperrt (von Hand) | 1 px cyan durchgezogen | an | GESPERRT, cyan gefüllt | Schlosstaste leuchtet |
| automatisch gesperrt (von Hand hinzugefügt) | 1 px cyan gestrichelt | an | AUTO-LOCK, gestrichelt | Schlosstaste dunkel-cyan |
| stumm (Bypass) | – | aus | STUMM, grau | Zone 35 % und grau, Bypass-Taste gedrückt; WET bleibt sichtbar (10.4) |
| entfernt | – | – | – | Lüftungsblende (siehe oben) |

> **Abweichung vom Handoff, mit Grund.** Der Prototyp setzt ein Modul nach jeder Handänderung auf
> AUTO-LOCK. Das wäre eine Änderung der Override-Regeln (10.2: von Hand gesetzte Werte verfallen beim Shuffle,
> wenn das Modul nicht gesperrt ist), und das Redesign ändert die Logik nicht. AUTO-LOCK zeigt deshalb den
> impliziten Lock, den es heute gibt: ein von Hand hinzugefügtes Modul. Handänderungen zeigen der Cyan-Punkt
> und EDIT am Seed-LCD.

**Bypass:** Taste auf der Platte, im Streifen und BYPASS im offenen Modul — drei Anzeigen von
`Overrides::bypassed`, ein Test hält das fest (D-125). Glue hat kein Schloss, kein Kreuz und keinen Griff:
es ist immer das letzte Glied.

**Umsortieren** durch Ziehen am ganzen linken Block eines Einschubs — Griff und Namensfeld — oder am
Namen eines schmalen Streifens (D-137): der Einschub folgt der Maus mit großem Schatten und Amber-Rand, sein
alter Platz bleibt als leerer Schacht stehen, eine Amber-Linie zeigt das Ziel. Über der Fläche wird der
Zeiger zur greifenden Hand. Ein Druck auf den Namen ohne Bewegung (unter 5 px) ist ein Klick und öffnet den
Einschub wie bisher. Das Ziel ergibt sich aus den Mitten der Einschübe, nicht aus einem festen Raster. Gemeldet wird ein Einfügepunkt in der Kette (`overrides::reorder`); Glue bleibt unten.

**Freier Slot** öffnet „MODUL EINSETZEN" (432 breit, Fenster 55 % abgedunkelt): elf Module in zwei Spalten
mit Farbpunkt und Kurzbeschreibung; was schon im Rack ist, ist gesperrt und trägt IN KETTE; bei fünf
Modul-Einschüben ist alles gesperrt. Ein neues Modul kommt vor Glue und mit den Werten seines Sub-Seeds (10.5).

### 12.5 Seed-Menü

Popover unter dem Seed-LCD (304 breit): Feld „SEED EINGEBEN ODER EINFÜGEN" mit LADEN (Enter geht auch),
**SEED KOPIEREN** (kopiert den modifizierten Seed — ohne Änderungen ist das der Seed selbst — und zeigt kurz
KOPIERT). Ein **Namensfeld** mit **SPEICHERN** legt den aktuellen Stand (modifizierter Seed) als Favorit
unter diesem Namen ab, ohne Namen unter dem Seed selbst; ein vorhandener Name wird ersetzt. **EXPORT** schreibt
eine Preset-Datei, **IMPORT** liest eine (D-134, siehe 13a). Reiter **VERLAUF n/50** und
**FAVORITEN n**, Zeilen 28 hoch, der aktuelle Seed amber hinterlegt, Stil der Zeile rechts, Stern pro Zeile.
Ungültige Eingabe wird rot markiert und nicht übernommen. Ein Klick außerhalb schließt das Menü.

Verlauf = die letzten 50 Zeilen aus `history.jsonl`, also global über alle Instanzen; beide Listen werden
beim Öffnen gelesen (D-118). Ein Favorit, der per Stern an einer Zeile entsteht, heißt wie sein Seed. Undo/Redo ist davon
getrennt: pro Instanz, Seeds und Overrides, nur zur Laufzeit (D-25).

### 12.6 Theme

Tokens in `gui/Theme.h` (Handoff Abschnitt 2), Zeichen-Rezepte in `gui/Paint.*` (Frontplatte, Schiene,
Schraube, Regler, LED, Tasten, Displays, Segmente, Icons). Grund #0C0D0F, Frontplatten #393C42 → #1E2024 mit
Glanz, Bürststrich und Fase, Signal **Amber #FFB224**, **Cyan #4CD4E0 nur für Sperren und Handänderungen**,
Rot #FF5A36 nur für die oberen Pegelsegmente. Jedes Modul hat seine Klassenfarbe (LED, Variante, WET, Form,
Steps).

Schriften als BinaryData (alle OFL, Lizenztexte in `assets/fonts`): **Barlow Condensed** 600/700/800 für
Namen, Labels und Tasten, **JetBrains Mono** für Seed, Werte, Tags und Fußzeile, **Archivo** für die
Kurzbeschreibungen im Menü (D-23, D-133). Größen sind CSS-Pixel (Em-Größe). Eckenrundungen: Platten 3 px,
Tasten 4 px, SHUFFLE und Menüs 6 px. Icons werden als `juce::Path` gezeichnet, auf dem 24er-Raster des
Prototyps. **Keine Emojis, keine Unicode-Symbole** in der GUI — Pfeile, Kreuze, Schlösser, Würfel und Stern
werden gezeichnet.

Animation mit 30 fps: Signal-Display, Pegel, Step- und Form-Playhead. Der Playhead läuft auf 120 BPM der
Editor-Uhr; er ist Anzeige, nicht der Takt des Hosts.

### 12.7 Sprache

**Englisch ist Standard, Deutsch wählbar** (D-136, Konvention aus FH Kit `I18N.md`). Die Wahl gilt für alle
Faderhaus-Plugins und steht in `%APPDATA%\Faderhaus\settings.json` unter `pluginLanguage` (`"en"` oder `"de"`,
andere Einträge bleiben stehen; solange es die Datei nicht gibt, wird die des alten Markenordners gelesen, D-139). **Gewählt wird nur in der Faderhaus-App** (Einstellungen → Plugin-Sprache, D-138);
das Plugin selbst hat keinen Umschalter mehr, die früheren Tasten **EN** / **DE** in der Fußzeile sind
entfallen. Ein offenes Fenster folgt einer Änderung der Datei innerhalb etwa einer Sekunde, weil der Editor
sie beobachtet (`pb::i18n::Listener`).

Alle Texte der Oberfläche liegen als `{ Schlüssel, Englisch, Deutsch }` in `src/i18n/Strings.cpp` und werden
über `pb::tr` geholt; `src/i18n/PbI18n.*` ist eine Kopie aus dem Kit. Begriffe, die in beiden Sprachen gleich
sind (SHUFFLE, SEED, LOCK, BYPASS, MIX, Parameternamen), bleiben Literale. Dezimalzahlen in Fußzeile und
Master haben im Deutschen ein Komma, im Englischen einen Punkt.

**Nicht übersetzt wird, was gespeichert ist:** Seed-Strings, Preset-Dateien, Parameter-IDs und die Schlüssel
der Overrides (`"Type"`, `"slot0.mode"`). Ein Projekt oder Preset aus der einen Sprache lädt in der anderen
unverändert. Die Texte in den Beispielen dieses Kapitels (LADEN, ÖFFNEN, MODUL EINSETZEN …) sind die
deutschen; die englischen stehen im Wörterbuch.

---

## 13. Persistenz

| Was | Wo | Format |
|---|---|---|
| Projekt-Zustand | State-Chunk (FL-Projekt) | JSON, siehe 10.1 |
| Favoriten | `~/Library/Application Support/ShuffleFX/favorites.json` | `[{name, seedString, created, chain}]`; `chain` = Projekt-State samt Locks, fehlt beim Stern im Verlauf (D-140) |
| History | `~/Library/Application Support/ShuffleFX/history.jsonl` | eine Zeile pro Shuffle, max. 500, älteste fallen weg |

Schreiben immer atomar (`.tmp` → rename). Beim Start Backup `favorites.backup.json`. Der Ordner wird über
`juce::File::userApplicationDataDirectory` aufgelöst, also `~/Library/Application Support/ShuffleFX`; auf
Windows wäre es `%APPDATA%\ShuffleFX`, ohne dass der Code etwas davon wissen muss (D-29.6).
`setStateInformation` muss aus dem JSON allein einen kompletten Zustand herstellen können (FL ruft es
bei Undo auf). Unbekannte Felder ignorieren, fehlende mit Defaults füllen, Versionsfeld prüfen.

---

## 13a. Preset-Dateien

Eine Preset-Datei (`.shufflefx`, UTF-8-JSON, `persist::Preset`) hält alles, was den Klang bestimmt, damit er
auf einem anderen Rechner gleich klingt (D-134):

- `chain`: dasselbe Dokument wie der Projekt-State (Seed, Locks, Änderungen, Reihenfolge, 13),
- `exactValues`: jeder gespeicherte Wert noch einmal als die 64 Bit seines `double` — der Projekt-State rundet
  auf sechs Nachkommastellen, ein Preset verspricht denselben Klang,
- `parameters`: die fünf Host-Parameter (Amount, Global Mix, In/Out Gain, Width). Im Projekt-State stehen sie
  nicht (D-80), ein Preset ohne sie klänge woanders anders,
- `chainOrder`: die gespielte Reihenfolge. Ein Lock fragt nach dem Slot im *vorigen* Rezept, und das gibt es
  auf dem anderen Rechner nicht; weicht die neu erzeugte Reihenfolge ab, wird diese als Hand-Reihenfolge
  gehalten.

Import über das Seeds-Menü (IMPORT): Kette laden, Host-Parameter als je eine Geste setzen, ein Undo-Schritt,
Eintrag im Verlauf. Eine Datei, die kein ShuffleFX-Preset ist oder aus einem neueren Format kommt, wird
abgelehnt und ändert nichts. Ein Test exportiert aus einer Kette mit Shuffles, Lock, Änderung und Hinzufügung
und vergleicht das Rezept nach dem Import in einer frischen Instanz Byte für Byte.

---

## 14. Tests

| Test | Was er prüft |
|---|---|
| Golden Seeds | 200 feste Seeds → Recipes → Vergleich mit `tests/golden/recipes_v1.json`. Bricht bei jeder Änderung an Generator-Logik. |
| Render-Determinismus | 10 Seeds, 8 Takte Testsignal, offline gerendert mit Block 64 und 4096 → Hash identisch. Zusätzlich zweimal hintereinander → identisch. |
| Samplerate-Invarianz | 44.1 vs. 48 kHz, Spektrum-Vergleich mit Toleranz. Noise wird ausschließlich spektral verglichen, nie per Hash (D-16). |
| Latenz-Konstanz | Latenz vor/nach Modul-Toggle identisch. |
| Limit-Regeln | 10 000 Seeds pro Modus: nie > MaxModule, nie zwei Module derselben Klasse (außer Raum), Budget nie überschritten, Glue immer letzter. Zusätzlich die Verteilungsstatistik: wie oft jedes Modul aktiv ist, wie sich die Modulanzahl verteilt, wie oft TapeStop und Scratch fallen. |
| Kontrast-Regel | 10 000 Seeds: Regel erfüllt **oder nachweislich unerfüllbar** (weniger als zwei Nicht-Glue-Module, oder kein Modul kann 35 % erreichen). Der Anteil der übersprungenen Fälle wird mitgezählt (D-37). |
| State-Roundtrip | State → JSON → State, byte-identisch. |
| pluginval | Level 10 bestanden, ohne Warnungen zu Allokation im Audio-Thread (D-120). |
| Modul-Unit-Tests | pro DSP-Modul: Impulsantwort plausibel, kein NaN, Reset leert Zustand. Bypass = bitidentisch Dry für alle Module außer Distortion; dort bleibt die Differenz zum Dry unter **−80 dBFS**, weil der Oversampler immer läuft (D-44). Die ursprünglich genannten −120 dBFS sind mit einem Float-Oversampler nicht erreichbar; das Kriterium ist −80 dBFS, gemessen −80.9 (D-90). |

---

## 15. Bewusst nicht in v1

MIDI-Trigger für Shuffle, externer Sidechain fürs Gate, resizable GUI, Auto-Shuffle pro Takt,
frei zeichenbare Kurven, Presets als `.vstpreset`.

(**macOS stand hier einmal** — als das Ziel noch Windows war. Seit D-01 ist macOS die Zielplattform,
siehe Abschnitt 2; der Eintrag war stehengeblieben.)

---

## 15a. Analyzer-Übergabe

Der Analyzer misst drei Bänder je Kanal am **Ausgang nach Glue** und übergibt sie **lock-free** an die GUI
(D-28, D-103). Ausführung: **sechs `std::atomic<float>`**, einmal pro Block geschrieben, `relaxed`.

**Kein FIFO.** Die GUI zeichnet 30 bis 60 Bilder pro Sekunde, der Audio-Thread erzeugt bei 512 Samples und
48 kHz rund 94 Werte pro Sekunde; ein FIFO zwänge die GUI, zwischen zwei Bildern Einträge zu lesen und
wegzuwerfen. Hier soll nichts nachgeholt werden — eine Wand zeigt den Jetzt-Zustand.

**Die Grenze, ab der das nicht mehr reicht:** sobald eine Anzeige die Bänder ins **Verhältnis** setzt,
müssen sie aus demselben Block stammen und brauchen einen **gemeinsamen Schnappschuss** — dann ist der
Dreifachpuffer aus 11.5 das Mittel, nicht ein FIFO. Bis dahin gibt es diese Zusage ausdrücklich nicht: die
sechs Werte können je rund 10 ms auseinanderstehen.

Einzelheiten in `docs/DSP_NOTES.md` 14.

---

## 16. Offene Punkte

- Maximale Wandhöhe vs. Knob-Position — nach dem GUI-Build am echten Bildschirm entscheiden. Die
  Waveform-Wände sind Stufe 2 des StageView und noch nicht gebaut.

**Erledigt und hier gestrichen:** das Bitlayout des Modified-Seed-Deltas steht in `docs/SEED_FORMAT.md`
(Phase 7, D-117). Die Bandaufteilung der Waveform-Wände ist mit D-28 entschieden und in 15a beschrieben.
