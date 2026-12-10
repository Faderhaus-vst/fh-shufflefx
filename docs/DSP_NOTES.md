# DSP_NOTES.md — Pflichtnotizen vor jedem DSP-Modul

Regel aus `CLAUDE.md` 1.1: Bevor Code für ein Effektmodul entsteht, bekommt es hier einen Abschnitt mit
(1) Was der Effekt tut, (2) klassischer Aufbau mit Signalfluss-Skizze, (3) genutzte Quellen,
(4) Fallstricke, (5) Testplan. Ohne Abschnitt kein Modul-Code.

Abschnitte werden in der Reihenfolge angelegt, in der die Module in `TASKS.md` gebaut werden.
Der erste Abschnitt ist die Recherche zu den beiden Referenz-Plugins (Phase 0).

Stand: 2026-09-09 · Web-Zugriff war vorhanden (Image-Line-Onlinehandbuch, Cableguys-Handbuch v3.6 als PDF).

---

## 0. Referenz-Plugins: Gross Beat und ShaperBox 3

Ziel dieses Abschnitts: Verhalten verstehen, nicht Code. Was übernehmen wir für ShuffleFX, was bewusst nicht.

### 0.1 Gross Beat (Image-Line)

**Was es tut.** Echtzeit-Manipulation von Position, Tonhöhe und Lautstärke eines Audiostreams. Das Audio
läuft in einen rollenden **2-Takt-Puffer**; zwei Hüllkurven pro Slot steuern, *woher* im Puffer gelesen
wird (Time-Mapping) und *wie laut* (Volume-Mapping). Es gibt je 36 Time- und 36 Volume-Slots, die live per
MIDI (ab C5) oder Automation umgeschaltet werden.

**Time-Mapping-Panel.** 4 Beats (1 Takt) breit, 8 Beats (2 Takte) hoch. Oben = Echtzeit („jetzt"),
nach unten = zurück in den Puffer. Daraus folgt die komplette Effektsemantik als Kurvensteigung:

| Kurvenverlauf | Ergebnis |
|---|---|
| Horizontal | normale Wiedergabe (100 %), zeitversetzt um den Y-Wert |
| Vertikaler Sprung | Sprung zurück/vor im Puffer (Repeat-Start) |
| Steigung = „Safety Line" (45° zum Beat-Raster) | Wiedergabe steht (0 %) — Basis für Tape-Stop |
| Steigung = „Reverse guides" | Reverse mit normaler Geschwindigkeit (−100 %) |
| Flach abfallend | langsamer + tiefer (HalfSpeed) |
| Ansteigend | schneller + höher |
| Treppe („Hold"/„Stairs") | Stutter: Grain wird gehalten und neu gestartet |

Die **Safety Line** markiert, wo im ersten Takt noch kein Audio im Puffer liegt — darunter kommt Stille.
Hüllkurven-Modi für Segmente: Single/Double curve, Alt single/double, Hold, Stairs, Smooth stairs, Pulse,
Half sine. Snap 1/16 bis 1/3 Beat. Tension-Handle pro Segment.

**Volume-Mapping.** Oben 100 %, unten 0 %. Glättung über **ATT 0–500 ms**, **REL 0–1000 ms**, **TNS
−100…+100 %** (Kurvenform). Eigener **Volume-Mix 0–100 %**.

**Time-Mix 0–100 %** ist bewusst *intern* (das Handbuch begründet: externer Host-Dry/Wet würde phasen).
Weitere Optionen: **Click reduction** (kurze Fades an Sprüngen), **Smoothing attack compensation** (gegen
Stille beim Neupositionieren), **Remove DC offset** beim Stopp, **HQ resampling** (Sinc-Interpolation),
Scratching-Clock (manuelles Ziehen = Time-Offset), **Hold delay** (Takt wiederholen, solange gedrückt).
Slot-Verhalten: Trigger-Sync und Position-Sync (1/4 bis 4 Beats, Slots starten am Raster bzw. steigen
mitten in die Hüllkurve ein), Hold (Last bar / Next bar), One-shot, Key-held.

**Was wir übernehmen (Time-Modul, Phase 6).**
- Rollender 2-Takt-Ringbuffer, Schreibzeiger aus der Songposition (PPQ), nicht aus Sample-Zählern.
- Ein Slot ist ein *Segment einer Time-Mapping-Kurve*. Unsere sechs Modi sind feste Kurven-Archetypen:
  Repeat = horizontale Segmente mit Rücksprüngen, Stutter = Treppe mit schrumpfenden Stufen,
  Reverse = Reverse-Guide-Steigung, HalfSpeed = halbe Steigung, TapeStop = Kurve, die in die
  Safety-Line-Steigung einläuft, Scratch = Hin-und-her-Bewegung des Lesezeigers.
- Click-Reduction als Crossfade an jeder Sprungstelle (unser Parameter „Smooth" 2–15 ms).
- Time-Mix bleibt intern und fest 100 % — aus demselben Grund wie im Original (Phasen).
- Hochwertige Interpolation am Lesezeiger (kubisch reicht für uns, kein Sinc).
- Slot-Start fest am Taktraster (entspricht Trigger-Sync = 1 Bar, Position-Sync aus).

**Was wir bewusst nicht übernehmen.**
- Frei zeichenbare Kurven, 36 Slots, MIDI-Umschaltung, Scratching-Clock, Hold-Delay-Button (DESIGN 15).
- Volume-Mapping (unser Gate-Modul deckt das ab, taktsynchron als Shaper).
- Pitch als eigenständiger Effekt; Pitch entsteht bei uns nur als Nebenwirkung von HalfSpeed/TapeStop.
- Verhalten „Slot mitten im Takt aktivieren" — unsere Slots werden aus dem Seed gesetzt, nie live getriggert.

### 0.2 ShaperBox 3 (Cableguys)

**Was es tut.** Effekt-Rack aus seriell geschalteten „Shapern" (Time, Pitch, Drive, Noise, Reverb,
Filter Core, Liquid, Crush, Volume, Pan, Width) plus Compressor und Oszilloskop als Tools. Jeder Shaper
hat einen **LFO-Wave-Editor**, dessen Kurve einen Parameter über die Zeit moduliert, und (außer Time und
Volume) einen Envelope-Follower. Reihenfolge per Drag im Shaper-Bar frei wählbar.

**Kurve (LFO Wave Editor).** Punkte mit drei Gewichten: *Hard* (Knick, kann klicken), *Medium* (leicht
verrundet, „instant jump ohne Klick"), *Soft* (weiche Kurve). Pens für Linien, Bögen, S-Kurven, die per
Klick wiederholt werden. Werkzeuge: Randomize, 2×/3× (Double-time), Shift links/rechts, Flip H/V.
**Smooth**-Regler: glättet die *resultierende* Modulation (Modulation Trace), nicht die gezeichneten Punkte;
bei hohen Raten mittelt es die Kurve komplett aus.

**Rate / Sync (LFO Settings).**
- LFO Mode *Bars/Beats*: Loop Length 1/128 bis 32 Takte, jeweils Triplet / Straight / Dotted;
  Schnellwahl 1/4, 1/2, 1 Bar.
- LFO Mode *Hertz*: 0,02 Hz bis 5,24 kHz, freilaufend, aber beim Start einmal auf die Songposition gesetzt.
- LFO Mode *Pitch*: Rate = MIDI-Notenfrequenz (Ringmod-artig).
- Trigger: *Sync* (Songposition), *MIDI* (Note startet Kurve neu), *Audio* (Transienten starten neu).
  Looping an/aus (1-Shot mit End-Marker).
- Pro Band eigene LFO-Einstellungen, optional gelinkt.

**Multiband.** Jeder Shaper 3 Bänder, Split-Slopes 6/12/24 dB, Solo pro Band, Mix pro Band.

**Mix-Semantik (wichtig für uns).** Pro Shaper ein Dry/Wet-Mix. Bei Volume/Pan/Width wirkt Mix wie ein
„Amount": Ergebnis ist identisch mit einer vertikal flacher gezogenen Kurve. Bei Filter/Drive/Crush/Time/
Reverb ist Dry/Wet ein echter Parallelpfad mit entsprechend drastischeren Effekten. Der **Master Mix**
skaliert intern *alle* Shaper-Mixe multiplikativ (100/50/20 % bei Master 50 % → 50/25/10 %).

**Einzelne Shaper (Parameter, die uns betreffen).**
- *TimeShaper*: Puffer, Kurve = Zeit-Offset (Y) über Zyklus (X). Time Range *Linked* (= LFO Length),
  *Beat* 1/2/4/8 Bars, *Fine* 2,5/10/20 ms (Wow, Vibrato, Chorus/Flanger). **Step Mode Smooth** = kleiner
  Fade-in vor jedem harten Sprung (Default), *Instant* = kann klicken. Diagonale Referenzlinie = Pufferstart;
  Kurve parallel zur Referenzlinie = Stopp, steiler = Reverse. Kein Smooth-Regler, kein Envelope-Follower.
- *VolumeShaper*: Kurve in **dB**, unten −∞, Mitte −6 dB, oben 0 dB. Trim ±24 dB. Anti-Click-Trigger-
  Smoothing 6 ms bei MIDI/Audio-Trigger.
- *FilterShaper Core*: LP/HP/BP/Notch/Peak, Flavor Clean oder Warm (Sallen-Key, mit Resonanz-Sättigung,
  Safe-Res), 6/12/24 dB, Cutoff 20,6 Hz–21,1 kHz, Stereo-Cutoff-Versatz ±60 Halbtöne, Zero-Delay-Feedback.
  Cutoff und Resonanz haben je eigenen LFO + Follower.
- *PanShaper*: Level-Pan (Pan-Law 0/3/4,5/6 dB oder Combined) gemischt mit Haas-Delay 0–40 ms.
- *WidthShaper*: moduliert **nur das Side-Signal**, 0 % mono, 100 % original, 200 % sehr breit; Gain-
  Kompensation. Mono-kompatibel per Konstruktion.
- *NoiseShaper*: >60 Noise-Samples (Noise/Organic/Analogue/Cymbal/Percussion), Level −∞…0 dB, Trim
  +12/−48 dB, Pitch ±24 Halbtöne, HP/LP-Filter (HP-Default 120 Hz), Envelope-Follower *Follow* oder
  *Duck*, Mono-Option. Einziger Shaper, der Signal *hinzufügt*.
- *DriveShaper*: Oversampling, 0,36 ms Latenz. Option **„Reserve DriveShaper Latency"**: Latenz wird immer
  gemeldet, damit Bypass nicht klickt — exakt unsere Konstante-Latenz-Regel.

**Was wir übernehmen (Shaper-Module Gate/Filter/Space, Clock).**
- Shape = Kurve über einen Zyklus 0–1, taktsynchron, mit Rate in Notenwerten inkl. Triplet/Dotted und
  Phasenversatz. Bei uns aus einer festen Bibliothek (DESIGN 6) mit Variation, als 256-Punkt-Tabelle.
- „Smooth" als Glättung der resultierenden Modulation (Tiefpass/Slew), Bereich als Anteil der Zykluslänge.
- Mix-Semantik: Für Gate und Space ist Modul-Mix effektiv ein Amount (flachere Kurve); die `ModuleChain`
  darf es trotzdem einheitlich als Dry/Wet mischen, weil das Ergebnis für reine Gain/Pan-Module identisch ist.
  Filter bekommt keinen Mix (Kammfilter) — deckt sich mit der Warnung im ShaperBox-Handbuch zu Haas/Phasen.
- Width nur über das Side-Signal (M/S) — mono-sicher. Pan als Level-Pan mit Pan-Law, **kein Haas**.
- Konstante Latenz durch „reservierten" Oversampler — genau wie ShaperBox' Reserve-Option, bei uns ohne Schalter.
- Volume-Kurve in dB denken (Gate-Depth als dB-Tiefe, nicht linear) — Entscheidung siehe DECISIONS D-20.
- Noise mit HP-Default um 120 Hz und Follower im Follow-Modus; Duck-Modus nicht.

**Was wir bewusst nicht übernehmen.**
- Frei zeichenbare Kurven, Pens, Punktgewichte (DESIGN 15: keine frei zeichenbaren Kurven).
- Multiband, Envelope-Follower als generelles Konzept (nur Noise hat einen), MIDI-/Audio-Trigger, 1-Shot.
- Freilaufende Hz-Raten für Shaper (nur Modulation hat „free 0.1–2 Hz").
- Pitch-, Liquid-, Crush-Shaper als eigene Konzepte (Bitcrush ist bei uns Distortion-Variante).
- Sallen-Key/„Warm"-Filter mit Selbstoszillation — wir nehmen SVF/TPT, Q ≤ 2,5, kein Self-Osc.
- Master-Mix als multiplikativer Offset aller Modul-Mixe. Unser **Global Mix** ist ein echter Parallelpfad
  um die ganze Kette, unser **Amount** interpoliert alle Werte zu Neutralwerten (DESIGN 9). Das ist ein
  bewusster Unterschied: ShaperBox' Master Mix würde Filter- und Time-Module phasen lassen.

### 0.3 Quellen

- Image-Line, FL Studio Online Manual: Gross Beat (Übersicht, Envelope Panel, Time Settings, Volume
  Settings, Main Options):
  https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Gross%20Beat.htm ·
  …/GrossBeat_EnvelopePanel.htm · …/GrossBeat_TimeSettings.htm · …/GrossBeat_VolumeSettings.htm ·
  …/GrossBeat_MainOptions.htm
- Cableguys, ShaperBox 3 Manual v3.6 (PDF): https://downloads.cableguys.com/Cableguys-ShaperBox-3-Manual.pdf
  — Seiten 10–11 (TimeShaper), 16–17 (NoiseShaper), 21–22 (FilterShaper Core), 25–28 (Volume/Pan/Width),
  37–42 (Wave Editor, LFO Settings), 45–46 (Multiband, Routing/Mixing), 61 (Latenz).
- Cableguys Produktseiten: https://www.cableguys.com/shaperbox · https://www.cableguys.com/timeshaper

---

*Weitere Abschnitte (Clock, Filter, Delay, Reverb, Glue, …) folgen jeweils unmittelbar vor der Implementierung
des Moduls in der zugehörigen Phase.*

---

## 1. Clock — Bar-Clock, Fallback-Clock, Swing

Vor dem Code, nach `CLAUDE.md` 1.1. Kein Effektmodul, aber die Grundlage aller Shaper und des Time-Moduls,
und der Ort, an dem Host-Eigenheiten ins Plugin lecken.

### 1.1 Was sie tut

Aus Sicht des Hörers: Gate, Filter-Sweep und Pan-Bewegung sitzen auf demselben Raster und schwingen mit
demselben Swing. Es gibt keine zweite Zeitbasis, in der ein Modul leicht daneben läuft. Springt der Host im
Takt zurück, springen alle Kurven gemeinsam. Startet man mitten im Takt, sitzen die Kurven sofort richtig,
ohne dass sich etwas „einfängt".

### 1.2 Wie sie aufgebaut ist

```
AudioPlayHead::PositionInfo   (einmal pro Block gelesen)
      │  ppqPosition · bpm · timeSignature · isPlaying · timeInSeconds
      ▼
  ┌───────────────┐   Transport läuft?  ──nein──►  Fallback-Akkumulator
  │  ppq am       │                                 (letztes BPM, läuft weiter)
  │  Blockanfang  │◄──ja───────────────────────────
  └───────┬───────┘
          │  ppqPerSample = bpm / 60 / sampleRate
          ▼
   warpedPpq(sample) = floor(q) + swungBeatPhase(frac(q), swing)     mit q = ppq(sample)
          │
          ├──► barPhase   = fmod(warpedPpq, barLengthInQuarters) / barLengthInQuarters
          ├──► cyclePhase = fmod(warpedPpq + offset, cycleInQuarters) / cycleInQuarters
          └──► sampleIndex (nur für Noise, D-16): einmal pro Block berechnet, im Block inkrementiert
```

**Alles wird aus `ppqPosition` abgeleitet, nichts aus einem laufenden Sample-Zähler.** Das ist die zentrale
Entscheidung, und sie löst drei Probleme auf einmal (siehe Fallstricke).

**Swing** als stückweise lineare Verzerrung der Beat-Phase (D-14). Gesucht ist die *Umkehrung*: soll das
Ereignis bei Phase 0.5 später klingen, muss die Clock an der späteren Zeitposition die Phase 0.5 liefern.

```cpp
// p ist die lineare Phase im Beat, 0..1. swing 0..0.18, 1.0 wäre Triolenposition.
double swungBeatPhase (double p, double swing)
{
    const double pivot = 0.5 + swing / 6.0;      // 1/3 Achtel = 1/6 Beat
    return p < pivot ? 0.5 * p / pivot
                     : 0.5 + 0.5 * (p - pivot) / (1.0 - pivot);
}
```

Stetig, streng monoton, bei `swing == 0` die Identität. Die Verzerrung sitzt auf der **Beat**-Phase, nicht
auf der Zyklusphase — dadurch gehen 1/16-Shaper konsistent mit, weil sie die verzerrte Position sehen.

Typische Parameterbereiche: BPM 20–999 (FL erlaubt viel), Taktart 1/1 bis 16/16, Blockgröße 16–8192.

### 1.3 Quellen

- JUCE 8, `juce::AudioPlayHead::PositionInfo` (Doku und Header `juce_AudioPlayHead.h`): welche Felder
  optional sind (`std::optional` für ppq, bpm, timeSignature) und dass sie pro Block gelten.
- Abschnitt 0 dieses Dokuments: Gross Beat leitet Slot-Grenzen aus der Songposition ab, ShaperBox rastet
  freilaufende Hz-LFOs beim Start einmal auf die Projektposition. Beides bestätigt „Position ist die
  Autorität, nicht der Zähler".
- FL-Studio-Handbuch, Tempo-Automation: das Tempo kann pro Tick automatisiert werden, ein Block sieht davon
  nur einen Wert.
- MPC-/FL-Swing-Konvention (100 % = Triole) für die Swing-Formel, siehe D-14.

### 1.4 Fallstricke

**Tempowechsel innerhalb eines Takts.** FL erlaubt Tempo-Automation. Der Host liefert pro Block **ein** BPM,
eine Rampe innerhalb des Blocks ist unsichtbar. Würde man die Phase durch Aufaddieren von `ppqPerSample`
fortschreiben, driftete sie bei jeder Tempoänderung weg und käme nie zurück. Weil `ppqPosition` jedes Mal
neu gelesen und die Phase daraus berechnet wird, ist der Fehler auf **einen Block** begrenzt und
selbstkorrigierend: innerhalb des Blocks wird mit dem Block-BPM linear interpoliert, am nächsten Blockanfang
sitzt die Phase wieder exakt. Bei 4096 Samples und einem Sprung von 120 auf 140 BPM ist der maximale Fehler
am Blockende rund 14 ms; bei 64 Samples unter 0,3 ms. Das ist der Preis dafür, dass VST3 pro Block nur einen
Tempowert kennt, und er ist nicht kleiner zu machen, ohne Tempo-Automation selbst zu lesen.

**Start mitten im Takt.** Drückt man bei Takt 3, Beat 2.5 auf Play, liefert der Host `ppqPosition = 9.5`.
Die Bar-Clock rastet sofort ein, weil die Phase `fmod(ppq, barLength)` ist und **kein** Zustand existiert,
der erst hochlaufen müsste. Ein Modell mit Zähler bräuchte hier eine Sonderbehandlung; dieses nicht. Genau
deshalb ist die ppq-Ableitung gewählt.

**Loop-Sprünge.** `ppqPosition` springt zurück, die Phase folgt im selben Block. Shaper springen mit, was
richtig ist. Der Ringbuffer des Time-Moduls wird nicht geleert (DESIGN 11.3), mit der in D-43 notierten
Einschränkung.

**Fehlende Felder.** `ppqPosition`, `bpm` und `timeSignature` sind in JUCE 8 `std::optional`. Fehlt das BPM,
wird das letzte bekannte benutzt,sonst 120. Fehlt die Taktart, 4/4. Fehlt `ppqPosition`, wird es aus
`timeInSeconds × bpm / 60` gerechnet. Fehlt beides, greift die Fallback-Clock. Kein Feld darf ungeprüft
dereferenziert werden — ein Host, der eines weglässt, würde das Plugin sonst abstürzen lassen.

**Unsinnige Werte.** BPM 0 oder negativ, Taktart-Zähler 0: alles kommt vor (Hosts beim Scannen, Bounce mit
gestopptem Transport). Alle Werte werden geklemmt, bevor gerechnet wird, sonst entstehen Inf und NaN, und
`fmod` mit 0 ist undefiniert.

**Genauigkeit.** `ppq` ist `double`. Bei einer Stunde bei 120 BPM sind das 7200 Viertel; die
Double-Auflösung liegt dort bei etwa 1e-12 Viertel, also weit unter einem Sample. Kein Problem. `float` wäre
eines: bei 7200 Vierteln wäre die Auflösung rund 0,0005 Viertel, also etwa 1 ms.

**Blockgrößen-Unabhängigkeit.** Nichts im Zustand hängt von der Blockgröße ab (CLAUDE.md). Der einzige
Zustand ist der Fallback-Akkumulator, und der läuft nur bei stehendem Transport, wo nicht gerendert wird.

**Swing-Stetigkeit.** Eine unstetige Warp-Funktion ließe Shaper an der Beat-Grenze springen. Die Formel ist
stetig und streng monoton; beides ist testbar und wird getestet.

**Denormals.** Die Clock rechnet in `double` und ohne Rückkopplung, hier entstehen keine.

### 1.5 Wie sie getestet wird

- **Blockgrößen-Unabhängigkeit:** dieselbe Songstrecke mit 64 und 4096 Samples pro Block durchlaufen, die
  Phase an gleichen ppq-Positionen vergleichen. Muss identisch sein.
- **Einrasten mitten im Takt:** Playhead auf ppq 9.5 setzen, erster Block muss Bar-Phase 0.375 liefern
  (9.5 mod 4 = 1.5, geteilt durch 4), ohne Vorlauf.
- **Tempowechsel:** Block 1 bei 120 BPM, Block 2 bei 140 BPM mit korrekt fortgeschriebener ppq. Die Phase am
  Blockanfang muss exakt der ppq entsprechen, der Fehler darf nicht über Blöcke akkumulieren. Über 100
  Blöcke mit wechselndem Tempo darf die Abweichung am Blockanfang null sein.
- **Loop-Sprung:** ppq von 32 auf 0 zurücksetzen, Phase muss sofort folgen.
- **Swing:** Identität bei 0; Monotonie und Stetigkeit über 0…0.18 an vielen Stützstellen; Offbeat landet
  bei `0.5 + s/6`; bei `s = 1` genau auf der Triole.
- **Fallback:** bei gestopptem Transport schreitet die Phase mit dem letzten BPM fort, `usingFallback` ist
  gesetzt, und `reset()` setzt sie auf 0.
- **Robustheit:** BPM 0, negatives BPM, Taktart 0/0, fehlende Optionals — kein NaN, kein Inf, keine
  Division durch 0.

---

## 2. Filter — SVF/TPT, LP/HP/BP, Cutoff-Modulation

### 2.1 Was er tut

Aus Sicht des Hörers: nimmt oben oder unten etwas weg, und wenn der Sweep an ist, wandert diese Grenze im
Takt. Bei kleiner Resonanz ist das eine Farbe, bei großer ein pfeifender Sweep. Er ist immer voll im Pfad,
es gibt keinen Dry-Anteil (DESIGN 9.3).

### 2.2 Wie er aufgebaut ist

State Variable Filter nach Zavalishin, topologiebewahrend (TPT), mit algebraisch aufgelöster
Nullverzögerungs-Rückkopplung. 12 dB/Okt.

```
        ┌──────────────────────────── 2R ─────────────────────────┐
        │                                                          ▼
x ──►(+)──► hp ──► [g·TPT-Integrator] ──► bp ──► [g·TPT-Integrator] ──► lp
      ▲ ▲                                  │                            │
      │ └──────────────────────────────────┘                            │
      └───────────────────────────────────────────────────────────────────┘
                        (beide Rückführungen negativ)

g = tan(π · fc / fs)          Präwarp, macht die Grenzfrequenz exakt
R = 1 / (2Q)                  Dämpfung
```

Zwei Zustandsvariablen pro Kanal, beide Integratorzustände. Die drei Ausgänge entstehen gleichzeitig.

**Die Identität, auf der D-62 aufbaut:**

```
hp + 2R · bp + lp = x        exakt, in jedem Sample, für jedes g und R
```

Der Eingang ist also eine Linearkombination der eigenen Ausgänge. Der Ausgang wird daher als gewichtete
Summe gebildet: `(0,0,1)` ist Tiefpass, `(0,1,0)` Bandpass, `(1,0,0)` Hochpass, `(1,2R,1)` bitgenau der
Eingang. Amount interpoliert zwischen dem Typ und der letzten Variante (D-62).

Typische Werte: fc 20 Hz bis 21 kHz, Q 0.5 bis 20 in der Praxis, bei uns 0.7 bis 2.5. Sweep bis 1.2 Oktaven
bipolar um den Cutoff.

### 2.3 Verhalten bei schneller Cutoff-Modulation

Das ist der Grund, warum DESIGN TPT vorschreibt und keinen Biquad.

**Warum TPT das aushält.** Die beiden Zustände sind Integratorzustände: sie halten ein bandbegrenztes
Signal, keine Historie einer Differenzengleichung. Ändert man `g` zwischen zwei Samples, bleiben die
Zustände physikalisch gültig, und das Filter ist für jedes `g > 0` und `R > 0` unbedingt stabil. Ein
Biquad in Direktform hat diese Eigenschaft nicht: seine Zustände sind vergangene Ein- und Ausgangswerte,
und werden die Koeffizienten unter ihnen weggezogen, entstehen Sprünge im Ausgang und bei hoher Resonanz
kann er kurzzeitig aufschwingen. Genau das hört man bei einem schnellen Sweep als Knacken oder Pfeifen.

**Nullverzögerungs-Rückkopplung.** Weil die Rückkopplung algebraisch aufgelöst ist und keine
Verzögerung um ein Sample enthält, stimmt die Grenzfrequenz auch nahe Nyquist und die Resonanz bleibt
kontrolliert. Ein Filter mit verzögerter Rückkopplung verstimmt sich nach oben hin und wird instabil.

**Wie oft die Koeffizienten neu berechnet werden.** Nicht pro Block. Durchgerechnet für den schlimmsten
Fall aus DESIGN, einen 1/16-Sweep:

| Rate | BPM | Zykluslänge | Samples bei 48 kHz | Updates bei Blockgröße 4096 |
|---|---|---|---|---|
| 1/16 | 120 | 125 ms | 6000 | 1.5 |
| 1/16 | 174 | 86 ms | 4138 | 1.0 |
| 1/4 | 120 | 500 ms | 24000 | 5.9 |

Bei Blockrate wäre ein 1/16-Sweep also eine Treppe aus einer bis zwei Stufen — kein Sweep, sondern zwei
Filterschaltungen pro Zyklus. Auch 512 Samples reichen nicht: 12 Stufen pro Zyklus sind bei Resonanz
deutlich als Zipper hörbar.

**Entscheidung:** Der modulierte Cutoff wird **pro Sample** aus der Shape-Kurve gelesen. `g` wird alle
**16 Samples** neu berechnet und dazwischen **linear interpoliert**. `R` ändert sich nur mit der Resonanz
und wird mit den üblichen 20 ms geglättet.

**Nachgemessen, und die erste Begründung war überzogen.** Die Mutationsprobe (CLAUDE.md 1.3) hat vier
Varianten gegen einen 1/16-Sweep gerendert, Träger bei 1200 Hz mitten im Sweep-Bereich, Q 2, und die
Seitenbandenergie relativ zum Träger gemessen:

| Variante | Seitenbänder | größter Sprung |
|---|---|---|
| 16 Samples, interpoliert | −26.42 dB | 0.164 |
| Blockrate, interpoliert | −26.82 dB | 0.164 |
| 16 Samples, gehalten | −26.41 dB | 0.165 |
| **Blockrate, gehalten** | **−15.75 dB** | **0.195** |

Daraus folgt etwas anderes als ursprünglich behauptet: **die Interpolation ist die tragende Entscheidung,
nicht die Aktualisierungsrate.** Bei 16 Samples sind gehalten und interpoliert bis auf zwei Stellen
identisch, und Blockrate mit Interpolation kostet nichts Messbares. Teuer ist nur die naive Variante,
Blockrate **ohne** Interpolation, und die um 10.7 dB Seitenbandenergie. Im Zeitbereich sind es dagegen nur
19 % mehr Sprung — das Spektrum ist die deutlich schärfere Messgröße, wie vermutet.

Die 16 Samples bleiben trotzdem, aus zwei Gründen: sie machen den Unterschied zwischen gehalten und
interpoliert gegenstandslos, und sie kosten einen `tan`-Aufruf je 16 Samples. Der verbleibende Fehler ist
kein Sprung, sondern eine kleine Frequenzabweichung, weil `g` stückweise linear statt exakt `tan` verläuft;
bei 16 Samples Abstand liegt sie unter 0.05 % der Grenzfrequenz.

Zur ersten Messung gehören zwei Fehler, die dabei aufgefallen sind. Der Träger lag zuerst bei 220 Hz, also
weit unter dem Sweep-Bereich, wo der Filter kaum etwas tut — dort war der Effekt nicht angeregt und alle
vier Varianten lagen gleich. Und das Ausschlussfenster um den Träger war drei FFT-Bins breit, also ±8.8 Hz,
und verschluckte damit genau die Modulationsseitenbänder bei ±8 Hz. Beides ist im Test korrigiert und
dokumentiert.

### 2.4 Quellen

- Vadim Zavalishin, *The Art of VA Filter Design*, Kapitel zum State Variable Filter und zur
  Nullverzögerungs-Rückkopplung: Herleitung von `g = tan(π·fc/fs)`, die TPT-Struktur, die Stabilität bei
  zeitvarianten Koeffizienten und die Ausgangsidentität.
- `juce::dsp::StateVariableTPTFilter` als Vergleichsimplementierung, nicht als Grundlage — sie hat keine
  gewichtete Ausgangssumme und kein Bandpass-plus-Eingang-Morphing, das D-62 braucht.
- Will Pirkle, *Designing Audio Effect Plugins in C++*, Kapitel zu virtuell-analogen Filtern: dieselbe
  Struktur mit anderer Notation, nützlich zum Gegenprüfen der Vorzeichen.
- Abschnitt 0: FilterShaper Core benutzt ebenfalls Nullverzögerungs-Rückkopplung und wirbt ausdrücklich mit
  Stabilität bei Audio-Rate-Modulation, was die Wahl bestätigt.

### 2.5 Fallstricke

- **`tan` läuft gegen unendlich**, wenn `fc` gegen `fs/2` geht. `fc` wird auf `0.49 · fs` geklemmt, bevor
  `g` berechnet wird. Ohne Klemme entstehen Inf und danach NaN im Zustand, und der bleibt dort.
- **Sweep im Log-Raum.** Die Modulationstiefe steht in Oktaven, also `fc = base · 2^(depth · curve)`.
  Linear in Hertz gerechnet wäre der Sweep unten unhörbar und oben brutal.
- **Klemmen nach der Modulation, nicht davor.** Ein Basis-Cutoff von 8 kHz mit 0.6 Oktaven Sweep nach oben
  landet bei 12 kHz — noch gültig; bei 44.1 kHz und einem Basiswert am oberen Rand nicht mehr.
- **Q gegen 0** würde `R` gegen unendlich treiben. Unsere Range beginnt bei 0.7; zusätzlich wird geklemmt.
  Bei `R = 0` könnte das Filter selbst schwingen, das erreichen wir nie (Q max 2.5 → R = 0.2).
- **Denormals** in den Integratorzuständen, wenn das Signal auf Stille geht. `ScopedNoDenormals` in
  `processBlock` deckt das ab; zusätzlich klingen die Zustände von selbst gegen 0 aus.
- **Reset muss beide Zustände nullen.** Ein nicht geleerter Zustand erzeugt beim ersten Block nach einem
  Shuffle einen Knacks.
- **Die Ausgangsidentität gilt nur mit demselben `g` und `R`**, mit denen der Zustand fortgeschrieben
  wurde. Werden Zustands-Update und Ausgangssumme mit unterschiedlich interpolierten Werten gerechnet, ist
  Amount 0 nicht mehr bitgenau. Beide lesen darum denselben Wert pro Sample.
- **Stereo:** zwei unabhängige Filterinstanzen mit identischen Koeffizienten. Ein Stereo-Cutoff-Versatz wie
  bei ShaperBox ist bewusst nicht in v1 (Abschnitt 0.2).
- **Keine Latenz.** Das Filter ist latenzfrei, es geht also nicht in `getLatencySamples()` ein.

### 2.6 Wie er getestet wird

- **Frequenzgang gegen das analoge Vorbild:** Impulsantwort messen, an mehreren Stützstellen mit
  `1/sqrt(1+(f/fc)^2)^2` für LP bei Q = 0.707 vergleichen, Toleranz 0.5 dB. Das fängt einen Vorzeichenfehler
  und ein vertauschtes `g`.
- **Grenzfrequenz stimmt:** bei `f = fc` muss der Betrag für Q = 0.707 bei −3 dB liegen. Prüft den Präwarp;
  ohne ihn liegt der Fehler bei hohem `fc` mehrere Halbtöne.
- **Mutationsprobe (CLAUDE.md 1.3):** vier Varianten aus Aktualisierungsrate × interpoliert/gehalten gegen
  einen 1/16-Sweep, gemessen als Seitenbandenergie im Spektrum und als größter Sprung zwischen zwei
  Samples. Blockrate mit gehaltenem Koeffizienten muss klar die schlechteste sein. Der Träger muss dabei
  **im** Sweep-Bereich liegen und das Ausschlussfenster breiter als die Modulationsfrequenz sein, sonst
  misst der Test nichts (siehe 2.3).
- **Frequenzgang gegen das *vorverzerrte* Vorbild.** Der digitale Filter antwortet bei `f` wie das analoge
  Vorbild bei `tan(π·f/fs)`. Vergleicht man gegen die unverzerrte Formel, misst man die Bilinear-
  Transformation und nicht den Filter: bei 4 kHz und 48 kHz Samplerate sind das schon 0.4 dB.
- **Amount 0 ist bitgenau der Eingang**, für LP, HP und BP (D-62).
- **Der Bandpass-Blend mischt, er dämpft nicht** (D-73, siehe 2.7). Weit unterhalb des Durchlassbandes
  gemessen: bei Blend `b` muss dort `1 − b` des Eingangs ankommen. Die naheliegende Fehlimplementierung,
  ein Faktor auf dem Bandpass-Ausgang, liefert dort fast nichts und wird von genau dieser Messung gefasst.
- **Stabilität:** 10 Sekunden Vollpegel-Rauschen mit einem Sweep über den gesamten Cutoff-Bereich bei
  maximaler Resonanz, bei 44.1 und 48 kHz. Kein NaN, kein Wert über 4.0.
- **Reset leert:** Rauschen durchschicken, `reset()`, dann Stille durchschicken. Der Ausgang muss exakt 0
  sein.
- **Blockgrößen-Unabhängigkeit:** derselbe Sweep mit 64 und 4096 Samples pro Block muss identisch sein.
  Das ist der Grund, warum die 16-Sample-Aktualisierung an der absoluten Sampleposition hängt und nicht am
  Blockanfang. **64 und 4096 allein reichen als Prüfung nicht** — beide sind Vielfache von 16, das Raster
  fällt also auch dann zusammen, wenn es falsch verankert ist. Der Render-Test in
  `tests/RenderDeterminismTests.cpp` prüft zusätzlich 100 gegen 333 (D-77).
- **Eine Zelle überlebt die Blockgrenze.** Koeffizienten werden nur am Zellanfang neu berechnet und über
  die Blockgrenze hinweg gehalten; die geglätteten Werte rücken einmal pro Zelle um eine ganze Zelle vor.
  Ohne das rechnet die zweite Hälfte einer zerschnittenen Zelle aus einem halb weitergelaufenen
  Glättungswert, und 100 gegen 333 weicht wieder ab (`dsp/Clock.h`, `gridCellAt`).

### 2.7 Der Bandpass-Blend und was er den Pegel kostet (D-73)

Der Bandpass bekommt einen eigenen Recipe-Parameter, weil er als einziger Typ nicht über die Grenzfrequenz
mild sein kann. Umgesetzt ist er als andere Gewichtung derselben drei SVF-Ausgänge:

```
Ausgang = (1 − b) · (hp + 2R·bp + lp)  +  b · bp
             └── der rekonstruierte Eingang ──┘
```

Bei `b = 0` steht dort exakt der Eingang, bei `b = 1` der reine Bandpass. Kein Parallelpfad, keine zweite
Filterinstanz, nichts, was kammfiltern kann. Amount ist bereits in `b` enthalten, wenn der Applier ihn
übergibt — der Filter darf ihn nicht noch einmal anwenden.

**Der Pegel, gemessen am eingefrorenen Testsignal.** Ein Bandpass trägt kaum Breitbandenergie bei, der
Ausgangspegel folgt also im Wesentlichen dem Rekonstruktionsanteil `1 − b`:

| Blend `b` | Rekonstruktionsanteil | entspricht etwa |
|---|---|---|
| 0.35 | 0.65 | −3.7 dB |
| 0.50 | 0.50 | −6.0 dB |
| 0.67 | 0.33 | −9.6 dB |
| 0.80 | 0.20 | −14 dB |

Das war der Grund, warum ein Blend über etwa 0.5 den Autogain des Glue an seine +6-dB-Grenze trieb: der
Verlust kam nicht vom Filtern, sondern von der linearen Überblendung selbst. Ein linearer Crossfade
zwischen einem Breitband- und einem Schmalbandsignal hat in der Mitte immer diese Senke.

**Deshalb überblendet der Bandpass mit konstanter Leistung** (D-75):

```
Ausgang = cos(b·π/2) · (hp + 2R·bp + lp)  +  sin(b·π/2) · bp
```

Beide Endpunkte bleiben exakt — `cos(0) = 1` und `sin(π/2) = 1` — und der Rekonstruktionsanteil fällt bei
`b = 0.67` nur auf 0.5 statt auf 0.33.

**Die Bandbetonung, die daraus folgt.** Die beiden Pfade tragen im Durchlassband dasselbe Signal, und dort
summieren sich die Gewichte bei `b = 0.5` auf 1.41. Am Mittelpunkt gilt

```
Verstärkung(fc) = cos(b·π/2) + sin(b·π/2) · Q
```

also genau 3.01 dB mehr als bei linearer Überblendung. Ein milder Bandpass hebt sein Band damit leicht an,
statt es nur anteilig durchzulassen:

| Q | linear bei b = 0.5 | konstante Leistung bei b = 0.5 |
|---|---|---|
| 0.7 | −1.4 dB | +1.6 dB |
| 1.4 | +1.6 dB | +4.6 dB |
| 2.5 | +4.9 dB | +7.9 dB |

Das ist eine **gewählte Färbung**, keine Nebenwirkung: festgehalten gegen die Formel in
`tests/FilterTests.cpp`, damit sie nicht mit der nächsten Änderung wegdriftet. Das Hörurteil dazu steht aus.

Gemessene Sättigung über die 200 Golden-Seeds, jeweils „sitzt mehr als 90 % des Laufs an der Grenze":

| Variante | von 200 |
|---|---|
| ohne Blend (Stand D-70) | 20 |
| linear, Range 0.35–1.00 | 15 |
| **konstante Leistung über 0.35–1.00 (umgesetzt)** | **7** |
| linear, Range 0.15–0.60 | 5 |
| linear, Range 0.05–0.35 | 2 |

Die letzte Zeile ist der Boden: übrig bleiben zwei Rezepte mit **Tiefpass**, die nichts mit dem Bandpass
zu tun haben.

---

## 3. Delay — interpolierte Delayline, tempo-synchron

### 3.1 Was es tut

Aus Sicht des Hörers: Wiederholungen im Takt, die mit jeder Runde dunkler und dünner werden. Bei kleinem
Feedback ein Slap, bei größerem eine Wolke. Ping-Pong schiebt die Wiederholungen abwechselnd nach links und
rechts. Der Mix bleibt klein (12–35 %), das Delay soll füllen, nicht auffallen.

### 3.2 Wie es aufgebaut ist

```
                      ┌─────────────────── feedback ──────────────────┐
                      │                                                │
x ──►(+)──► [Delayline, Lagrange-3-Interpolation] ──► y_wet ──►(×fb)──►│
      ▲                        ▲                                       │
      │                        │ Lesezeiger = Schreibzeiger − t(Samples)│
      │                        │                                       ▼
      └────────────────────────┴──────── [DC-Blocker] ─► [Lo cut] ─► [Hi cut] ─► [Clamp]

Ping-Pong: der Feedback-Zweig kreuzt die Kanäle, L speist R und R speist L.
```

Bausteine: ein Ringpuffer je Kanal; ein Lesezeiger mit gebrochenem Abstand; Lagrange-Interpolation
3. Ordnung über vier Stützstellen; im Rückkopplungszweig ein DC-Blocker, ein einpoliger Hochpass (Lo cut)
und ein einpoliger Tiefpass (Hi cut); eine Begrenzung des Rückkopplungssignals.

Zeitwerte kommen als Notenwerte und werden erst hier in Samples umgerechnet (CLAUDE.md, Determinismus):
`t = noteInQuarters · 60 / bpm · fs`.

### 3.3 Quellen

- Julius O. Smith, *Physical Audio Signal Processing*, Kapitel zu Delaylines und fraktionaler Verzögerung:
  Lagrange-Interpolation, ihr Durchlassbereichsverhalten und warum lineare Interpolation ein Tiefpass ist,
  der mit dem Bruchteil schwankt.
- Will Pirkle, *Designing Audio Effect Plugins in C++*, Kapitel Delay: Topologie des Rückkopplungszweigs,
  Ping-Pong-Verschaltung.
- `juce::dsp::DelayLine` mit `Lagrange3rd` als Vergleichsimplementierung; nicht als Grundlage, weil die
  Zeitglättung aus D-66 und der DC-Blocker im Zweig eigene Kontrolle brauchen.
- musicdsp.org, DC-Blocker als einpoliger Hochpass `y[n] = x[n] − x[n−1] + R·y[n−1]`.

### 3.4 Fallstricke

**Gleichspannung im Rückkopplungszweig.** Ein Offset im Eingang läuft mit jeder Wiederholung erneut durch
und könnte sich zu einem Pegelversatz summieren. Deshalb steht ein DC-Blocker **vor** den Filtern (D-67).

**Gemessen, und die Zahl gehört hierher, nicht nur in die Entscheidung.** Kurzer Gleichspannungsstoß, danach
Stille, Feedback 0.9, gemessen als Rest-Gleichspannung nach vielen Umläufen:

| Konfiguration | Rest-Gleichspannung | Wirkung |
|---|---|---|
| weder Blocker noch Lo cut | 0.1156 | — |
| nur DC-Blocker | −0.0143 | Faktor 8 |
| nur Lo cut | 2.4 · 10⁻⁷ | Faktor 500 000 |

Der Lo cut ist ein einpoliger Hochpass und hat bei Gleichspannung die Verstärkung **exakt null**
(`H(z) = (1−z⁻¹)/(1−a·z⁻¹)` ergibt `H(1) = 0`), und zwar bei jeder Grenzfrequenz. Solange er im Zweig
steht, ist der DC-Blocker Versicherung und keine Notwendigkeit. **Wer den Lo cut später abschaltbar macht,
muss den Blocker behalten** — dann ist Faktor 8 alles, was zwischen dem Signal und einem wachsenden
Pegelversatz steht.

**Zeitglättung bei Tempowechsel.** Ändert der Host das Tempo, ändert sich die Delayzeit. Hart umsetzen
knackt, ziehen gibt einen Tape-artigen Pitch-Effekt. Gewollt ist der Tape-Effekt, aber begrenzt: höchstens
15 % Zeitänderung pro Sekunde, darüber wird umgeschaltet statt gezogen (D-66). Ohne die Grenze bräuchte ein
Sprung von 90 auf 174 BPM eine halbe Minute.

**Lineare Interpolation ist ein schwankender Tiefpass.** Ihr Frequenzgang hängt vom Bruchteil ab: bei 0.0
und 1.0 ist sie transparent, bei 0.5 dämpft sie bei Nyquist/2 spürbar. Bei bewegter Zeit moduliert das den
Klang im Rhythmus des Bruchteils und erzeugt Seitenbänder. Lagrange 3. Ordnung ist deutlich flacher.

**Puffergröße.** Der längste Notenwert ist 1/2, also zwei Viertel. Bei 30 BPM sind das 4 Sekunden. Der
Puffer wird auf 4 Sekunden dimensioniert und die Zeit darauf geklemmt; unter etwa 30 BPM greift die Klemme
bei der Einstellung 1/2. Alles in `prepare`, nichts im Audio-Thread (D-68).

**Feedback-Begrenzung.** Der Rückkopplungsfaktor kommt aus 15–50 %, das ist stabil. Trotzdem wird das
zurückgeführte Signal begrenzt, weil Filter mit Resonanz und ein Ping-Pong-Kreuz kurzzeitig überschwingen
können. Ohne Begrenzung wächst das über Minuten.

**Denormals** im Rückkopplungszweig, wenn das Signal auf Stille geht: `ScopedNoDenormals` deckt es ab.

**Reset** muss den Ringpuffer und alle Filterzustände leeren, sonst hört man beim Shuffle die alte Fahne.

**Ping-Pong und Mono.** Bei Mono-Eingang würde ein gekreuztes Feedback zunächst nichts hören lassen, weil
beide Kanäle gleich sind. Das ist richtig so: die Kette dupliziert Mono auf beide Kanäle (DESIGN 11.7), und
das Kreuz wirkt erst über die Wiederholungen.

### 3.5 Wie es getestet wird

- **Echozeit stimmt:** Impuls hinein, Position der ersten Wiederholung messen und gegen
  `noteInQuarters · 60/bpm · fs` prüfen, bei 90, 120 und 174 BPM.
- **Feedback fällt ab:** die Amplituden aufeinanderfolgender Wiederholungen müssen dem Feedback-Faktor
  folgen, mit der Dämpfung der Filter.
- **Mutationsprobe A (CLAUDE.md 1.3):** lineare statt Lagrange-Interpolation bei **fester** Delayzeit mit
  Bruchteil 0.5, Sonde bei einem Viertel der Samplerate. Gemessen: Lagrange verliert 1.07 dB, linear
  3.01 dB — genau der theoretische Wert `|cos(ω/2)|` für lineare Interpolation.
  Die erste Fassung der Probe wanderte mit dem Tempo und verglich Seitenbandenergie; das ergab keinen
  Unterschied, weil die Wiederholungen bei Feedback ohnehin tonhöhenverschoben sind und das den
  Interpolator um Größenordnungen überdeckt. Was die beiden unterscheidet, ist der Verlust bei *festem*
  Bruchteil, nicht die Modulation.
- **Mutationsprobe B:** kurzer Gleichspannungsstoß, danach Stille, Feedback 0.9, gemessen als Mittelwert der
  zweiten Hälfte — also nur, was mehrfach durch die Schleife lief. Vier Konfigurationen aus Blocker ×
  Lo cut. Gemessen: ohne beides 0.1156, nur Blocker −0.0143, nur Lo cut 2.4·10⁻⁷. Der Blocker wirkt, der
  Lo cut wirkt fünf Größenordnungen stärker (D-67). Den Mittelwert des Ausgangs bei dauerhaftem Offset zu
  messen sagt nichts, weil der Eingangs-Offset einmal durch die Linie läuft; und den Lo cut auf 1 Hz zu
  schieben schaltet ihn nicht ab, sondern macht ihn langsamer.
- **Zeitglättung:** Tempo von 90 auf 174 springen lassen und die Zeit pro Sekunde messen; sie darf sich um
  höchstens 15 % pro Sekunde ändern, und der Sprung muss innerhalb weniger Sekunden abgeschlossen sein.
- **Kein Knacken beim Tempowechsel:** größter Sprung zwischen benachbarten Samples während der Umstellung.
- **Reset leert:** Fahne erzeugen, `reset()`, Stille hineinschicken, Ausgang muss exakt 0 sein.
- **Stabilität:** maximales Feedback, Ping-Pong an, Vollpegel-Rauschen über 60 Sekunden, bei 44.1 und
  96 kHz. Kein NaN, kein Weglaufen.

---

## 4. Glue — Width, Autogain, Limiter

### 4.1 Was es tut

Aus Sicht des Hörers: nichts, wenn alles gut geht. Glue hält den Pegel dort, wo er ohne das Plugin wäre,
und sorgt dafür, dass nichts über die Aussteuerungsgrenze läuft. Der Width-Regler ist das einzige, was man
absichtlich hört. Es ist immer an und immer letztes Glied (CLAUDE.md, Modul-Grenzen).

### 4.2 Wie es aufgebaut ist

```
wet ──► [Width M/S] ──► [Autogain] ──► [Limiter, 1 ms Lookahead] ──► out
                            ▲
                            │ RMS-Vergleich über 400 ms
                       dry (Referenz, von der Chain gestellt)
```

**Reihenfolge Width → Autogain → Limiter** (D-69). Käme Width nach dem Limiter, könnte die Verbreiterung
des Seitensignals den Ceiling wieder überschreiten. Käme der Autogain nach dem Limiter, würde er gegen ein
bereits begrenztes Signal messen.

**Width** über Mitte/Seite: `m = (l+r)/2`, `s = (l−r)/2`, `s *= width`, zurück nach `l = m+s`, `r = m−s`.
Bei 0 % Mono, bei 100 % unverändert, bis 200 %.

**Autogain**: gleitender Effektivwert von Dry und Wet über 400 ms, Korrektur `dryRms / wetRms`, begrenzt auf
+6 dB nach oben und −9 dB nach unten (D-18, asymmetrisch, weil ein Gate den Effektivwert absichtlich senkt),
danach geglättet: 2 s beim Anheben, 250 ms beim Absenken.

**Limiter**: 1 ms Lookahead. Pro Sample die nötige Verstärkung aus dem Spitzenwert, gleitendes Minimum über
das Lookahead-Fenster, Attack innerhalb des Fensters, Release rund 50 ms. Danach eine harte Klemme als
Sicherung, die praktisch nie greifen darf. Ceiling −0.3 dBFS.

Die 1 ms Lookahead sind die einzige Latenz des Moduls und gehen in die konstante Plugin-Latenz ein
(DESIGN 11.2).

### 4.3 Quellen

- Will Pirkle, *Designing Audio Effect Plugins in C++*, Kapitel Dynamics: Lookahead-Topologie, Attack- und
  Release-Zeitkonstanten, weiches Knie.
- Udo Zölzer, *DAFX*, Kapitel Dynamic Range Control: Warum der Regelweg auf dem Steuersignal geglättet wird
  und nicht auf dem Audio.
- Abschnitt 0.2: DriveShaper meldet seine Latenz auch im Bypass, damit Umschalten nicht klickt — dasselbe
  Prinzip wie hier bei der konstanten Latenz.
- musicdsp.org, gleitendes Minimum über einen monotonen Deque für das Lookahead-Fenster.

### 4.4 Fallstricke

**Der Autogain kämpft gegen den Effekt.** Ein Gate mit 60 % Tiefe senkt den Effektivwert absichtlich; hebt
der Autogain das wieder an, werden die Spitzen lauter, obwohl das Gate genau das verhindern sollte. Deshalb
die asymmetrische Grenze aus D-18 und die lange Anhebungszeit. Wie oft die Grenze anschlägt, wird gemessen
(4.5) — schlägt sie ständig an, stimmt etwas an der Pegelstruktur davor.

**Rauschen als Testsignal verschweigt das Problem.** Rauschen hat einen konstanten Scheitelfaktor; der
Autogain hat mit ihm keine Mühe. Gemessen wird deshalb mit einem transientenreichen Signal.

**Die Dry-Referenz muss zeitrichtig sein.** Der Autogain vergleicht Dry und Wet. Solange kein Modul vor Glue
Latenz erzeugt, ist der Blockeingang die richtige Referenz. **Sobald der Oversampler in Phase 5 dazukommt,
muss die Referenz um dessen Latenz verzögert werden**, sonst vergleicht der Autogain zwei um einige Samples
versetzte Signale. Bei einem 400-ms-Effektivwert ist der Fehler klein, aber er gehört behoben, nicht
ignoriert.

**Der Limiter darf den Ceiling nicht überschreiten.** Ein geglättetes Steuersignal kann überschwingen. Das
gleitende Minimum über das Lookahead-Fenster verhindert das im Normalfall; die harte Klemme danach ist die
Sicherung. Wie oft sie greift, wird gezählt.

**Width und Mono.** Bei einem Mono-Eingang ist das Seitensignal null, und Width tut nichts. Richtig so.

**Denormals** in den Effektivwert-Integratoren, wenn das Signal auf Stille geht: `ScopedNoDenormals`.

**Reset** muss Lookahead-Puffer, Effektivwerte und Verstärkungszustände leeren, sonst zieht der Autogain
nach einem Shuffle die alte Korrektur mit.

### 4.5 Wie es getestet wird

- **Die Erhebung läuft zweigeteilt.** `ctest` misst 50 der 200 Golden-Seeds: ein kaputter Autogain zeigt
  sich auf fast jedem Rezept, und die Stichprobe kostet 3 statt 12 Sekunden. Die **Rate** gegen die Grenze
  ist dagegen eine Aussage über die Grundgesamtheit und wird nur im vollen Lauf geprüft
  (`ShuffleFX_tests "[statistics-full]"`, per `[.]` vor der ctest-Erkennung versteckt). Eine 5-%-Regel auf
  50 Werten zu prüfen hieße, ein einzelnes Rezept über zwei Prozentpunkte entscheiden zu lassen.
- **Der Pegel wird K-gewichtet gehalten, nicht als roher RMS** (D-78). Über die 200 Golden-Seeds liegt der
  Ausgang K-gewichtet bei median −0.33 dB gegen trocken, 95. Perzentil −0.11 dB, und **kein** Rezept
  außerhalb der Grenze außer denen, die ohnehin an der +6-dB-Schranke sitzen. Ungewichtet sind es sieben,
  und alle sieben sind **Hochpässe**: sie nehmen Tiefton weg, den die Gewichtung absenkt, also sieht der
  Autogain kaum eine Lautheitsänderung und korrigiert nicht. Auf einem gewöhnlichen Meter fehlen dort bis
  zu 3.4 dB. Beide Messungen sind richtig, sie messen Verschiedenes — welche gilt, ist offen (D-78).
- **Die K-Gewichtung der Messung ist ein zweites Mal geschrieben**, in `tests/AutogainStatisticsTests.cpp`,
  statt die aus `GlueModule` zu benutzen. Mit derselben Implementierung auf beiden Seiten wäre ein
  Koeffizientenfehler unsichtbar, weil beide ihn machen würden.
- **Trocken und nass gehören zum selben Sample.** Die Kette reicht das Trockensignal einmal pro Block
  weiter, der Autogain läuft pro Sample. Wer nur den laufenden Trockenmittelwert hält, vergleicht Sample i
  des Nassen mit dem Trockenwert vom Blockende — bei 4096 Samples eine Zwölftelsekunde Versatz, und das
  Ergebnis hängt an der Blockgröße. Der Trockenwert wird deshalb pro Sample mitgeschrieben (D-77). Geprüft
  wird es nicht hier, sondern im Render-Determinismus-Test, weil ein Modultest mit fester Blockgröße den
  Fehler nicht sehen kann.

- **Width:** bei 100 % bitidentisch, bei 0 % beide Kanäle gleich, bei 200 % das Seitensignal verdoppelt.
- **Limiter hält den Ceiling:** Vollpegel-Material bei mehreren Sampleraten, kein Ausgangswert über
  −0.3 dBFS. Zusätzlich zählen, wie oft die harte Klemme greift.
- **Latenz:** konstant und gleich 1 ms in Samples, unabhängig von den Parametern.
- **Autogain gleicht an:** Signal um 6 dB absenken, Glue muss den Effektivwert innerhalb weniger Sekunden
  auf ±1.5 dB an das Dry-Signal heranführen.
- **Autogain-Grenzstatistik (DESIGN 14, TASKS Phase 3):** über die 200 Golden-Seeds mit einem
  transientenreichen Signal messen, in wie vielen Fällen die Korrektur +6 dB oder −9 dB erreicht.
- **Mutationsprobe (CLAUDE.md 1.3):** Autogain ohne Glättung, also sofortige Korrektur pro Block. Gemessen
  wird die Varianz des Pegels über 400-ms-Fenster bei einem transientenreichen Signal; sie muss deutlich
  steigen, sonst prüft der Test das Pumpen nicht.
- **Reset leert:** Korrektur aufbauen, `reset()`, Stille hineinschicken, Ausgang exakt 0.

---

## 5. Reverb — Dattorro-Plate

### 5.1 Was er tut

Aus Sicht des Hörers: ein Raum um das Signal herum, der es weiter weg und größer wirken lässt. Bei kleinem
Mix nur eine Andeutung von Tiefe, bei größerem eine hörbare Fahne. Er soll nicht als Effekt auffallen,
sondern als Ort.

### 5.2 Wie er aufgebaut ist

Dattorro-Plate (JAES 1997), für alle drei Typen mit drei Parameterprofilen (D-19).

```
x ──► [Predelay] ──► [Bandbreite-TP] ──► [AP 142] ─► [AP 107] ─► [AP 379] ─► [AP 277] ──┐
                                                                                         │
   ┌─────────────────────────────────────────────────────────────────────────────────────┘
   │        linke Hälfte                              rechte Hälfte
   ├──► [AP 672] ─► [Delay 4453] ─► [Dämpfung] ─► [AP 1800] ─► [Delay 3720] ─► ×decay ──┐
   │                                                                                     │
   └◄── ×decay ◄─ [Delay 3163] ◄─ [AP 2656] ◄─ [Dämpfung] ◄─ [Delay 4217] ◄─ [AP 908] ◄──┘
```

Die Zahlen sind Dattorros Originalwerte bei 29761 Hz und werden auf die tatsächliche Samplerate skaliert.
Sie sind **teilerfremd gewählt**: nur so verteilen sich die Reflexionen, statt sich zu Kammstrukturen zu
stapeln. Das ist der Punkt, den die Mutationsprobe prüft.

Ausgang: mehrere Abgriffe aus beiden Hälften an teilerfremden Positionen, mit wechselnden Vorzeichen, damit
links und rechts dekorreliert sind.

**Allpass-Glied:** `y = −g·x + w[n−M]`, `w[n] = x + g·y`. Die Übertragungsfunktion ist
`(z⁻ᴹ − g)/(1 − g·z⁻ᴹ)`, also betragsmäßig flach — er verteilt Energie in der Zeit, ohne den Frequenzgang
zu färben.

**Latenz: null** (Punkt 2 der Nachfrage). Der Plate hat kein Lookahead. Das Predelay ist eine echte
Verzögerung *im Wet-Pfad* und gehört zum Effekt, nicht zur Latenzkompensation; die Chain mischt Dry und Wet
außen, und der Dry-Pfad wird um die Plugin-Latenz verzögert, nicht um das Predelay. `getLatencySamples()`
liefert 0, die Zahl aus Phase 1 ändert sich nicht.

### 5.3 Quellen

- Jon Dattorro, *Effect Design Part 1: Reverberator and Other Filters*, JAES 45(9), 1997: Topologie,
  Verzögerungswerte, Diffusionskoeffizienten, und die Begründung für teilerfremde Längen.
- Julius O. Smith, *Physical Audio Signal Processing*, Kapitel Allpass-Filter und Schroeder-Reverberatoren:
  warum ein Allpass Energie zeitlich verteilt, ohne zu färben.
- Freeverb-Quellcode als Referenz für Größenordnungen, nicht als Vorlage (CLAUDE.md 1.1).
- M. R. Schroeder, *Natural Sounding Artificial Reverberation*, JAES 1962: die Echodichte-Forderung.

### 5.4 Fallstricke

- **Gleiche oder ganzzahlig verwandte Verzögerungslängen** erzeugen eine Kammstruktur, die als metallischer
  Klang hörbar ist. Nach dem Skalieren auf die Samplerate muss geprüft werden, dass die Längen nicht
  zufällig gemeinsame Teiler bekommen.
- **Stabilität:** Der Decay-Faktor muss unter 1 bleiben. Bei Size und Decay am Maximum liegt die Schleife
  nahe an der Selbsterhaltung; der Faktor wird geklemmt.
- **Denormals** in den Verzögerungsleitungen beim Ausklingen: `ScopedNoDenormals`, und der Ausklang läuft
  ohnehin gegen null.
- **Reset** muss alle Leitungen leeren, sonst hängt beim Shuffle die alte Fahne im Raum.
- **Samplerate-Skalierung:** Die Zeiten sind in Sekunden gemeint, nicht in Samples. Ohne Skalierung klingt
  derselbe Seed bei 96 kHz halb so lang.
- **Größenänderung zur Laufzeit** würde die Leitungslängen ändern und knacken. Size wird beim
  Parameterwechsel geglättet umgesetzt, indem die Leseposition wandert, nicht die Pufferlänge.

### 5.5 Hörbares Kriterium, vor dem ersten Anlauf festgelegt

Damit „klingt nicht sauber" entscheidbar ist, drei Messgrößen an der Impulsantwort:

| Kriterium | Messung | Grenze |
|---|---|---|
| Keine hörbaren Einzelechos nach 80 ms | Scheitelfaktor (Spitze zu Effektivwert) in 20-ms-Fenstern ab 80 ms | unter 6; weißes Rauschen liegt bei etwa 4, diskrete Echos deutlich darüber |
| Keine metallischen Resonanzen | spektrale Flachheit der Fahne, geometrisches durch arithmetisches Mittel des Leistungsspektrums | über 0.15; eine Kammstruktur drückt sie klar darunter |
| Glatter Ausklang bis unter −60 dB | Schroeder-Rückwärtsintegration, monoton fallend, erreicht −60 dB, größte Abweichung von der Ausgleichsgeraden | unter 6 dB |

Erfüllt der zweite Anlauf diese drei nicht, greift die v1-Notlösung aus TASKS Phase 3 und wird als
Entscheidung eingetragen.

### 5.6 Wie er getestet wird

- Die drei Kriterien aus 5.5 an der Impulsantwort, bei 44.1 und 48 kHz.
- **Nachhallzeit stimmt:** gemessene RT60 gegen den eingestellten Decay, Toleranz 20 %.
- **Predelay stimmt:** erster Ausgangswert liegt beim eingestellten Predelay.
- **Latenz ist null.**
- **Mutationsprobe (CLAUDE.md 1.3):** alle Allpass-Diffusoren auf dieselbe Verzögerungslänge. Die spektrale
  Flachheit muss deutlich fallen; wenn nicht, misst der Test die Kammstruktur nicht.
- **Reset leert**, **kein NaN** bei maximalem Decay über 60 Sekunden.

---

## 6. Gate — Volume-Shaper auf der dB-Achse

### 6.1 Was er tut

Er macht das Signal im Takt leiser und wieder lauter. Die Kurve über einen Zyklus kommt aus der
Shape-Bibliothek, der Zyklus hängt am Notenwert, und wie tief es hinuntergeht, sagt Depth. Das ist die
Sidechain-Pumpe, der Stotter-Block, das Achtel-Offbeat-Muster — je nach Shape dasselbe Modul.

Aus Hörersicht ist der Unterschied zum Tremolo die **Tiefe und die Kante**: ein Tremolo moduliert sanft um
einen Mittelwert, ein Gate geht auf null und kommt zurück, und wo es wieder aufmacht, entscheidet den
Groove mehr als die Kurvenform.

### 6.2 Wie er aufgebaut ist

```
Phase aus der Clock ──► Shape-Tabelle ──► dB-Tiefe ──► Gain ──► Multiplikation
   (geswingt)            (256 Punkte,      (D-20)
                          geglättet)
```

Kein Envelope-Follower, kein Schwellwert: das ist ein **Volume-Shaper**, kein dynamisches Gate. Die Kurve
hängt an der Songposition, nicht am Eingangspegel, und genau deshalb ist sie reproduzierbar.

**Die dB-Achse (D-20).** Der Tabellenwert `s ∈ [0,1]` wird nicht als linearer Gain gelesen, sondern als
Position auf einer dB-Skala:

```
Gain(dB) = (s − 1) · Depth · 36 dB
```

Bei `s = 1` also 0 dB, bei `s = 0` genau `−Depth · 36 dB`. Depth 0.85 gibt −30.6 dB, Depth 0.35 gibt
−12.6 dB. Linear zu interpolieren wäre der naheliegende Fehler: die halbe Strecke zwischen offen und
geschlossen liegt für das Ohr bei etwa −6 dB, nicht bei linear 0.5, und eine Rampe klänge dann in der
ersten Hälfte fast wirkungslos und in der zweiten wie ein Sprung.

### 6.3 Smooth — was „5–40 % der Zykluslänge" heißt (D-81)

DESIGN 5.2 nennt die Range, aber nicht die Größe. Umgesetzt ist es als **zentrierter, zirkulärer
Mittelwert über die gebackene Tabelle**, Fensterbreite `Smooth × Zykluslänge`.

Drei Gründe, alle gegen die naheliegende Alternative (ein Tiefpass im Zeitbereich):

- **Kein Nachlauf.** Ein Tiefpass rundet die Kante, indem er sie verspätet. Bei einem rhythmischen Modul
  ist zu spät schlimmer als zu hart. Der zentrierte Mittelwert lässt die Kante dort, wo sie war.
- **Maßstabsfrei.** Das Fenster ist per Konstruktion ein Anteil des Zyklus; bei 60 BPM und 1/2 wie bei
  174 BPM und 1/16 sieht die Kurve gleich aus.
- **Kostet zur Laufzeit nichts.** Einmal beim Konfigurationswechsel gebacken, danach ein Tabellenzugriff.

**Was das kostet, und warum es für den Autogain zählt:** Ein Mittelwert über die Breite `w` dämpft jede
periodische Kurve. Für Sine ist der Faktor `sinc(w) = sin(πw)/(πw)`, bei `w = 0.4` also 0.76. Für Pulse mit
Duty `d < w` erreicht die Kurve den offenen Zustand **gar nicht** mehr: ihr Maximum ist `d/w`. Bei
`d = 0.25` und `w = 0.4` sind das 0.625, das Gate dämpft dann also auch im „offenen" Teil dauerhaft um
`0.375 · Depth · 36 dB`. Das ist gewollt — ein weit geglättetes kurzes Pulse *ist* ein leiser Effekt — aber
es senkt den Effektivwert deutlich, und genau darauf schaut die Messung nach diesem Modul.

### 6.4 Quellen

- Cableguys ShaperBox (VolumeShaper) — Handbuch, Verhalten von Smooth an Kanten, nicht der Code.
- Will Pirkle, *Designing Audio Effect Plugins in C++*, Kapitel über Tremolo/Amplitudenmodulation für die
  Abgrenzung Shaper gegen dynamisches Gate.
- Eigene Shape-Bibliothek, `docs/DSP_NOTES.md` ist hier die Quelle: die Formeln stehen in DESIGN 6 (D-63).

### 6.5 Fallstricke

- **Zipper an der Blockgrenze.** Die Phase kommt pro Sample aus der Clock, der Gain also auch. Wer den
  Gain einmal pro Block rechnet, bekommt bei 1/16 und 64 Samples eine Treppe — dieselbe Falle wie bei den
  Koeffizienten des Filters (D-77).
- **Depth und Mix zusammen.** Beide senken den Pegel, und beide werden von Amount skaliert. Die
  Kontrast-Regel misst sie deshalb zusammen (7.6), und der Autogain sieht ihr Produkt.
- **Die Tabelle ist zirkulär.** Ein Mittelwert, der am Rand abschneidet statt umzulaufen, macht aus einer
  periodischen Kurve eine mit einer Stufe bei Phase 0 — hörbar als Klick genau einmal pro Zyklus.
- **Smooth = 0 gibt es nicht.** Die Range beginnt bei 5 %, weil eine ungeglättete Pulse-Kante ein Klick
  ist, kein Effekt.

### 6.6 Wie er getestet wird

- **Die dB-Kennlinie stimmt:** bei Tabellenwert 1 exakt 0 dB, bei 0 exakt `−Depth·36` dB, dazwischen linear
  in dB. Das fängt die lineare Fehlinterpretation.
- **Der Zyklus hängt an der Songposition**, nicht an einem Zähler: bei doppelter Blockgröße dieselbe Kurve,
  und beim Sprung an eine andere Songposition sofort der richtige Wert.
- **Mittelwert über eine Sine-Shape** gegen `sinc(w)` gerechnet, nicht gegen eine abgelesene Zahl.
- **Mutationsprobe:** Gain pro Block statt pro Sample. Muss als Seitenbänder in Blockrate messbar sein,
  mit derselben Methode wie beim Filter und beim Mix der Kette (`tests/Spectrum.h`).
- **Zweite Mutationsprobe:** lineare statt dB-Interpolation. Muss die Kennlinien-Prüfung reißen.

---

## 7. Space — Pan- und Width-Shaper

### 7.1 Was er tut

Er bewegt das Signal im Takt zwischen links und rechts und macht das Stereobild dabei breiter. Aus
Hörersicht ist es das, was einen statischen Loop atmen lässt, ohne ihn anzufassen: dieselben Töne, aber sie
stehen nicht mehr still.

Zwei Dinge, die nichts miteinander zu tun haben, sitzen deshalb im selben Modul: **Pan** ist eine Bewegung
über die Zeit, **Width** ist eine feste Dehnung des Seitensignals. Die Shape steuert nur das Pan.

### 7.2 Wie er aufgebaut ist

```
L,R ──► M/S ──► Width auf S ──► zurück nach L,R ──► Panning mit gleicher Leistung
                                                      (Position aus der Shape)
```

**Width über M/S.** `M = (L+R)/2`, `S = (L−R)/2`, dann `S' = S · width`, zurück als `L = M+S'`,
`R = M−S'`. Bei 100 % ist das die Identität — und zwar exakt, nicht näherungsweise, weil `M+S = L` und
`M−S = R` algebraisch gilt. Das ist die Prüfung, die zuerst geschrieben wurde.

**Panning mit gleicher Leistung.** Die Shape liefert `s ∈ [0,1]`, daraus wird eine Position
`p = (2s − 1) · PanAmount ∈ [−1,1]`, und die beiden Gains sind

```
L = cos((p + 1) · π/4)      R = sin((p + 1) · π/4)
```

Bei `p = 0` also beide `cos(π/4) = 0.707`, Summe der Quadrate 1. Lineares Panning wäre der naheliegende
Fehler: es hat in der Mitte 3 dB weniger Leistung als außen, und bei einer Bewegung über den Takt hört man
genau diese Delle als Pumpen im Rhythmus der Shape.

### 7.3 Mono-Eingang — der Fall, der in FL üblich ist (D-83)

Ein M/S-Prozessor braucht ein Seitensignal, und bei einem Mono-Eingang gibt es keins: `L = R`, also
`S = 0`. Width multipliziert dann null mit einer Zahl, was folgenlos ist. **Das Panning wirkt trotzdem**,
und das ist der interessante Teil: aus einem Mono-Signal wird durch die Pan-Bewegung ein Stereosignal, und
ab da hat auch Width wieder etwas zu tun.

Die Reihenfolge entscheidet also, ob Mono-Eingang etwas von Width mitbekommt. Umgesetzt ist **Width zuerst,
Panning danach** — bei Mono heißt das: Width tut nichts, das Panning erzeugt die Breite. Andersherum würde
Width die frisch gepannte Bewegung zusätzlich dehnen und aus 45 % Pan-Auslenkung bis zu 63 % machen, was
die dokumentierte Range still verlässt.

Der Prozessor läuft in der Kette immer zweikanalig; der Mono-Fall kommt als *Inhalt* an, nicht als
Kanalzahl. Trotzdem muss das Modul auch mit einem einzelnen Kanal aufgerufen werden können, ohne zu
schreiben, wo kein Puffer ist.

### 7.4 Quellen

- Will Pirkle, *Designing Audio Effect Plugins in C++*, Kapitel über Panning-Gesetze (gleiche Leistung
  gegen linear).
- Michael Gerzon zur M/S-Technik, über die Darstellung in der JUCE-Dokumentation zu `juce::dsp` hinaus
  nicht nötig: die Matrix ist zwei Zeilen.

### 7.5 Fallstricke

- **Beide Kanäle müssen denselben Schritt der Shape sehen.** Wer die Phase pro Kanal fortschreibt, bekommt
  ein Bild, das wandert, statt einer Bewegung, die beide Kanäle teilen.
- **Width über 100 % kann clippen.** Bei `width = 1.4` und stark gegenphasigem Material wird `L` bis zum
  1.4-fachen. Der Limiter im Glue fängt es, aber das Modul soll nichts weitergeben, was er auffangen muss —
  deshalb ist die Range auf 140 % begrenzt und nicht auf 200 % wie beim Performance-Regler.
- **Mono-Kompatibilität.** Width über 100 % heißt: was in der Summe verschwindet, war vorher schon
  gegenphasig. Das ist der Preis und keine Überraschung; 140 % ist konservativ genug, dass die Summe nicht
  einbricht.
- **Pan und Width zusammen** sind zwei Gründe, warum das Bild breiter wird. Die Kontrast-Regel misst nur
  Pan amount (7.6), was richtig ist: Width bewegt sich nicht.

### 7.6 Wie er getestet wird

- **Width 100 % ist bitgenau die Identität**, für jedes Material. Das fängt eine falsch aufgelöste
  M/S-Matrix sofort.
- **Mono-Eingang:** `L = R` hinein, Width 140 %, Pan 0 — heraus muss exakt dasselbe kommen, weil es kein
  Seitensignal gibt. Mit Pan ≠ 0 muss dagegen ein Stereosignal entstehen (D-83).
- **Gleiche Leistung:** über eine volle Shape-Periode gemessen muss `L² + R²` konstant sein. Lineares
  Panning reißt hier mit 3 dB Delle in der Mitte.
- **Ein Kanal allein** darf nicht abstürzen und nichts verändern: ohne zweiten Kanal gibt es weder Seite
  noch Panorama.
- **Mutationsprobe:** lineares statt Panning mit gleicher Leistung. Muss die Leistungsprüfung reißen.

---

## 8. Character — leichte Sättigung

### 8.1 Was er tut

Er nimmt dem Signal die Sprödigkeit, ohne dass man ihn als Effekt bemerkt. Vier Geschmacksrichtungen mit
demselben Aufbau: Vorverstärkung, Kennlinie, Rücknormierung, Tilt. Der Unterschied zwischen ihnen sind die
Harmonischen, die dabei entstehen — und ob sie gerade oder ungerade sind, hört man als „Röhre" oder „Band",
lange bevor man Verzerrung hört.

### 8.2 Wie er aufgebaut ist

```
x ──► Drive (dB) ──► Kennlinie ──► Rücknormierung ──► Tilt um 1 kHz ──► y
                     (vier Typen)   (Vollausschlag
                                     bleibt 1)
```

Die vier Kennlinien stehen mit Begründung in D-84. Kurz:

- **Tape** `tanh(g·x)/tanh(g)` — symmetrisch, ungerade Harmonische.
- **Tube** `(tanh(g·x + 0.3) − tanh(0.3)) / …` — asymmetrisch, gerade Harmonische, Gleichanteil abgezogen.
- **SoftClip** `x − x³/3` mit Sättigung außerhalb ±1.
- **Downsample-mild** — Tiefpass, dann Halten (D-46).

**Die Rücknormierung ist der Teil, den man weglassen möchte und nicht darf.** Ohne sie macht Drive das
Signal leiser (jede sättigende Kennlinie tut das) und erledigt damit dasselbe wie Mix. Zwei Regler, die
dasselbe tun, sind einer zu viel, und der Autogain arbeitet gegen beide. Mit Rücknormierung ändert Drive
den Klang und nicht die Lautstärke.

**Tilt.** Ein Tief- und ein Hochregal bei 1 kHz mit entgegengesetztem Vorzeichen. Bei Tone 0 exakt die
Identität — nicht „fast", weil die Neutral-Tabelle in 9.1 das verlangt: bei Amount 0 muss das Modul
wirklich nichts tun.

### 8.3 Age — und was davon fehlt (D-85)

DESIGN 5.2 bündelt unter Age zwei Dinge: **Höhenverlust** und **Wow/Flutter**. Gebaut ist der Höhenverlust:
ein Tiefpass, dessen Eckfrequenz mit Age von 20 kHz auf etwa 4 kHz fällt.

**Wow/Flutter fehlt, und zwar nicht aus Bequemlichkeit.** Tonhöhenmodulation braucht eine Delayline mit
moduliertem Lesepunkt, also eine Grundverzögerung. Character hat einen Mix, und die Kette mischt gegen den
**unverzögerten** Eingang — das ergäbe einen Kammfilter mitten im Signal. DESIGN 9.4 behauptet ausdrücklich,
kein Modul erzeuge interne Latenz, und genau diese Annahme bricht hier. Die Auflösung steht in D-85 und
gehört zusammen mit dem Oversampler der Distortion entschieden, der dasselbe Problem ein zweites Mal
mitbringt.

### 8.4 Quellen

- Airwindows-Quellcode (MIT) als Referenz für die Art, wie Sättigung ohne Oversampling brauchbar bleibt:
  flache Kennlinien, wenig Vorverstärkung.
- Will Pirkle, *Designing Audio Effect Plugins in C++*, Waveshaper-Kapitel für die kubische Kennlinie und
  die Asymmetrie als Quelle gerader Harmonischer.
- Shelving-Filter nach dem Audio-EQ-Cookbook, wie sie schon im Glue für die K-Gewichtung benutzt werden.

### 8.5 Fallstricke

- **Aliasing.** Jede Kennlinie erzeugt Harmonische über der Nyquist-Frequenz, und Character läuft
  **außerhalb** des Oversamplers (11.2). Deshalb sind die Drives klein (1–8 dB) und die Kennlinien flach;
  bei 8 dB auf einer `tanh` ist die dritte Harmonische rund 40 dB unter dem Grundton.
- **Gleichanteil bei Tube.** Eine asymmetrische Kennlinie erzeugt einen Offset. Er wird in der Formel
  abgezogen und nicht erst nachträglich weggefiltert, weil ein Hochpass die Asymmetrie mit wegnimmt.
- **Downsample ohne Vorfilter aliast** garantiert — das ist der ganze Punkt von D-46. Der Vorfilter muss
  aber auch **steil genug und tief genug** sitzen: das Halten ist ein Zero-Order-Hold, und dessen
  Sinc-Gewichtung hebt einen 3-kHz-Alias rund 9 dB über das an, was vom 9-kHz-Ton übrig ist, der ihn
  erzeugt hat. Vier Pole bei 3.5 kHz, nicht bei 6 kHz. Und über mehrere Frequenzen prüfen: bei 5 kHz
  Eckfrequenz sah 9 kHz fast brauchbar aus, während 11 kHz dreimal so schlecht war.
- **Tone 0 muss flach sein, nicht neutral.** Das Modul als Ganzes ist bei Tone 0 **nicht** die Identität —
  die Kennlinie sättigt weiter, und sie muss das auch nicht lassen: bei Amount 0 geht der **Mix** des
  Moduls auf 0, und die Kette blendet es vollständig aus (9.1). Der Tilt dagegen muss bei 0 flach sein,
  sonst färbt er ungefragt. Die erste Fassung dieser Notiz behauptete das Gegenteil.
- **Zwei Regale, nicht zweimal dasselbe.** Ein Tilt braucht ein Tief- **und** ein Hochregal. Zweimal das
  Tiefregal mit entgegengesetztem Vorzeichen hebt sich exakt auf, und der Tilt misst sich bei jeder
  Einstellung flach — genau das war der erste Anlauf.
- **`reset()` darf nur den Zustand löschen, nicht die Koeffizienten.** Ein `= {}` auf die ganze Struktur
  nimmt die Koeffizienten mit und macht aus dem Filter einen Draht. Der Alias-Test hat es gefasst.

### 8.6 Wie er getestet wird

- **Kennlinien-Endpunkte:** alle vier bilden 0 auf 0 und ±1 auf ±1 ab. Das fängt eine vergessene
  Rücknormierung sofort.
- **Monotonie:** jede Kennlinie ist über den ganzen Bereich monoton steigend. Eine, die umkehrt, klingt
  nicht nach Sättigung, sondern nach Foldback — das ist die Distortion, nicht dieses Modul.
- **Harmonische:** ein Sinus hinein, Spektrum heraus. Tape und SoftClip dürfen nur ungerade Harmonische
  erzeugen, Tube muss eine messbare zweite haben. Das ist die eigentliche Prüfung, ob die Typen sich
  unterscheiden — Kennlinien sehen sich alle ähnlich, ihre Spektren nicht.
- **Tone 0 ist bitgenau die Identität.**
- **Mutationsprobe:** Rücknormierung weglassen — **am SoftClip**, nicht am Tape. Auf einer `tanh` bei den
  hier erlaubten 1–8 dB ist `tanh(2.51) = 0.987`, die Rücknormierung also 0.11 dB wert und die Probe
  blind. Auf der kubischen Kennlinie sättigt derselbe Drive auf zwei Drittel, dort sind es 3.5 dB. Welchen
  der vier Typen man misst, entscheidet, ob die Probe etwas sieht.

---

## 9. Modulation — Chorus, Flanger, Phaser

### 9.1 Was sie tun

Alle drei bewegen etwas langsam hin und her und mischen das Ergebnis mit dem Original. Der Unterschied
liegt darin, **was** bewegt wird:

- **Chorus** — zwei oder drei Kopien, jede um 5–25 ms verzögert, jede leicht anders moduliert. Klingt nach
  mehreren Spielern, nicht nach einem Effekt.
- **Flanger** — eine Kopie, 0.5–8 ms, mit Rückkopplung. Die kurze Verzögerung macht einen Kammfilter,
  dessen Zinken über den Takt wandern; das ist das Düsenjäger-Geräusch.
- **Phaser** — gar keine Verzögerung, sondern vier bis acht Allpass-Stufen, deren Eckfrequenz wandert. Die
  Kerben entstehen erst beim Mischen mit dem Original.

Chorus und Flanger sind dasselbe Verfahren in zwei Größenordnungen. Der Phaser ist ein anderes.

### 9.2 Wie sie aufgebaut sind

```
LFO (synced oder frei, pro Kanal versetzt)
  │
  ├─ Chorus  ──► 2–3 Delaylines 5–25 ms, kubisch interpoliert ──► Summe / Stimmenzahl
  ├─ Flanger ──► 1 Delayline 0.5–8 ms mit Rückkopplung + DC-Blocker
  └─ Phaser  ──► 4/6/8 Allpässe erster Ordnung, Eckfrequenz moduliert, mit Rückkopplung
```

**Stimmenzahl und Stufenzahl stehen im Recipe** (D-86). Die Spezifikation nannte „2–3" und „4–8", ohne zu
sagen, ob gewürfelt oder fest — gewürfelt, und damit gehören sie hinein: was variiert und nicht im Recipe
steht, ist weder aus dem Seed reproduzierbar noch im Panel editierbar.

**Der LFO hängt an der Songposition** (synced) oder am absoluten Sample-Index (frei). Beides ist
deterministisch; ein freilaufender Oszillator mit eigenem Zustand wäre es nicht.

**Spread** versetzt den LFO zwischen links und rechts um bis zu eine halbe Periode. Bei 0 bewegen sich
beide Kanäle gemeinsam, bei 100 % gegenläufig — das ist der Unterschied zwischen „breiter" und „wandernd".

### 9.3 Die Verzögerung ist hier der Effekt, nicht Latenz

Chorus und Flanger haben eine Grundverzögerung, und bei Character wäre genau das ein Problem gewesen
(D-85): die Kette mischt gegen den unverzögerten Eingang, was einen Kammfilter ergibt. **Hier ist der
Kammfilter der Effekt.** Ein Flanger *ist* ein Kammfilter aus verzögerter und unverzögerter Kopie; würde
man die Verzögerung kompensieren, bliebe nichts übrig. Deshalb meldet dieses Modul keine Latenz und darf es
auch nicht.

Der Unterschied ist nicht technisch, sondern eine Frage der Absicht: bei Character soll die Verzögerung
unhörbar sein, hier soll sie gehört werden.

### 9.4 Quellen

- Jon Dattorro, *Effect Design Part 2* (JAES 1997) — Chorus und Flanger, Modulationstiefen, warum
  Interpolation nötig ist.
- Will Pirkle, *Designing Audio Effect Plugins in C++* — Phaser als Kette von Allpässen erster Ordnung,
  und warum gerade Stufenzahlen.
- Julius O. Smith, *Physical Audio Signal Processing* — Allpass-Struktur.

### 9.5 Fallstricke

- **Zipper beim Delay-Lesepunkt.** Der Lesepunkt bewegt sich pro Sample; ohne Interpolation klingt ein
  Chorus wie ein kaputtes Sample-Rate-Konvertierung. Kubisch reicht hier, weil die Bewegung langsam ist.
- **Rückkopplung ohne Grenze.** Beim Flanger geht die Rückkopplung bis 30 %; der Pfad ist geklemmt, und ein
  DC-Blocker sitzt darin, weil sonst ein Gleichanteil hochläuft (dieselbe Falle wie beim Delay, D-67).
- **Chorus hat keinen Feedback-Parameter** (F-1). Er steht im Recipe, wird bei Chorus aber nicht gelesen
  und nicht angezeigt.
- **Ungerade Allpass-Stufen** setzen eine Kerbe dorthin, wo ihr Partner sein sollte. Deshalb nur 4, 6, 8.
- **Der Phaser braucht Rückkopplung, um nach Phaser zu klingen.** Ohne sie sind die Kerben flach und das
  Ergebnis klingt nach einem müden Chorus.

### 9.6 Wie sie getestet werden

- **Chorus: die Stimmenzahl ist hörbar** — mit drei Stimmen ist die Modulationsbreite des Ergebnisses
  messbar anders als mit zwei. Sonst wäre der neue Recipe-Parameter Zierde.
- **Phaser: die Kerbenzahl stimmt.** Bei `n` Allpass-Stufen hat das Spektrum `n/2` Kerben. Gezählt wird im
  Spektrum, nicht behauptet.
- **Flanger: DC läuft nicht hoch.** Gleichanteil hinein, nach zehn Sekunden darf am Ausgang keiner stehen.
- **Alle drei: Mix 0 gibt den Eingang zurück** — das macht die Kette, aber der Test hält fest, dass das
  Modul nichts in den Puffer schreibt, was danach nicht mehr herausgerechnet werden kann.
- **Determinismus:** derselbe Seed, zwei Blockgrößen, identische Ausgabe. Der LFO hängt an der
  Songposition, nicht an einem Zähler — dieselbe Prüfung wie beim Gate.
- **Mutationsprobe:** lineare statt kubischer Interpolation im Chorus. Muss als Seitenbänder messbar sein.

---

## 10. Distortion — aggressiv, im Oversampler

### 10.1 Was sie tut

Sie macht aus einem Ton einen anderen. Character hört man als Wärme, Distortion hört man als Verzerrung —
das ist kein Unterschied im Verfahren, sondern in der Dosis und in der Schärfe der Kennlinie.

Fünf Varianten, und sie unterscheiden sich nicht in der Stärke, sondern in der **Art** der Obertöne: eine
Ecke (HardClip), eine Umkehr (Foldback), eine weiche Begrenzung (Waveshaper), eine Quantisierung
(Bitcrush) und eine Multiplikation mit einem Fremdton (RingMod). Die Formeln und die Begründung stehen in
D-89.

### 10.2 Wie sie aufgebaut ist

```
x ──► Oversampler 4× ──► [Tone pre] ──► Kennlinie ──► [Tone post] ──► Downsampler ──► y
        (läuft immer)
```

**Der Oversampler läuft immer** — auch bei Bypass, auch wenn das Modul gar nicht im Rezept steht. Sonst
schwankte die gemeldete Plugin-Latenz mit dem Seed, und das verbietet CLAUDE.md. Bei Bypass ist die
Kennlinie die Identität; der Pfad bleibt, die Latenz auch (D-44).

**Warum überhaupt 4×.** Eine harte Ecke erzeugt Harmonische, die nur mit `1/n` abfallen. Bei einem 5-kHz-Ton
liegt die dritte Harmonische bei 15 kHz, die fünfte bei 25 kHz — letztere faltet bei 48 kHz Samplerate auf
23 kHz zurück, die siebte auf 13 kHz, und ab da liegen die Rückläufer **mitten im Nutzband** und wandern
beim Spielen einer Tonleiter in die Gegenrichtung. Das ist der Klang, den man als „digital" erkennt, und er
ist nicht zu reparieren, nur zu vermeiden.

**Die Latenz ist die des Oversamplers**, auf ganze Samples gerundet und wie bei jedem anderen Modul
gemeldet; die Kette verzögert den modul-eigenen Dry-Pfad um genau diesen Betrag (D-85). Die
Sonderbehandlung, die DESIGN 9.4 früher für genau dieses Modul vorsah, ist damit ersatzlos weg.

Bleibt ein Rest von unter einem halben Sample zwischen der echten (gebrochenen) FIR-Latenz und der
gemeldeten ganzen. Der erzeugt keinen Kammfilter: die erste Auslöschung eines Versatzes von einem halben
Sample läge bei der Samplerate selbst, also weit über Nyquist. Was bleibt, ist eine minimale Höhenneigung.

### 10.3 Quellen

- JUCE `juce::dsp::Oversampling` — FIR-Equiripple-Variante, weil sie linearphasig ist und die Latenz damit
  eine reine Verzögerung ist und keine Verschmierung.
- Will Pirkle, *Designing Audio Effect Plugins in C++* — Waveshaper-Kapitel, Foldback.
- Julius O. Smith, *Physical Audio Signal Processing* — warum eine Ecke im Zeitbereich ein `1/n`-Spektrum
  hat.

### 10.4 Fallstricke

- **Bypass ist nicht bitgenau Dry.** Der Oversampler läuft, also geht das Signal durch zwei FIR-Filter.
  DESIGN 14 verlangt deshalb für dieses eine Modul „Differenz unter −120 dBFS" statt Bitgleichheit (D-44).
- **Gleichanteil bei Foldback.** Die Faltung ist symmetrisch, erzeugt also keinen Offset — anders als eine
  asymmetrische Kennlinie. Trotzdem geprüft, weil eine falsch geschriebene Faltung leicht einen erzeugt.
- **Bitcrush und Oversampling beißen sich.** Im 4× hochgetasteten Pfad hält die Dezimierung viermal so
  viele Samples; der Halte-Zähler muss deshalb im oversampelten Takt laufen und die Rate entsprechend
  skaliert werden, sonst klingt Bitcrush bei 4× wie bei 1× mit einem Viertel der Rate.
- **RingMod braucht eine Phase, die an der Songposition hängt**, nicht an einem Zähler — sonst ist der
  Render nicht reproduzierbar.

### 10.5 Wie sie getestet wird

- **Kennlinien-Endpunkte und Monotonie:** wie bei Character, aber Foldback ist ausdrücklich **nicht**
  monoton, und der Test hält das als Eigenschaft fest statt es zu übersehen.
- **Bypass unter −120 dBFS** gegen das Trockensignal (D-44).
- **Latenz konstant** und unabhängig davon, ob das Modul im Rezept steht.
- **Ganzzahlige Bits und Rate** (D-54): die Quantisierungsstufen müssen abzählbar sein.
- **Mutationsprobe:** Oversampler abschalten, Sinus-Sweep durch HardClip bei vollem Drive. Die Rückläufer
  müssen als Energie **unterhalb** des Grundtons messbar sein — ein Sweep nach oben erzeugt Aliasprodukte,
  die nach unten laufen, und genau diese Gegenläufigkeit trennt sie von echten Harmonischen.

---

### 10.6 Tone und die Pre/Post-Entscheidung (D-98)

Beide Parameter standen seit Phase 0 in DESIGN 5.2 und in der Skizze oben — und waren nie gebaut. Der
Generator würfelte sie, der Seed trug sie, das Modul las sie nicht (D-98).

**Was Tone tut.** Eine Kippe, kein Filter mit Eckfrequenz zum Einstellen: ein Wert zwischen −6 und +3
neigt das Spektrum um diesen Betrag, dunkel nach hell. Aufgebaut als **ein Einpol bei 800 Hz**, dessen
Ausgang der Tiefenanteil ist und dessen Differenz zum Eingang der Höhenanteil:

```
tief  = Einpol(x, 800 Hz)
hoch  = x − tief
y     = tief · 10^(−t/40) + hoch · 10^(+t/40)
```

Bei `t = 0` ist das die Identität, bitgenau — was wichtig ist, weil die Mitte des Bereichs der häufigste
Wert ist und ein Modul, das dort etwas tut, seine Neutralstellung verliert. Die Aufteilung in ±t/40 hält
die Summe der beiden Hälften bei 0 dB in der Mitte des Bandes.

**Warum 800 Hz.** Der Drehpunkt soll unter dem Bereich liegen, in dem Verzerrung ihre Obertöne ablegt,
sonst hebt die Kippe genau das an, was die Kennlinie gerade erzeugt hat, und der Regler wirkt nur noch als
Schärfe. 800 Hz sitzt unter den ersten Harmonischen der meisten Grundtöne und lässt die Kippe als
Klangfarbe wirken, nicht als Verzerrungsmenge.

**Pre oder Post — und warum das kein Detail ist.** Dieselbe Kippe vor und nach der Kennlinie sind zwei
verschiedene Effekte:

- **Pre** ändert, *was* verzerrt wird. Mehr Höhen vor einer Ecke heißt, dass die Höhen zuerst anschlagen;
  die Verzerrung folgt der Klangfarbe. Das ist der Regler, den ein Gitarrenverstärker vor der Röhre hat.
- **Post** ändert, *was von der Verzerrung übrig bleibt*. Die Obertöne sind schon da und werden gewichtet.
  Das ist eine Blende hinter dem Zerren.

Beides ist musikalisch sinnvoll, beides klingt anders, und 50/50 in DESIGN heißt: der Seed entscheidet.

**Wo im Signalweg.** Innerhalb des Oversamplers, direkt neben der Kennlinie — sonst filtert Pre etwas, das
danach noch durch den Aufwärtsfilter läuft, und Post etwas, das vor dem Abwärtsfilter liegt. Die Kippe
gehört in denselben Takt wie die Nichtlinearität, die sie formt.

**Fallstricke.** Der Einpol hält Zustand pro Kanal **im oversampelten Takt**; er gehört in `reset()`. Bei
Bypass läuft er nicht mit — die Kennlinie ist dann die Identität, und eine Kippe auf einem unverzerrten
Signal wäre eine Klangänderung, die das Rezept nicht bestellt hat.

---

## 11. Noise — Textur, an das Signal gekoppelt

### 11.1 Was es tut

Es legt eine Schicht unter das Signal, die nicht aus ihm stammt: Bandrauschen, Plattenknistern, ein
Radio zwischen zwei Sendern. Anders als jedes andere Modul **ersetzt** es nichts, es kommt dazu — deshalb
hat es keinen Mix (DESIGN 5.2), sondern einen Pegel.

Und es ist das einzige Modul mit **Zufall zur Laufzeit**. Alle anderen sind Funktionen ihres Eingangs; dieses
erzeugt Material. Genau deshalb ist der Determinismus hier die harte Anforderung und nicht eine
Selbstverständlichkeit.

### 11.2 Wie es aufgebaut ist

```
sampleIndex ──► hash(seed, "noise", sampleIndex, channel) ──► Quelle ──► Tone ──► × Pegel·Hüllkurve^Follow
                                                              (5 Typen)                      ▲
Eingang ──────────────────────────────────────────────────────────────► Hüllkurvenfolger ────┘
```

**Der Zufall ist eine Funktion der Sampleposition, kein laufender Zustand** (CLAUDE.md). Kein PRNG, der
weitergedreht wird — bei Sampleposition `n` steht der Wert fest, egal ob dieser Block bei 0 oder bei 44100
anfing, egal wie groß er ist, egal wie oft vorher gerendert wurde. Ein Loop-Sprung liefert damit dieselben
Samples wie beim ersten Durchlauf, und das ist der Unterschied zwischen „derselbe Takt" und „ähnlicher Takt".

**Die fünf Typen und das Ereignismodell** stehen in D-92. Kurz: drei Dauerquellen (weiß, rosa,
bandbegrenzt) und zwei ereignisbasierte (Vinyl mit Teppich plus Knacksern, StaticBurst nur Knackser),
beide mit Poisson-verteilten Ereignissen, deren Beginn, Länge, Amplitude und Vorzeichen alle aus demselben
Hash mit verschiedenen `purpose`-Werten kommen.

**Die Pegelkopplung ist `Pegel · Hüllkurve^Follow`**, nicht `(1−Follow) + Follow·Hüllkurve`. Der Unterschied
ist der ganze Zweck: die zweite Form lässt bei Stille einen Rest stehen, die erste nicht (D-92).

### 11.3 Quellen

- `hash`/`splitmix64` aus `core/Hash.h`, also dieselbe Maschinerie wie der Generator — kein zweites
  Zufallsverfahren im Projekt.
- Voss-McCartney für rosa Rauschen, hier als Filternetzwerk statt als Oktavregister, weil ein Register
  Zustand wäre und die Sampleposition nicht mehr allein bestimmen würde, was herauskommt.

### 11.4 Fallstricke

- **Ein Filter ist Zustand.** Rosa und bandbegrenztes Rauschen brauchen Filter, und ein Filter hängt an
  seiner Vorgeschichte. Nach einem Loop-Sprung ist der Filterzustand deshalb *nicht* derselbe wie beim
  ersten Durchlauf. Die **Quelle** ist reproduzierbar, das Filterergebnis nur bis auf sein Einschwingen —
  bei 20 ms Zeitkonstante ist das nach einem Takt bedeutungslos, aber es ist keine Bitgleichheit und wird
  hier nicht als solche behauptet.
- **Gleichanteil.** Knackser mit immer gleichem Vorzeichen erzeugen einen Offset, der sich über den Verlauf
  aufsummiert. Das Vorzeichen wird deshalb gezogen.
- **Stille.** Ohne Kopplung rauscht es in den Pausen weiter, und genau dort fällt Rauschen auf.
- **Der Pegel ist in dBFS gewürfelt** (−40…−24, für Vinyl und StaticBurst −40…−32), nicht relativ zum
  Eingang. Die Kopplung macht daraus einen relativen Pegel.

### 11.5 Wie es getestet wird

- **Zweimal rendern, Hash vergleichen.** Die Grundforderung.
- **Zwei Blockgrößen, Hash vergleichen.** Der Sample-Index wird pro Block gesetzt und im Block
  hochgezählt; eine Verwechslung von „Position im Block" und „Position im Song" fällt nur hier auf.
- **Loop-Sprung.** Denselben Abschnitt zweimal rendern, einmal am Stück und einmal nach einem Sprung
  zurück. Driftet der Index statt zu springen, klingt der zweite Durchlauf anders.
- **Stille bleibt still.** Nullsignal hinein, bei jedem Follow-Wert: der Ausgang muss exakt null sein.
- **Ereignisliste gegen Rückschau, Sample für Sample.** Siehe 11.6.
- **Mutationsprobe:** der Zufall aus einem laufenden Zähler statt aus der Sampleposition. Muss den
  Blockgrößen- **und** den Loop-Test reißen.

### 11.6 Das Ereignismodell: von der Rückschau zur Liste (D-93)

**Die Frage, die das Modell beantworten muss:** liegt dieses Sample in einem Knackser? Ein Knackser wird
durch seine Startposition vollständig beschrieben — Länge, Amplitude und Vorzeichen kommen aus dem Hash an
dieser Position. Ob bei Sample `n` einer klingt, hängt also davon ab, ob in den letzten `maxLength` Samples
einer begonnen hat.

**Die erste Formulierung** hat genau das gefragt, und zwar bei jedem Sample neu: eine Schleife über bis zu
2881 Samples Rückschau (60 ms bei 48 kHz), mal zwei Kanäle. Sie war richtig und zustandslos, und das war
der Punkt — eine Liste, die man mitschleppt, ist Vorgeschichte, und Vorgeschichte überlebt keinen
Loop-Sprung. Sie kostete **1.5 % eines Kerns**, mehr als jedes andere Modul.

**Die zweite Formulierung** hält die klingenden Ereignisse in einer festen Liste (64 Plätze, im Mittel
belegt: gut einer) und schreibt sie im Block fort. Pro Sample ist das ein Hash für „beginnt hier einer?"
plus eine Schleife über die wenigen, die gerade klingen.

**Was die Zustandslosigkeit rettet:** die Liste wird nicht *mitgeschleppt*, sondern *hergeleitet*. Sie darf
nur dann fortgeschrieben werden, wenn der Block dort weitergeht, wo der letzte aufgehört hat, und sich an
den Ereignissen nichts geändert hat. Sonst wird sie aus der absoluten Position neu abgeleitet — dieselbe
Rückschau wie vorher, aber einmal statt 2881-mal. Drei Anlässe:

1. **Sprung in der Songposition** (Loop, Locator, Start mitten im Takt),
2. **Typwechsel** (Vinyl und StaticBurst haben verschiedene Ereignislängen),
3. **Änderung der Ereignisrate**.

Der dritte Punkt ist der Grund, warum **Density als einziger Parameter dieses Moduls nicht geglättet
wird**. Density ist eine *Rate*, keine Verstärkung: sie springen zu lassen ändert, wie oft der nächste
Knackser beginnt, und lässt die schon klingenden in Ruhe — es gibt nichts, was zippern könnte. Würde sie
geglättet, hätte die Wahrscheinlichkeit bei jedem Sample einer 20-ms-Rampe einen anderen Wert, und die
Liste müsste bei jedem davon neu hergeleitet werden. Das wäre genau die Rückschau, die hier verschwinden
soll.

**Wie das geprüft wird:** die alte Formulierung bleibt als `EventMode::perSampleLookback` stehen. Sie ist
die Definition, die Liste ist die Optimierung, und ein Test rendert beide und vergleicht **bitgenau** —
bei voller Dichte (20 Ereignisse pro Sekunde), bei drei Blockgrößen und nach einem Rücksprung.

**Was der Test nicht prüft, und das gehört dazu:** die Reihenfolge, in der gleichzeitig klingende
Ereignisse aufsummiert werden. Sie wurde durch Umdrehen der Schleife geprobt, und der Test blieb grün —
der Ausgang ist `float`, und die Unterschiede, die eine umsortierte `double`-Summe erzeugt, liegen
unterhalb des letzten Bits eines `float`. Die Reihenfolge im Code entspricht trotzdem der der Rückschau.

---

## 12. TailManager — der Kettenwechsel ohne Schnitt

### 12.1 Was es tut

Beim Shuffle wechselt die Kette: andere Module, andere Reihenfolge, andere Werte. Ohne Vorkehrung wird
dabei eine Reverbfahne **hart abgeschnitten** und eine Delayfahne mitten im Ausklang beendet. Das hört man
als Knacks, und zwar deutlicher als jeden einzelnen Modulwechsel.

Der TailManager lässt die alte Kette 300 ms weiterrechnen und blendet sie gegen die neue über. Die alte
Fahne klingt aus, die neue baut sich auf, und dazwischen liegt kein Schnitt.

### 12.2 Wie es aufgebaut ist

```
              ┌──────── Kette A (aktiv) ────────┐
Eingang ──┬──►│ Gate Filter … Glue             │──► × sin(t·π/2) ──┐
          │   └────────────────────────────────┘                   ├──► Ausgang
          │   ┌──────── Kette B (auslaufend) ───┐                   │
          └──►│ Gate Filter … Glue             │──► × cos(t·π/2) ──┘
              └────────────────────────────────┘
                                            t: 0 → 1 über 300 ms
```

**Zwei vollständige Ketten, nicht nur Delay und Reverb** (D-21). Würde man nur die Raummodule doppeln,
klickt jeder Wechsel der übrigen Module — 20 ms Glättung hilft nicht beim Hinzufügen oder Entfernen eines
Moduls, weil dort nicht ein Wert springt, sondern ein Signalweg.

**Zeigertausch, keine Zustandskopie** (DESIGN 11.4). Die auslaufende Kette *ist* die alte Instanz. Eine
Kopie müsste jeden Filterzustand, jede Delayline und jeden Hüllkurvenfolger mitnehmen; was dabei vergessen
wird, hört man.

**Equal Power, nicht linear.** Zwei unkorrelierte Signale addieren sich in der Leistung, nicht in der
Amplitude. Mit linearen Rampen (`g` und `1−g`) fällt die Summe in der Mitte auf 0.707 ab — ein hörbares
Loch. `sin` und `cos` über eine Viertelperiode halten `g₁² + g₂² = 1`.

**Beide Ketten haben dieselbe Latenz**, weil beide dieselben Module registriert haben und die Latenz die
Summe über die *registrierten* Module ist (D-85). Ohne das würde die Überblendung zwei gegeneinander
verschobene Signale mischen, also kammfiltern.

### 12.3 Der heikle Fall: dasselbe Modul mit geänderten Parametern

Der offensichtliche Fall — Reverb war an, ist jetzt aus — ist der einfache: die alte Instanz klingt aus,
die neue hat kein Reverb.

Der heikle Fall ist **Reverb an, bleibt an, aber mit anderer Size**. Beim Zeigertausch bekommt die neue
Kette eine **eigene, leere** Reverb-Instanz. Sie beginnt also bei Stille und baut sich über ihre eigene
Anstiegszeit auf, während die alte ausklingt. Das ist richtig so und genau der Grund für den Crossfade —
die Alternative wäre, die Koeffizienten im laufenden Hall umzuschalten, und das ist der Knacks, den man
vermeiden will.

Zwei Dinge müssen dafür stimmen:

- **Die eintretende Kette muss leer sein.** Sie ist die Instanz, die beim vorletzten Shuffle ausgelaufen
  ist, und trägt deren Delayline noch mit sich. Sie wird deshalb am Ende jedes Crossfades zurückgesetzt —
  dann, wenn sie ohnehin stumm ist, und nicht in dem Block, in dem sie gebraucht wird.
- **Die eintretende Kette darf ihre Blends nicht rampen.** Ihre modulinternen Mischungen werden auf die
  Zielwerte **gesetzt** (`snapBlends`), sonst liefe eine zweite Überblendung gegen die erste und das
  Ergebnis wäre weder equal power noch vorhersagbar.

### 12.4 Fallstricke

- **Zweiter Shuffle während eines Crossfades.** Mit zwei Instanzen ist keine dritte Kette frei. Wer die
  auslaufende einfach fallen lässt, schneidet sie bei ihrer momentanen Verstärkung ab — bei halber
  Überblendung ist das ein Sprung um 0.707, also lauter als der Knacks, den der ganze Aufbau vermeiden
  soll. Die gewählte Lösung steht in D-100.
- **Der Reset kostet.** Eine Kette zurückzusetzen heißt, rund 2 MB Puffer zu nullen, davon 1.5 MB
  Delayline. Das ist kein Allokieren und damit erlaubt, aber es ist eine Spitze von grob 150 µs in einem
  Block von 1.33 ms (64 Samples bei 48 kHz). Es passiert einmal pro Shuffle, am Ende des Crossfades.
- **Die Fadeposition ist Zustand, kein Songposition-Derivat.** Ein Shuffle ist eine Nutzerhandlung, kein
  musikalisches Ereignis; die 300 ms laufen ab dem Moment des Wechsels. Der Zähler wird pro Block um die
  tatsächliche Blocklänge erhöht, hängt also nicht von der Blockgröße ab.
- **Der Eingang muss beiden Ketten gleich zugehen.** Die aktive Kette schreibt in den Hostpuffer; die
  auslaufende braucht eine Kopie des *unveränderten* Eingangs. Die Kopie wird vor dem ersten
  Kettendurchlauf gezogen.

### 12.5 Wie es getestet wird

- **Reverbfahne überlebt den Shuffle.** Signal an, Signal aus, mitten in der Fahne shuffeln auf ein Rezept
  ohne Reverb: der Ausgang muss über die 300 ms stetig fallen und darf keinen Sprung enthalten.
- **Der heikle Fall.** Dasselbe Modul, andere Parameter — kein Sprung im Ausgang.
- **Kein Loch in der Mitte.** Gegen die naheliegende Fehlimplementierung: lineare statt equal-power Rampen.
  Die Probe muss den Test rot machen.
- **Die gemeldete Latenz bewegt sich während des Crossfades nicht.** Vom Nutzer als Test verlangt.
- **Sprungfreiheit als Zahl, nicht als Auge:** größter Betrag der Differenz zweier aufeinanderfolgender
  Samples über den Crossfade, verglichen mit demselben Maß im ungestörten Lauf.

---

## 11.7 Noise Tone — eine Kippe, die keinen Zustand haben darf (D-98)

Auch dieser Parameter stand in DESIGN 5.2 und in der Skizze in 11.2, wurde in `toneDb` eingelesen,
geglättet, pro Sample weitergedreht — und nie gelesen.

**Die Schwierigkeit ist nicht der Klang, sondern der Determinismus.** Ein gewöhnliches Kippfilter hält
Zustand, und für Vinyl, StaticBurst und TapeHiss ist bitgenaue Wiederholung nach einem Loop-Sprung
zugesichert (11.5). Ein Einpol wie bei Distortion würde diese Zusage brechen.

**Deshalb ein Nullstellenfilter statt eines Pols:**

```
y[n] = ( s[n] + a · s[n−1] ) / (1 + |a|)          mit   a = −(g − 1)/(g + 1),  g = 10^(t/20)
```

`s` ist das Quellsignal, und `s[n−1]` ist bei den zustandslosen Typen **selbst eine Funktion der
Position** — es gibt also nichts mitzuschleppen, was ein Sprung zerstören könnte. Bei `t = 0` wird `a = 0`
und das Filter zur Identität, wieder bitgenau in der Neutralstellung.

Die Kippe geht von Gleichanteil zu Nyquist: bei `t = +6` steht Nyquist 6 dB über Gleichanteil, bei
`t = −6` umgekehrt. Die Division durch `1 + |a|` hält den Spitzenwert bei eins, damit Tone nicht als
Pegelregler wirkt und die Pegelerhebung verschiebt.

**Wie `s[n−1]` nach einem Sprung entsteht.** Gehalten wird es pro Kanal, aber es wird nicht *mitgeschleppt*
— an denselben drei Anlässen, an denen die Ereignisliste neu hergeleitet wird (11.6), wird auch es neu
hergeleitet: die Liste wird bei `index − 1` aufgebaut, ein Sample vorgerechnet, und dessen Wert ist
`s[n−1]`. Danach steht die Liste genau dort, wo der Block sie braucht. Ein Sample Mehrarbeit pro Sprung.

**Für Pink und Radio gilt die Zusage ohnehin nicht** (11.4, Filterzustand), und dort ist das eine Sample
Vorlauf unschädlich.

**Fallstricke.** Ein Nullstellenfilter mit `a = −1` löscht den Gleichanteil vollständig und mit `a = +1`
Nyquist; der Bereich ±6 dB führt nur bis `|a| ≈ 0.33`, bleibt also weit davon entfernt. Und die Kippe sitzt
**vor** der Pegelkopplung, nicht danach — sonst würde sie die Hüllkurve mitfärben, die das Rauschen
steuert.

---

## 13. Unter welcher Bedingung ein Parameter überhaupt wirkt

Diese Liste entstand beim Bau des Wirkungstests (D-98). Er meldete im ersten Lauf **zwölf** tote
Parameter; **elf davon waren Lügen des Tests** — der Parameter wirkte, aber nicht unter den Bedingungen,
unter denen gemessen wurde. Jede dieser elf Fallen kostete einen Durchgang, und keine davon stand
irgendwo.

Sie steht hier und nicht als Kommentar im Test, weil sie **Wissen über die Module** ist, nicht über den
Test: wer ein Modul erweitert, eine Messung baut oder einen Parameter beurteilt, braucht sie genauso.

### 13.1 Parameter, die von einem anderen Parameter abhängen

| Modul | Parameter | Wirkt nur, wenn |
|---|---|---|
| Filter | Shape, Rate, Curve, Duty, Steps | **Sweep > 0.** Ohne Hub bewegt sich der Cutoff nicht, und dann ist die Form der Bewegung gegenstandslos |
| **alle sieben mit Shaper** | Shape, Shape rate, Shape phase, Shape curve | **Shape depth > 0** (D-127). Dasselbe Muster wie beim Filter, nur ausgesprochen: die Felder stehen immer im Panel, und bei Tiefe null sind sie folgenlos — bitgenau, nicht ungefähr. Das ist die Absicht, nicht ein Mangel: man dreht die Tiefe hoch, und die Form wirkt |
| Modulation | Shape, Shape rate, Shape depth, Shape phase, Shape curve | zusätzlich **Sync = synced** (D-127). Eine freie Rate läuft in Hertz und der Shaper in Notenwerten; zwei unverwandte Perioden übereinander sind ein Zufall, kein Rhythmus |
| Distortion | Bits | **Type = Bitcrush** |
| Distortion | Rate | **Type = Bitcrush** (Downsample-Faktor) |
| Distortion | Freq | **Type = RingMod** |
| Distortion | Tone, Pre/Post | **nicht bei Bypass** — die Kennlinie ist dann die Identität, und eine Kippe auf unverzerrtem Signal wäre eine Klangänderung, die das Rezept nicht bestellt hat |
| Modulation | Rate free | **Sync = frei.** Bei „synced" kommt die Rate aus dem Takt |
| Modulation | Rate sync | **Sync = synced** |
| Modulation | Voices | **Type = Chorus** |
| Modulation | Stages | **Type = Phaser** |
| Noise | Density | **Type = Vinyl oder StaticBurst.** Die drei Dauerquellen haben keine Ereignisse |
| Reverb | Decay, Predelay | Bereiche hängen vom **Typ** ab (`paramRange`), die Wirkung nicht |

### 13.2 Parameter, die eine Eigenschaft des Signals brauchen

| Modul | Parameter | Braucht |
|---|---|---|
| Space | Width | **Seitensignal.** Bei L = R ist die Seite null, und eine M/S-Breite kann daran nichts ändern |
| Glue | Width (Performance) | dasselbe |
| Delay | Ping pong | **Seitensignal**, sonst sind beide Kanäle ohnehin gleich |
| Space | Pan amount | einen **Verlauf über die Zeit** — bei stehendem Transport steht auch der Shaper |
| Delay | Feedback, Lo cut, Hi cut | **genug Renderlänge für Wiederholungen.** Bei 1/8 und 120 bpm ist die erste Wiederholung nach 250 ms; eine halbe Sekunde Messung zeigt eine, und die Filterwirkung wächst erst mit den weiteren |
| Noise | alle | ein **Eingangssignal** — die Kopplung `Pegel · Hüllkurve^Follow` ist bei Stille exakt null (D-92) |

### 13.3 Parameter, deren Enden dasselbe bedeuten

| Modul | Parameter | Warum |
|---|---|---|
| Space | Phase | **Zyklisch.** 0 % und 100 % sind derselbe Versatz in der Periode. Ein Vergleich der beiden Enden zeigt nichts; die Mitte schon |
| Gate | Phase | dasselbe, hier in vier Stufen (0, 25, 50, 75 %) — die Enden fallen nicht zusammen, aber der Abstand ist nicht monoton |

### 13.4 Was daraus für eine Messung folgt

1. **Alle Bereichsparameter des Moduls weit aufmachen**, bevor einer davon bewegt wird. Ein Mix am unteren
   Anschlag macht jeden anderen Parameter des Moduls stumm.
2. **Über jeden Auswahlparameter einzeln variieren**, nicht nur über den Typ.
3. **Das Testsignal muss stereo sein** — mit unterschiedlichen Kanälen, nicht zweimal demselben.
4. **Lang genug rendern**, dass zeitbasierte Module ihre zweite und dritte Wiederholung zeigen.
5. **Nicht nur die Enden vergleichen**, sondern auch die Mitte.

---

## 14. Analyzer — drei Bänder für die Wände

Spezifikation, kein Code: gebaut wird er in Phase 6 zusammen mit `StageView` Stufe 2. Er stand seit Phase 0
in der Sollstruktur (CLAUDE.md 3) und in DESIGN 16, ohne dass irgendwo stand, **was** er tut — D-94 hat das
als Lücke geführt, und das ist dieselbe Klasse wie die fünf Fälle aus D-98 und D-101.

### 14.1 Was er tut

Er liefert der GUI sechs Zahlen pro Bild: für jeden der beiden Kanäle die Lautstärke in drei Frequenzbändern.
Daraus zeichnet `StageView` die drei Wandschichten je Seite — nah = Bass, mittel = Mitten, fern = Höhen
(DESIGN 12.2). Mehr nicht. Er ist **kein Messgerät**: was er liefert, wird angesehen, nicht bewertet, und
keine Entscheidung im Plugin hängt davon ab.

### 14.2 Wie er aufgebaut ist

```
Ausgang der Kette ──┬─► Bandpass 40–200 Hz    ──► Gleichrichter ──► Follower ──┐
  (nach Glue,       ├─► Bandpass 200–2500 Hz  ──► Gleichrichter ──► Follower ──┼─► FIFO ──► GUI
   pro Kanal)       └─► Bandpass 2.5–12 kHz   ──► Gleichrichter ──► Follower ──┘
```

**Drei Bandpässe, keine FFT** (D-28). Eine FFT kostet einen Puffer, eine Fensterfunktion und eine
Blockgrößenabhängigkeit, und sie liefert 512 Zahlen, von denen drei gebraucht werden. Drei
State-Variable-Filter zweiter Ordnung kosten je sechs Multiplikationen pro Sample und Kanal.

**Bandgrenzen** aus D-28: 40–200 Hz, 200–2500 Hz, 2500–12000 Hz. Als SVF in TPT-Form (Zavalishin), Q = 0.7,
Mittenfrequenz geometrisch: 89 Hz, 707 Hz, 5477 Hz.

**Follower**: Attack 5 ms, Release 80 ms (D-28). Schnell genug, dass ein Schlag als Bewegung ankommt,
langsam genug, dass die Wand nicht flimmert.

### 14.3 Die Übergabe zur GUI

**Ein `std::atomic<float>` je Band und Kanal, nicht ein FIFO.** DESIGN 16 sagt „Lock-free-FIFO"; das ist
für diesen Zweck das falsche Werkzeug und die Abweichung wird hier begründet:

- Die GUI zeichnet mit 30 bis 60 Bildern pro Sekunde, der Audio-Thread erzeugt Werte mit der Blockrate
  (bei 512 Samples und 48 kHz rund 94 pro Sekunde). Ein FIFO würde die GUI zwingen, zwischen zwei Bildern
  ein bis drei Einträge zu lesen und zu verwerfen.
- **Es soll nichts nachgeholt werden.** Eine Wand zeigt den Jetzt-Zustand; ein Eintrag, der zwei Bilder alt
  ist, ist wertlos. Ein FIFO ist für Ströme, die vollständig ankommen müssen — dieser hier nicht.
- Sechs `float` sind einzeln atomar auf jeder Zielplattform. Es gibt keine Zusage, dass die sechs Werte
  **zueinander** aus demselben Block stammen, und die braucht es auch nicht: sie stünden sonst je 10 ms
  auseinander, und das sieht niemand.

Geschrieben wird **einmal pro Block**, nicht pro Sample: der Follower läuft pro Sample, der Wert wandert
am Blockende nach außen. `std::memory_order_relaxed` reicht, weil die sechs Werte untereinander keine
Ordnung brauchen.

**Wenn die Werte je zueinander gehören müssen** — etwa für eine Anzeige, die Bänder ins Verhältnis setzt —,
ist das der Punkt, an dem ein Dreifachpuffer wie in `ShuffleEngine` richtig wäre, nicht ein FIFO.

### 14.4 Wo er im Signalweg sitzt

**Nach Glue**, also am Ausgang des Plugins. Die Wände sollen zeigen, was herauskommt, einschließlich
Autogain und Limiter. Davor säßen sie vor der Lautheitskorrektur und zeigten eine Bewegung, die der Hörer
nicht hört.

Er läuft **immer**, auch wenn der Editor geschlossen ist. Die Alternative — bei geschlossener GUI
abschalten — bringt drei Filter pro Kanal an Rechenzeit ein und kauft dafür eine Verzweigung zwischen
GUI-Zustand und Audio-Pfad, die genau die Art Kopplung ist, die CLAUDE.md ausschließt. Falls sich die
Kosten je als spürbar erweisen, ist das eine gemessene Entscheidung und keine vorweggenommene.

### 14.5 Fallstricke

- **Determinismus gilt auch hier.** Der Analyzer hat Filterzustand und darf deshalb **nichts** an das
  Audio zurückgeben. Er liest und schreibt nach außen, sonst nichts. Damit bleibt der Renderpfad von ihm
  unberührt und die Golden-Tests bleiben gültig.
- **Denormals.** Drei Filter, die bei Stille austrudeln, sind drei Quellen für Denormals.
  `ScopedNoDenormals` deckt den ganzen `processBlock` ab; der Follower bekommt zusätzlich eine Schwelle,
  unterhalb derer er auf null gesetzt wird.
- **Stille muss null ergeben**, nicht einen Restwert — sonst stehen die Wände bei gestopptem Transport
  sichtbar über dem Boden. Das dauert rund 1.3 Sekunden (80 ms Release bis unter die Schwelle) und ist
  richtig so: die Wände sollen absinken, nicht umfallen.
- **Kein `juce::Random`, kein `std::chrono`** in der GUI-Animation, die daraus gespeist wird (D-29.3): die
  Sterne kommen aus `subSeed`, und die Wände aus diesen sechs Zahlen.

### 14.6 Wie er getestet wird

- **Ein Sinus in einem Band** hebt genau dessen Wert und lässt die anderen beiden unten. Drei Läufe, je
  89 Hz, 707 Hz, 5477 Hz.
- **Stille ergibt exakt null** in allen sechs Werten. Wie lange das dauert, bestimmt der Release: 80 ms
  Zeitkonstante heißt rund **1.3 Sekunden**, bis der Wert von einem üblichen Pegel unter die Nullschwelle
  fällt. Die Zusage ist „exakt null", nicht „schnell null" — eine erste Fassung dieses Abschnitts forderte
  200 ms und war damit in sich widersprüchlich.
- **Der Audio-Ausgang ist bitgenau derselbe** mit und ohne aktiven Analyzer. Das ist die Prüfung, die
  festhält, dass er nichts zurückgibt — und die Mutationsprobe dazu ist, den Follower-Wert in den
  Signalweg einzurechnen: sie muss rot werden.
- **Die Werte kommen in der GUI an**, geprüft über die atomaren Variablen statt über die Zeichenroutine.

---

## 15. Time — Ringbuffer, Slots, sechs Lesezeiger

**Noch kein Code.** Dieser Abschnitt entsteht vor der ersten Zeile (CLAUDE.md 1.1), und er fängt mit der
Lückenliste an, weil die Spezifikation hier dünner ist als bei jedem anderen Modul — Phase 5 hat an vier
Stellen gezeigt, wohin das führt (D-98, D-99, D-101, D-104).

### 15.1 Was fehlt in DESIGN 5.2 — die Liste vor dem Bauen

**Was dort steht:** Ringbuffer über zwei Takte; ein oder zwei Slots je Takt mit Position, Länge, Modus,
`every`, Speed, Smooth; Mix fest 100 %; Slot-Dauer von Position bis Taktende oder bis zum nächsten Slot;
Modus pro Slot; TapeStop darf in den nächsten Takt laufen; Scratch ist in D-15 definiert; Slots außerhalb
des Takts werden nicht gespielt; bei gestopptem Transport Bypass.

**Was fehlt:**

| # | Lücke | Warum es zählt |
|---|---|---|
| 1 | **Was die fünf übrigen Modi mit dem Lesezeiger tun.** Nur Scratch ist definiert (D-15). Für Repeat, Stutter, Reverse, HalfSpeed und TapeStop steht ein Name, keine Bewegung | Ein Name ist keine Spezifikation. Genau daran ist der Reverb-Typ gescheitert (D-99) |
| 2 | **Wo der Lesezeiger bei Slot-Beginn ansetzt.** Auf dem Material **vor** dem Slot oder ab der Slot-Position? | „Ab der Position" gibt es nicht: das Material liegt in der Zukunft. Es muss die Vergangenheit sein, und wie weit zurück, sagt niemand |
| 3 | **Stutters Beschleunigung 1.0–2.5× — beschleunigt was?** Die Abspielgeschwindigkeit oder die Verkürzung der Körner? | Zwei völlig verschiedene Effekte. Gross Beat verkürzt die Körner |
| 4 | **Die TapeStop-Bremskurve** — linear, exponentiell, quadratisch? | Bestimmt, ob es nach Bandmaschine oder nach Schnitt klingt. Siehe 15.4 |
| 5 | **Was nach dem Bremsende kommt** | Vom Nutzer ausdrücklich gefordert. Siehe 15.4 |
| 6 | **Interpolation.** TASKS sagt „kubisch", DESIGN sagt nichts, und welche kubische steht nirgends | Catmull-Rom und Hermite klingen verschieden |
| 7 | **Tempowechsel mitten im Slot** | Die Korn**länge** in Samples hängt am Tempo. Ändert sie sich mitten im Korn, springt der Lesezeiger |
| 8 | **Loop-Sprung mitten im Slot** | Siehe 15.3. DESIGN sagt nur „Ringbuffer wird nicht geleert" |
| 9 | **Die ersten zwei Takte**, in denen der Puffer noch keine Vergangenheit hat | Ein Slot, der Material vor dem Songanfang will, bekommt Stille — hörbar als Loch |
| 10 | **Wogegen Smooth überblendet.** DESIGN sagt „an Slot-Grenzen", aber es gibt **vier** Stellen: Slot-Eintritt, Slot-Austritt, Kornübergang und Scratch-Umkehrpunkt | Zwei davon liegen mitten im Slot |
| 11 | **`every` — gezählt ab wo?** Taktindex seit Songanfang modulo `every`, oder relativ zu etwas anderem? | Entscheidet, ob zwei Instanzen im selben Projekt synchron sind |
| 12 | **Was Amount mit Time macht.** Mix ist fest 100 %, folgt aber Amount (D-27) | Ein Repeat lässt sich nicht „zu 40 Prozent" abspielen. Entweder Amount steuert die Überblendung, oder es tut hier nichts |
| 13 | **Latenz.** Time liest ausschließlich Vergangenheit | Also null. Gehört hingeschrieben, weil die Kette die Summe über registrierte Module bildet |
| 14 | **Was außerhalb der Slots herauskommt** | Muss bitgenau der Eingang sein, sonst ist das Modul nie transparent |

Punkte 1 bis 6 und 10 bis 14 sind Festlegungen, die ich treffen und begründen kann — sie kommen als
Entscheidungseintrag, bevor Code entsteht. Punkte 7, 8 und 9 sind die schwierigen und stehen unten.

### 15.2 Der Ringbuffer

```
Schreibzeiger = absolutePosition mod ringLength          (nie hochgezählt, immer abgeleitet)
ringLength    = zwei Takte in Samples, bei prepareToPlay für das langsamste Tempo dimensioniert
```

**Der Schreibindex ist eine Funktion der Position, kein laufender Zähler.** Das ist dieselbe Regel wie
überall sonst (CLAUDE.md) und der Grund, warum ein Loop-Sprung den Puffer nicht leeren muss: Position *p*
landet immer an derselben Stelle im Ring, bei jedem Durchlauf.

### 15.3 Loop-Sprünge — die Frage, die vor dem Bauen zu klären war

**Das Problem, das Time von Noise unterscheidet.** D-93 konnte den Zustand aus der Position herleiten, weil
er aus einem Hash kam. Hier enthält der Puffer **echte Vergangenheit**, und nach einem Sprung an eine
Stelle, die nie gespielt wurde, gibt es sie nicht. Herleiten kann man sie nicht.

**Die Beobachtung, auf der die Lösung steht:** weil der Ring nach der Position indiziert wird, liegt an
Stelle *p* immer das Material, das beim **letzten Mal** an Position *p* gespielt wurde. Für einen Loop ist
das musikalisch genau richtig — Takt 3 Beat 3.5 ist bei jedem Durchlauf dasselbe. Ein Loop-Sprung
zurück findet also gültiges Material vor, und zwar ohne dass irgendetwas mitgeschleppt wird.

**Was fehlt, ist nicht das Material, sondern die Auskunft, ob es dort steht.** Deshalb:

```
Granulat von 64 Samples, je ein std::int64_t mit der absoluten Position seines Anfangs.
Lesen bei p ist gültig  ⟺  stamp[granuleOf(p)] == granuleStart(p)
```

- **Kosten:** zwei Takte bei 60 bpm und 48 kHz sind 384000 Samples, also 6000 Granulate, also 48 kB. Gegen
  1.5 MB Audio ist das nichts.
- **Auflösung reicht:** das kürzeste Korn ist ein 1/16, bei 174 bpm immer noch 86 ms. 64 Samples sind 1.3 ms.
- **Es löst alle drei Fälle mit einer Regel:** Loop-Sprung zurück (Stempel stimmen, Material gültig), Sprung
  an eine nie gespielte Stelle (Stempel stimmen nicht), und die ersten zwei Takte nach dem Songanfang
  (Stempel stimmen nicht) — Lücke 8 und 9 der Liste.

**Was bei ungültigem Material passiert:** der Slot greift **nicht**. Das Modul reicht den Eingang durch,
mit derselben 2–15-ms-Überblendung wie an jeder anderen Slot-Grenze. Musikalisch heißt das: beim ersten
Anspielen einer Stelle fehlt die Wiederholung, ab dem zweiten Durchlauf ist sie da. Das ist ehrlich und
knackt nicht — die Alternative wäre, Stille oder fremdes Material zu spielen, und beides ist schlimmer als
ein ausgelassener Effekt.

**Der Lesezeiger selbst wird nie mitgeschleppt.** Er ergibt sich in jedem Block aus Slot-Beginn, Modus und
der aktuellen Position — genau wie die Ereignisliste in D-93 aus der Position hergeleitet wird und nicht
aus ihrer eigenen Vergangenheit.

### 15.4 TapeStop — die Bremskurve und was danach kommt

**Die Kurve:** `speed(t) = (1 − t/T)²`, mit `T` der Bremsdauer (0.25–1.0 der Slot-Dauer, F-3).

Begründung: sie erreicht bei `T` **exakt** null, und ihre Steigung ist dort ebenfalls null — die Tonhöhe
gleitet hinunter und legt sich hin, statt abzureißen. Eine lineare Rampe kommt mit voller Steigung bei null
an und klingt nach Schnitt; eine Exponentialkurve erreicht die Null nie und braucht eine willkürliche
Abbruchschwelle.

**Was danach kommt: Stille.** DESIGN sagt bereits „die Stille danach gehört zum Effekt"; hier wird
festgelegt, was das heißt:

- **Stille bis zum Slot-Ende**, dann die normale Überblendung zurück auf den Eingang.
- **Nicht** das letzte Sample halten: das ist ein Gleichanteil, er knackt am Slot-Ende und er verschiebt den
  Autogain.
- **Nicht** das Trockensignal wieder einblenden: das widerspricht „die Stille gehört zum Effekt", und bei
  einer Bremsdauer von 0.25 wären drei Viertel des Slots gar kein Effekt mehr.
- Der Übergang in die Stille bekommt dieselbe Überblendung von 2–15 ms. Beim Erreichen von Geschwindigkeit
  null steht der Lesezeiger still, das Signal ist also bereits ein stehender Wert — ohne Ausblendung wäre
  auch das ein Gleichanteil.

**Nebenrechnung, die beim Bauen zu prüfen ist:** bei quadratischer Bremse legt der Lesezeiger über die
Bremsdauer nur `T/3` an Material zurück, bleibt also bis zu `2T/3` hinter dem Schreibzeiger. Bei maximaler
Bremsdauer von einem Takt sind das zwei Drittel eines Takts — weit innerhalb der zwei Takte des Rings.

### 15.5 Die Bar-Clock und der Bypass

**Time liest ausschließlich die echte Songposition** (`ppqPosition` vom Host), nie die Fallback-Clock. Bei
gestopptem Transport geht es auf Bypass, mit 20 ms Ein- und Ausblendung (DESIGN 11.3, D-29.2).

**Zwei Fälle, die dabei getrennt zu prüfen sind** — der zweite ist der, den der Nutzer genannt hat:

1. **Transport steht.** `isPlaying == false` → Bypass. Geradeaus.
2. **Transport startet mitten im Takt.** `isPlaying` wird bei einer Position wahr, die kein Taktanfang ist.
   Dann gilt: ein Slot, dessen Position in diesem Takt bereits vorbei ist, spielt in diesem Takt nicht —
   das folgt daraus, dass die Slot-Position aus `ppq mod Taktlänge` kommt und nicht aus einem Zähler. Und
   der Ring hat keine Vergangenheit, also greifen die Stempel aus 15.3 und der Slot lässt aus, bis genug
   gespielt wurde. **Beides fällt aus dem Entwurf heraus und ist deshalb genau das, was ein Test festhalten
   muss** — sonst ist es eine Behauptung.

### 15.6 Fallstricke

- **Der Lesezeiger darf den Schreibzeiger nie überholen.** Er liest Vergangenheit; überholt er, liest er
  Material, das noch nicht geschrieben ist. Bei HalfSpeed und TapeStop wandert er systematisch zurück, bei
  Repeat springt er periodisch — beides zu clampen und zu testen.
- **Kornübergänge sind Sprungstellen**, auch wenn Anfang und Ende musikalisch passen. Jede Wiederholung
  braucht die Überblendung, nicht nur die Slot-Grenze.
- **Tempowechsel mitten im Slot** (Lücke 7): die Korn­länge in Samples ändert sich. Festzulegen ist, ob das
  laufende Korn seine Länge behält oder mitzieht. Vorschlag für die Entscheidung: **behalten**, und erst
  das nächste Korn mit der neuen Länge beginnen — sonst springt der Lesezeiger mitten im Korn.
- **Null Latenz**, weil nur Vergangenheit gelesen wird.
- **Außerhalb der Slots bitgenau der Eingang.** Das ist prüfbar und gehört geprüft.

### 15.7 Wie es getestet wird

- **Sitzt es auf dem Grid?** Ein Klick auf jeder Sechzehntel, Repeat ab 3.5: die Wiederholungen müssen auf
  den Sechzehnteln liegen, bei 90, 128 und 174 bpm.
- **Loop-Sprung.** Denselben Takt zweimal spielen, einmal durchlaufend und einmal nach einem Sprung: ab dem
  zweiten Durchlauf identisch. Beim ersten darf der Slot auslassen — und genau das ist zu prüfen, nicht
  wegzumitteln.
- **Sprungfreiheit als Zahl**, wie beim TailManager: größte Differenz zweier aufeinanderfolgender Samples
  über die Slot-Grenzen, gegen denselben Wert im ungestörten Lauf.
- **TapeStop endet in Stille**, exakt null, nicht in einem gehaltenen Wert.
- **Bypass bei stehendem Transport** und **bei einem Start mitten im Takt** (15.5).
- **Außerhalb der Slots bitgenau der Eingang.**
- **Mutationsprobe:** der Schreibzeiger als laufender Zähler statt aus der Position. Muss den Loop-Test
  reißen — dieselbe Probe wie bei Noise (D-92), und dort hat sie genau das getan.

---

## 16. Pitch — statische Tonhöhenverschiebung

Pflichtabschnitt nach CLAUDE.md 1.1, geschrieben **vor** dem ersten Modul-Code. Der anspruchsvollste
DSP-Baustein im Projekt, deshalb steht der Verfahrensvergleich hier ausführlicher als sonst.

### 16.1 Was es tut

Das Modul verschiebt die Tonhöhe des Wet-Pfads um einen festen Betrag, ohne die Abspielgeschwindigkeit zu
ändern. Aus Sicht des Hörers: eine zweite Stimme, die dasselbe spielt, aber höher oder tiefer — bei
kleinen Beträgen ein Andicken, bei ±5 oder ±7 Halbtönen eine Quarte oder Quinte darüber, bei negativen
Werten ein Untergrund.

Zwei Größen, die getrennt bleiben: **Semitones** in ganzen Halbtönen (das musikalische Intervall) und
**Detune** in Cent (die Verstimmung, die das Andicken macht). Detune ist immer aktiv, auch bei 0 Halbtönen
— genau dann ist das Modul ein Verstimmer und sonst nichts, und das ist ein gewollter Zustand.

### 16.2 Die drei Verfahren, gegeneinander

Die Anforderung entscheidet, und sie ist ungewöhnlich scharf: **das Material ist beliebig.** ShuffleFX
sitzt auf einem Mixer-Kanal in FL, und was dort ankommt, ist eine Drumloop so oft wie ein Pad, ein ganzer
Mix so oft wie eine einzelne Spur. Ein Verfahren, das eine Grundfrequenz braucht, scheidet damit aus, bevor
über Qualität geredet wird.

| | **Phase-Vocoder** mit Phasenfortführung | **PSOLA** | **Delayline-Crossfade** |
|---|---|---|---|
| Prinzip | STFT, Phase pro Bin fortgeschrieben, Resynthese mit verändertem Hop | Perioden im Zeitbereich finden, Kopien dichter oder weiter legen | Zwei Lesezeiger laufen mit abweichender Rate durch eine Delayline, überblendet |
| Polyphones Material | **ja** — das ist sein Hauptvorteil | **nein** — braucht Pitch-Marken, also eine Grundfrequenz | ja, aber mit Artefakt (unten) |
| Transienten | **schlecht** — bekannter Schwachpunkt, verschmiert | gut | gut, die Transiente läuft einfach durch |
| Latenz | Fensterlänge: 2048 @ 48 kHz = **42.7 ms**, 1024 = 21.3 ms | gering | **keine gemeldete** (siehe 16.4) |
| Rechenzeit | eine FFT hin und eine zurück pro Hop — der mit Abstand teuerste Baustein hier | gering | vernachlässigbar: zwei interpolierte Leseoperationen |
| Formanten | **erhaltbar** über Cepstrum-Liftering | erhaltbar | **nicht möglich** — es gibt keine Hüllkurve, die man festhalten könnte |
| Eigengeräusch | „Phasiness", metallisch bei nicht-ganzzahligen Faktoren | — | periodisches Flattern im Rhythmus der Kornlänge |

**PSOLA fällt an der ersten Zeile.** Es ist für Sprache und Gesang gebaut; auf polyphonem Material mit
gehaltenen Tönen gibt es keine eindeutigen Pitch-Marken, und die Erweiterungen, die es trotzdem versuchen,
trennen sinusoidale von rauschhaften Anteilen und sind damit teurer als ein Phase-Vocoder, ohne dessen
Sauberkeit zu erreichen.

**Der Phase-Vocoder wäre die Wahl für gehaltene Klänge — und er scheitert an drei Dingen zugleich:**

1. **Transienten.** Er verschmiert sie, und das ist kein Implementierungsfehler, sondern die Eigenschaft
   des Verfahrens: die Phasenfortführung nimmt an, dass jeder Bin einen stationären Sinus trägt. Eine
   Kick-Drum ist das Gegenteil. Für ein Plugin, das nach dem Filter und vor der Distortion auf einer
   beliebigen Spur sitzt, ist das der häufigste Fall, nicht der seltene.
2. **Latenz.** Ein brauchbares Fenster für ±7 Halbtöne liegt bei 2048 Samples, also 42.7 ms. Damit allein
   ist die Marke von 50 ms fast ausgeschöpft — und die Latenz dieses Plugins ist konstant und wird immer
   gemeldet, auch wenn das Modul nichts tut (CLAUDE.md, Latenz). Jede Instanz zahlte 42 ms, unabhängig vom
   Seed.
3. **Rechenzeit, verdoppelt.** D-21 lässt beim Shuffle **zwei komplette Ketten** laufen. Ein
   Phase-Vocoder ist der teuerste Baustein im Projekt, und im Crossfade liefe er zweimal. Die Messung aus
   D-120 sagt, was da ist: alle Module zusammen kosten das 2.21-fache einer leeren Kette (2.15 vor Pitch). Ein
   Vocoder mit 2048/512 kommt in dieselbe Größenordnung wie alles andere zusammen.

**Gewählt: Delayline-Crossfade.** Nicht weil es das beste Verfahren ist — ist es nicht —, sondern weil es
das einzige ist, das die drei harten Rahmenbedingungen dieses Projekts zugleich einhält: beliebiges
Material, konstante und kleine Latenz, zweimal in der Kette bezahlbar.

**Und sein Artefakt passt.** Das periodische Flattern ist der Klang der klassischen Harmonizer-Hardware
(Eventide H910, Publison) und ein bekannter, gewollter Charakter — kein Defekt, sondern eine Farbe. Bei
Mix 20–60 % steht der verschobene Anteil ohnehin nie allein.

**Was das kostet, ausdrücklich:** auf gehaltenen Pads ist das Flattern hörbar. Wenn der Hörtest sagt, dass
es zu viel ist, ist der Rückfallweg ein Phase-Vocoder mit 1024/256 — 21.3 ms Latenz, Formanten dann
möglich. Das steht hier, damit es nicht neu hergeleitet wird.

### 16.3 Wie es aufgebaut ist

```
              write ──► [ Ringpuffer, 2 × Kornlänge ]
                              │        │
              readA ──────────┘        │        readA läuft mit Rate r
              readB ───────────────────┘        readB um eine halbe Kornlänge versetzt
                              │        │
                        ┌─────┴────────┴─────┐
                        │  Equal-Power-Fade  │   Fensterphase = Position im Korn
                        └─────────┬──────────┘
                                  ▼
                                 wet
```

- **Rate** `r = 2^((semitones + cents/100) / 12)`. Bei +7 Halbtönen ist `r ≈ 1.498`, bei −7 `r ≈ 0.667`.
- **Zwei Lesezeiger**, um eine halbe Kornlänge versetzt. Jeder läuft mit `r` durch den Puffer und springt
  am Kornende zurück. Weil sie versetzt sind, ist immer genau einer in der Mitte seines Korns, wo das
  Fenster ihn voll durchlässt.
- **Equal-Power-Fade** zwischen beiden, `cos/sin` über die Kornphase — dieselbe Kurve wie im TailManager
  (Abschnitt 12), aus demselben Grund: eine lineare Überblendung zweier unkorrelierter Signale hat in der
  Mitte 3 dB zu wenig.
- **Interpolation** an den Lesezeigern: **Lagrange dritter Ordnung über vier Punkte**, dieselbe Formel wie
  im Delay (Abschnitt 3). Lineare Interpolation ist ein Tiefpass, dessen Verhalten vom Bruchteil abhängt —
  beim Delay moduliert das den Klang, hier wäre es schlimmer: der Zeiger steht **dauerhaft** zwischen
  Samples, weil `r` irrational ist, und die Dämpfung liefe mit der Kornphase im Kreis.
- **Kornlänge**: 40 ms. Sie ist zugleich der Rückstand des Wet-Pfads, und 60 ms davon sind auf
  rhythmischem Material spürbar, auch wenn sie nie als Latenz gemeldet werden. Das Flattern merkt den
  Unterschied kaum — 10.82 gegen 10.84 dB —, die kürzere Wahl kostet also nichts.
- **Überblendung**: eine schmale Übergabe am Kornende, nicht zwei dauernd überlagerte Abgriffe. Gemessen
  in 16.9; die schmale gewinnt bei **jedem** Intervall, das das Modul erzeugen kann.

**Kein Formant-Parameter.** Ein Delayline-Shifter verschiebt das gesamte Spektrum einschließlich der
Hüllkurve; es gibt keine getrennte Größe, die man festhalten könnte. Formanterhalt braucht eine
Spektralanalyse — Cepstrum-Liftering trennt Hüllkurve und Anregung, verschiebt nur die Anregung und setzt
die Hüllkurve danach wieder auf. Das setzt die STFT voraus, die wir gerade nicht bauen. Der Parameter
**entfällt** und taucht nicht in der Tabelle auf; käme je der Phase-Vocoder aus 16.2, käme er mit ihm.

### 16.4 Latenz — warum die gemeldete Zahl null ist

Der Wet-Pfad ist gegenüber dem Eingang verzögert, und zwar **um 0 bis eine Kornlänge, sägezahnförmig**:
der Lesezeiger läuft davon oder hinterher und springt am Kornende zurück. Eine solche Verzögerung lässt
sich nicht als feste Zahl kompensieren — es gibt keine.

**Gemessen am 2026-09-15:** bei 60 ms Korn und 48 kHz schwankt der Rückstand zwischen 0 und **2879 Samples
= 60.0 ms**, und `getLatencySamples()` meldet über den ganzen Lauf **0**. Die Zahl ist die Kornlänge, wie
sie sein soll — sie war es aber erst im dritten Anlauf, siehe 16.9.

Sie muss es auch nicht, und der Grund steht schon in Abschnitt 9.3 für die Modulation: **die Verzögerung
ist hier der Effekt, nicht Latenz.** Ein Chorus ohne Laufzeit ist kein Chorus, und ein Pitch-Shifter ohne
Lesezeiger, der wandert, verschiebt nichts. Gemeldet wird deshalb **0**, und die Regel aus CLAUDE.md
(„Latenz konstant, unabhängig von den aktiven Modulen") ist trivial erfüllt.

**Der Fall, der das kaputtmachen könnte, und warum er es nicht tut:** Wet und Dry werden gemischt (Mix
20–60 %), und ein verzögertes Wet gegen ein unverzögertes Dry ist ein Kammfilter — genau der Fehler, den
D-85 für alle anderen Module allgemein gelöst hat. Hier greift er nicht, weil das Wet auf einer **anderen
Tonhöhe** liegt: zwei Signale kammfiltern nur, wenn sie dieselben Frequenzen tragen.

Die Ausnahme ist Semitones 0 mit sehr kleinem Detune, wo beide fast dieselbe Tonhöhe haben. Dort entsteht
eine langsame Schwebung — und das ist genau das, wofür der Detune-Parameter da ist. Der Fall ist gewollt,
nicht geduldet.

### 16.9 Zwei Strukturfehler, die erst die Messung gezeigt hat

Festgehalten, weil beide plausibel aussahen und beide falsch waren.

**Erster Anlauf: der Lesezeiger lief frei.** Die Fensterphase hing an der Leseposition, und die Zeiger
wurden nie zurückgesetzt. Folge: der Rückstand driftete über den ganzen Puffer — gemessen **120 ms** bei
60 ms Korn — und der Lesezeiger überholte einmal pro Zyklus den Schreibzeiger. Die Tonhöhe stimmte
trotzdem, also hätte ein Test, der nur die Tonhöhe prüft, das durchgelassen.

**Zweiter Anlauf: feste Kornperiode.** Der Zeiger wurde alle 60 ms zurückgesetzt. Damit ist der
*durchschnittliche* Vorschub wieder 1.0, und für kleine Intervalle verschiebt das Verfahren **gar nicht**:
bei 25 Cent wandert der Zeiger über ein Korn um 42 Samples, weniger als eine Periode von 440 Hz. Gemessen
kamen **440.0 Hz** heraus, wo 446.4 bestellt waren — ein Vibrato um die Originaltonhöhe.

**Dritter Anlauf, und dort steht es heute: die Überblendrate ist proportional zum Intervall.** Ein Zeiger wird zurückgesetzt, wenn er
ein Korn weit gewandert ist, und er wandert mit `|1 − r|` pro Sample. Eine Quinte blendet also alle zwei
Körner über (8.3 Hz Flatterrate), 25 Cent alle 69 (0.24 Hz). Das ist auch der Grund, warum das Flattern bei
großen Intervallen hörbar ist und bei kleinen nicht — es ist dieselbe Ursache, nicht zwei.

**Und die Schwelle, die es nicht gibt.** Der Plan war, unterhalb eines bestimmten Intervalls auf einen
Abgriff umzuschalten und die Schwelle zu messen: das kleinste Intervall, bei dem die breite Überlappung
eine *geringere* Hüllkurvenstreuung ergibt als die schmale. Die Antwort ist **„bei keinem"** — über den
ganzen Bereich von 0.1 bis 8.4 Halbtönen liegt die schmale Übergabe 0.2 bis 0.35 dB darunter. Also keine
Schwelle, kein Umschalten, und damit auch nichts, woran die Umschaltung knacken könnte.

Drei Messgrößen waren dafür nötig, und die ersten beiden waren untauglich:

| Kennzahl | Ergebnis | Warum sie nicht trug |
|---|---|---|
| lautestes gegen leisestes Fenster, rosa Rauschen | elf Kreuzungen über dreißig Intervalle | Extremwert, also rauschdominiert |
| Streuung der Hüllkurve, rosa Rauschen | 2.4 dB für beide, überall | Ein Kamm kerbt bei festen Frequenzen; Rauschen hat keine stehenden Teiltöne, an denen sich das zeigt |
| Streuung der Hüllkurve, **harmonischer Ton** | saubere Trennung, überall dieselbe Richtung | Zwölf Harmonische von 220 Hz — die wandernden Kerben kreuzen die Teiltöne, und das ist eine Hüllkurvenänderung |

Der Reiz entscheidet, nicht die Statistik. Das gilt auch in die andere Richtung: derselbe stehende Ton ist
der **korrelierte** Fall und begünstigt eine lineare Blende gegenüber der gleichleistenden. Für einen
Schlag, bei dem die beiden Abgriffe ein Korn auseinander lesen, gilt das Gegenteil. Welche Blende richtig
ist, entscheidet deshalb der Hörtest; bis dahin bleibt gleichleistend, wie überall sonst im Projekt.

### 16.5 Quellen

Recherchiert am 2026-09-15; die Verfahrensvergleiche in 16.2 stützen sich auf:

- J. Laroche, M. Dolson, *New Phase-Vocoder Techniques for Real-Time Pitch Shifting, Chorusing,
  Harmonizing and Other Exotic Audio Modifications*, JAES 1999 — Phasenfortführung, „Identity Phase
  Locking", und die Feststellung, dass der phasengekoppelte Vocoder bei perkussivem Material weiterhin
  versagt.
- J. Laroche, M. Dolson, *Phase-Vocoder: About This Phasiness Business* — woher das Metallische kommt.
- N. Moinet, T. Dutoit, *PVSOLA: A Phase Vocoder with Synchronized OverLap-Add*, DAFx-11 — und die
  Nachfolgearbeit zu polyphonem Material, aus der die Einordnung stammt, dass PSOLA und seine Varianten
  üblicherweise auf monophone Signale angewandt werden.
- `stftPitchShift` (jurihock, MIT) — als Referenz dafür, wie Formanterhalt über Cepstrum-Liftering in
  Echtzeit aussieht, und damit als Beleg, dass er ohne STFT nicht zu haben ist.
- Julius O. Smith, *Physical Audio Signal Processing* — Interpolation an bewegten Lesezeigern, dieselbe
  Grundlage wie in Abschnitt 3.
- Die Delayline-Crossfade-Topologie selbst ist die der klassischen Harmonizer und in keiner Publikation
  neu; sie steht hier als Schaltbild, weil sie im Projekt sonst nirgends beschrieben ist.

### 16.6 Fallstricke

- **Der Lesezeiger überholt den Schreibzeiger.** Beim Aufwärtsverschieben läuft er schneller; ohne
  Anfangsversatz von einer Kornlänge liest er, was noch nicht geschrieben ist. Der Versatz gehört in
  `prepare`, nicht in die Schleife.
- **Rate exakt 1.0.** Bei 0 Halbtönen und 0 Cent stünden beide Zeiger still und das Fenster liefe
  trotzdem — das Ergebnis wäre eine Amplitudenmodulation ohne Tonhöhenänderung, also ein Tremolo, das
  niemand bestellt hat. Detune ist deshalb nie exakt 0 (16.7), und zusätzlich wird der Fall abgefangen.
- **Zipper-Noise beim Umschalten der Halbtöne.** Die Rate springt; die Zeiger dürfen nicht springen.
  Geglättet wird die **Rate**, nicht die Position, über dieselben 20 ms wie jeder Modulparameter.
- **Denormals im Ringpuffer.** Nach einer Stille stehen dort sehr kleine Werte; `ScopedNoDenormals` in der
  Engine deckt das ab, aber der Puffer wird in `reset()` genullt.
- **Kornlänge gegen Samplerate.** 60 ms sind bei 44.1 und 48 kHz verschieden viele Samples. Die Länge wird
  in `prepare` gerechnet, nie als Konstante in Samples abgelegt (CLAUDE.md, Determinismus).
- **Stereo.** Beide Kanäle teilen sich Rate und Fensterphase, aber **nicht** den Puffer. Getrennte Phasen
  klängen breiter und wären eine Stereo-Verbreiterung, die nicht zu diesem Modul gehört — dafür gibt es
  Space.

### 16.7 Parameter

Vorschlag des Nutzers, gegen das Verfahren geprüft:

| Parameter | Bereich | Verteilung | Geprüft |
|---|---|---|---|
| Semitones | −7 … +7, Auswahlliste | 0 zu 30 %, ±5 und ±7 je 15 %, ±3 und ±4 je 10 %, Rest selten | **trägt.** ±7 heißt Rate 1.498 bzw. 0.667; bei 60 ms Korn bleibt das Flattern unter der Tonhöhenschwelle |
| Detune | −25 … +25 Cent, **unabhängig gewürfelt** | zentriert | **trägt.** Die frühere Klemme auf mindestens 2 Cent ist weg: bei Rate genau 1.0 steht die Überblendung mit den Zeigern still, es gibt also kein Tremolo — und die quantisierte Range hat eine gerade Zahl Stufen um ihre Mitte, der Generator kann 0 gar nicht ziehen |
| Mix | 20 … 60 % | — | **trägt** |
| Formant | — | — | **entfällt**, Begründung in 16.3 |

**Die Gewichte, und die eine Stelle, an der der Vorschlag nicht aufging.** Wörtlich gelesen — „0 zu 30 %,
±5 und ±7 je 15 %, ±3 und ±4 je 10 %" — ergibt das 130 %. Als *Paare* gelesen sind es 80 % mit 20 % für den
Rest, und das ist die Lesart, die aufgeht und die Absicht behält: nichts am häufigsten, dann Quinten und
Quarten, dann Terzen, der Rest selten. Auf ganze Zahlen gerundet, mit beiden Hälften jedes Paares gleich,
landen die Paare bei 16 statt 15:

| Halbtöne | 0 | ±5 | ±7 | ±3 | ±4 | ±1 | ±2 | ±6 |
|---|---|---|---|---|---|---|---|---|
| je Wert | 30 | 8 | 8 | 5 | 5 | 3 | 3 | 3 |

Summe 100. Die Tabelle steht als `semitoneWeights` in `Recipe.h` und seit Generator-Version 4 auch in
`paramTable()`: `ModuleId::pitch` ist angemeldet, Pitch ist ein Modul wie die anderen elf, und die
Golden-Dateien sind mit ihm erzeugt. Was daran noch offen ist, ist nichts Technisches mehr, sondern die
Gewichtsspalte in DESIGN 7.1 und die Blende — beides steht in `docs/LISTENING_SEEDS.md`.

### 16.8 Wie es getestet wird

- **Die Tonhöhe stimmt.** Ein Sinus von 440 Hz hinein, Semitones +7, Detune 0 erzwungen: das Maximum im
  Spektrum liegt bei 659.3 Hz ± 1 %. Für −7 bei 293.7 Hz. Das ist die Prüfung, die zuerst rot wird, wenn
  die Rate falsch herum gerechnet ist — ein Vorzeichenfehler ist hier der naheliegendste Fehler.
- **Detune allein wirkt.** Semitones 0, Detune +25 Cent: das Maximum liegt bei 446.4 Hz, nicht bei 440.
- **Die Länge bleibt.** Ein Impuls bei Sample 0 und einer bei Sample N: der Abstand am Ausgang ist
  weiterhin N. Ein Pitch-Shifter, der die Geschwindigkeit ändert, ist ein Resampler und hat den Test
  nicht bestanden.
- **Konstante Latenz.** `getLatencySamples()` meldet 0, vor und nach jedem Parameterwechsel, und die
  gemeldete Gesamtlatenz des Plugins ändert sich durch das Modul nicht.
- **Kein Sprung beim Umschalten.** Semitones während des Laufs von 0 auf +7: die Differenz zweier
  aufeinanderfolgender Ausgangssamples bleibt unter einer Schwelle, die vor der Messung festgelegt wird.
- **Das Flattern, beziffert.** Rosa Rauschen hinein, Hüllkurve des Ausgangs über die Zeit: die
  Modulationstiefe bei der Kornrate wird gemessen und festgehalten. Nicht als Grenze — als Zahl, die das
  Hörurteil einordnet und die zeigt, ob eine spätere Änderung an der Kornlänge etwas gebracht hat.
- **Bitgenau bei Mix 0.** Wie jedes Modul: der Dry-Pfad kommt unverändert durch.

---

## 17. Shaper auf jedem Modul — die Entwurfsarbeit vor der Mechanik

Pflichtabschnitt nach CLAUDE.md 1.1, geschrieben **vor** dem Code (D-127). Die Mechanik steht schon:
`shapes::ShapeTable` backt eine Kurve, `Clock::cyclePhaseAt` sagt, wo im Zyklus ein Sample liegt, und Gate,
Filter und Space lesen beides seit Phase 3. Neu ist nicht, *wie* eine Kurve ausgewertet wird, sondern
**welchen Parameter sie bei sieben weiteren Modulen bewegt** — und das ist eine Klangentscheidung, keine
Implementierung.

### 17.1 Was der Effekt tut

Ein Shaper legt eine taktsynchrone Kurve über einen Parameter: das Modul atmet im Takt, statt stillzustehen.
Aus einem Delay mit 25 % Wet wird eines, das auf der Eins zumacht und zur Vier aufgeht; aus einer festen
Sättigung eine, die auf jeden Schlag beißt. Das ist der Unterschied zwischen einem Effekt, der *anliegt*,
und einem, der *spielt* — und es ist das, wofür Gross Beat und ShaperBox gebaut sind.

### 17.2 Wie er aufgebaut ist

```
  Songposition ──► cyclePhaseAt(sample, cycleInQuarters, phase) ──► p ∈ [0,1)
                                                                    │
                          ShapeTable (256 Stützstellen, gebacken) ──┤
                                                                    ▼
                                            curve = table.at(p)  ∈ [0,1]
                                                                    │
                     wirksam = wert · (1 − depth + depth · curve)  ◄─┘
```

Die letzte Zeile ist die Form, die Gate schon benutzt: **Depth ist der Hub, nicht der Wert.** Bei Depth 0
steht `wirksam = wert`, und die Kurve ist folgenlos — genau der Zustand, den Punkt B sichtbar lassen will.

**Quellen:** JUCE `juce::dsp` für nichts davon — das ist alles eigener Code. Die Archetypen und ihre
Begründungen stehen in DESIGN 6 und D-63; das Backen mit zirkulärer Glättung in D-81; die Bindung an die
Songposition statt an einen laufenden Zähler in D-105. Gross Beat und ShaperBox als Verhaltensreferenz
(CLAUDE.md 1.1), nicht als Code.

### 17.3 Welchen Parameter jedes Modul moduliert

Der Vorschlag aus dem Auftrag, gegengeprüft. **Fünf von sieben bleiben, einer wird getauscht, einer
bekommt eine Warnung.**

| Modul | Vorschlag | Entscheidung | Warum |
|---|---|---|---|
| Delay | Mix | **Mix** | Der Wet-Anteil ist das, was sich rhythmisch öffnen soll. Siehe aber 17.5 — Mix liegt nicht im Modul |
| Reverb | Mix | **Mix** | dasselbe |
| Pitch | Mix | **Mix** | und aus einem zweiten, technischen Grund: siehe unten |
| Distortion | Drive | **Drive** | 4–18 dB sind ein Bereich, den man hört. Aber die Autogain-Warnung in 17.6 gilt |
| Noise | Level | **Level** | Noise hat gar kein Mix (D-11), es wird addiert. Level ist der einzige Kandidat und der richtige |
| Modulation | Depth | **Depth** | mit dem Vorbehalt unten |
| Character | Drive | **Mix** ⟵ getauscht | Begründung unten |

**Character: Mix statt Drive.** Characters Drive-Bereich ist **1 bis 8 dB** — sanfte Sättigung, das ist
die Aufgabe des Moduls (DSP_NOTES 8). Eine Kurve über sieben Dezibel milder Sättigung liest sich nicht als
rhythmischer Charakter, sondern als leichtes Tremolo: der hörbare Anteil ist die Pegeländerung, nicht die
Farbänderung. Über Mix dagegen wandert das Signal zwischen *trocken* und *gefärbt*, und das ist der
Eingriff, um den es geht. Bei Distortion ist es umgekehrt — 4 bis 18 dB ändern die Kennlinie so stark,
dass der Drive selbst die interessante Größe ist, genau wie im Auftrag beschrieben.

**Pitch: Mix, und Detune wäre ein Fehler.** Detune zu modulieren klingt nach der besseren Idee — ein
Vibrato statt eines Schalters. Es geht aber nicht: die Sweep-Rate der beiden Abgriffe ist proportional zu
`|1 − rate|` (DSP_NOTES 16), und eine wandernde Rate verschiebt die Übergabe zwischen den Abgriffen
laufend. Das Korn würde bei jedem Kurvenwert an einer anderen Stelle übergeben, und die Blende, die ohnehin
schon zum Hörtest ansteht, wäre nicht mehr beurteilbar. **Pitch ist statisch, das steht in 16.1**, und ein
Shaper auf Mix lässt es statisch.

**Modulation: Depth, aber es ist ein LFO auf einem LFO.** Das Modul hat bereits eine eigene Rate (synced
oder frei). Eine zweite Kurve darüber ist legitim — ShaperBox macht genau das —, aber wenn die beiden
Raten nicht verwandt sind, wird daraus Schlamm. Bei `Sync = frei` gibt es überhaupt keine Verwandtschaft,
weil die freie Rate in Hz läuft und der Shaper in Notenwerten. **Vorschlag: der Shaper wirkt nur bei
`Sync = synced`**, und bei freier Rate steht er im Panel und tut nichts — was nach Punkt B ohnehin der
sichtbare Normalfall ist. Das ist ein Eintrag für 13.1 und keine Sonderregel im Code.

### 17.4 Was der Seed-Delta erlaubt — die harte Obergrenze

`maxParamsPerModule` ist **12**, und der Kommentar daneben sagt warum: `docs/SEED_FORMAT.md` kodiert einen
Override als `[ 4 Bit moduleId ][ 4 Bit paramId ][ 12 Bit Wert ]`. **Vier Bit paramId sind sechzehn
Parameter, nicht mehr.** Das ist keine Vorliebe, das ist das Format.

Damit rechnet sich der Umfang:

| Modul | heute | + 5 (Shape, Rate, Depth, Phase, Curve) | + 7 (zusätzlich Duty, Steps) |
|---|---|---|---|
| Modulation | 10 | **15** ✓ | 17 ✗ |
| Distortion | 8 | 13 ✓ | 15 ✓ |
| Delay | 6 | 11 ✓ | 13 ✓ |
| Reverb | 6 | 11 ✓ | 13 ✓ |
| Character | 5 | 10 ✓ | 12 ✓ |
| Noise | 5 | 10 ✓ | 12 ✓ |
| Pitch | 3 | 8 ✓ | 10 ✓ |

**Fünf gewürfelte Shaper-Parameter sind das, was passt.** Sieben sprengen bei Modulation das Format, und
ein Formatsprung für zwei Parameter wäre der falsche Preis. `maxParamsPerModule` steigt von 12 auf **15**.

**Was mit Duty und Steps passiert, die dadurch entfallen:** sie werden Konstanten für die sieben neuen
Shaper — **Duty 0.5, Steps 4**. Pulse wird damit ein symmetrisches Rechteck und Staircase eine
Vierertreppe. Das ist kein Verlust: ein Pulse mit gewürfelter Tastung ist, was das **Gate** macht, und
Gate behält seine acht Parameter. Dazu eine feste Glättung von **2 % des Zyklus** beim Backen.

**Was diese Glättung tut, und was nicht — eine Korrektur, die die Mutationsprobe erzwungen hat.** Die erste
Fassung dieses Abschnitts behauptete, ohne sie klicke ein Pulse auf einem Mix. Das ist falsch: die Tabelle
hat 256 Stützstellen über einen ganzen Zyklus, bei 1/8 und 120 bpm sind das 47 Samples pro Stützstelle,
und die lineare Interpolation macht aus jeder Kante ohnehin eine Rampe. Der Beweis dafür ist, dass die
Probe „Glättung weg" die Knacks-Prüfung **nicht** rot machte.

Was die Glättung wirklich kauft, ist die **Breite** dieser Rampe: statt einer Stützstelle etwa fünf, also
bei 1/16 drei Millisekunden statt einer halben. Gemessen an der Tabelle selbst: der größte Sprung zwischen
zwei Stützstellen fällt von 1.0 auf 0.20. Die Prüfung steht jetzt dort, wo die Aussage wahr ist.

### 17.5 Fallstrick 1: Mix liegt nicht im Modul

**Das ist der Befund, der die Umsetzung bestimmt.** Vier der sieben Shaper modulieren Mix — Delay, Reverb,
Pitch, Character. Aber **Module mischen nicht selbst Dry/Wet, das macht `ModuleChain`** (CLAUDE.md,
Modul-Grenzen), und die Kette blendet mit einem `SmoothedValue`, dessen Ziel **einmal pro Block** gesetzt
wird. Ein Modul kann seinen eigenen Mix gar nicht bewegen, und ein Shaper, der es täte, wäre ein
Regelbruch.

Die Kurve muss also **in die Kette**, nicht ins Modul: `ModuleChain` bekommt pro Modul eine optionale
Kurve und wertet sie im Blend-Zweig aus, der ohnehin schon pro Sample läuft, wenn geglättet wird. Das
berührt die eine Stelle, durch die jedes Modul geht — entsprechend sorgfältig, entsprechend gut zu testen,
und ausdrücklich **keine** Änderung an den vier Modulen.

**Zur Kammfilter-Frage aus dem Auftrag: nein, aber aus einem anderen Grund als vermutet.** Trocken plus
verzögerte Kopie *ist* ein Kammfilter — den gibt es schon, unabhängig vom Shaper. Bei musikalischen
Delayzeiten liegen die Kerben aber 8 Hz auseinander (1/16 bei 120 bpm sind 125 ms), und das hört niemand
als Klangfarbe, sondern als Echo. Ein Shaper auf dem Mix ändert nur, **wie tief** die Kerben gerade sind.
Was wirklich droht, ist etwas Banaleres: eine Kurve mit einer Kante auf einem Mix ist ein Knacks. Dagegen
steht die feste Glättung aus 17.4.

### 17.6 Fallstrick 2: der Oversampler ist unschuldig, das Autogain nicht

**Der Oversampler macht keine Probleme, und das lässt sich am Code zeigen.** `DistortionModule::process`
läuft die überabgetastete Schleife und rückt die geglätteten Werte **einmal pro Ausgangssample** vor —
`const auto advance = (i % factor) == 0;`. Ein Kurvenwert pro Ausgangssample passt exakt in diese Form.
Aliasing entsteht dabei nicht: der Shaper läuft mit wenigen Hertz, seine Seitenbänder liegen neben dem
Träger und nicht in der Nähe der Nyquistfrequenz. Ein modulierter Drive ist für den Oversampler dasselbe
wie ein von Hand gedrehter.

**Wo es wirklich weh tut, ist zwei Module später.** Glue regelt den Pegel mit asymmetrischer Glättung —
2 s hoch, **250 ms runter** (D-18). Ein Drive-Shaper auf 1/2 oder 1/1 moduliert langsamer als diese
250 ms, und das Autogain **zieht den Rhythmus wieder heraus, den der Shaper hineingelegt hat**. Auf 1/8
und schneller passiert das nicht, dort ist die Glättung zu träge. Dazu kommt der Limiter, der die lauten
Phasen kappt: aus einem rhythmischen Drive wird ein rhythmisches Pumpen.

Das ist **kein Fehler und keine Reparatur**, sondern eine Kopplung, die man kennen muss — und der erste
Kandidat für die Hörfragenliste, sobald es gebaut ist. Dieselbe Warnung gilt abgeschwächt für Noise Level.

### 17.7 Die Raten-Verwandtschaft bei elf Shapern

DESIGN 7.5 gilt heute für zwei bis drei Shaper: der erste würfelt seine Rate, jeder weitere folgt ihm mit
70 %, verdoppelt mit 15 %, halbiert mit 15 % — jeder mit eigenem Zug und immer auf den **ersten** bezogen
(D-38). Bei elf Shapern weichen im Mittel **3.3** ab, und drei gleichzeitige Raten sind kein Groove mehr,
sondern Unruhe. Zwei Formulierungen, die das beheben:

**Option A — die Abweichung wird seltener, je mehr Shaper laufen.** Bei `k` weiteren Shapern ist die
Abweichungswahrscheinlichkeit `min(0.30, 1/k)`, damit im Mittel **genau einer** abweicht. Bei drei
Shapern (k = 2) bleibt es bei 30 %, also ändert sich für heutige Rezepte nichts. Nachteil: eine Zahl, die
von einer anderen abhängt, und die Verteilung steht in keiner Tabelle mehr.

**Option B — ein Rezept hat höchstens zwei Raten.** Der erste Shaper würfelt die Basisrate. Dann wird
**einmal pro Rezept** eine Abweichung gezogen (verdoppelt oder halbiert, je 50 %). Jeder weitere Shaper
wählt mit 70 % die Basis und mit 30 % genau diese eine Abweichung. Egal ob drei oder elf Shaper laufen:
es gibt die Basis und höchstens eine zweite Rate.

**Empfehlung: Option B.** Sie ist unabhängig von der Anzahl — und damit auch von Punkt 2b, der die
Modulzahl ohnehin verschiebt —, sie lässt sich in einem Satz sagen, und sie ist prüfbar: *ein Rezept
enthält höchstens zwei verschiedene Shaper-Raten.* Das ist ein Test, keine Statistik. Die Familienregel
(punktiert bleibt punktiert, Triole bleibt Triole) und die Aufhebung in Chaos bleiben unverändert.

### 17.8 Was es kostet

Gemessen mit `tests/ShaperCostTests.cpp`, beide Hälften **im selben Lauf** und jede als schnellster von
fünf Durchgängen (D-101), 5 s Audio bei 48 kHz und 64 Samples pro Block.

**Die Zahl, die zählt** — volle Kette, alle Module aktiv, einmal mit den Shapern bei Tiefe null und einmal
bei ihren gewürfelten Tiefen. Das schließt das Anwenden ein, nicht nur das Nachschlagen:

| | |
|---|---|
| Kette, Tiefen auf null | 0.104 s |
| Kette, Shaper arbeiten | 0.124 s |
| **Aufschlag** | **+19.3 % dessen, was die Kette ohnehin kostet** |

**Die Vorabschätzung war zu pessimistisch.** Vor dem Bauen hatte die reine Kurvenauswertung — acht
zusätzliche Tabellenzugriffe gegen die Kette gerechnet — +25.2 % ergeben. Mit dem fertigen Bau sind es
19.3 %, und der Grund ist, dass vier der sieben Kurven im Blend-Zweig der Kette landen, der ohnehin pro
Sample läuft: dort kostet das Anwenden eine Multiplikation und keinen eigenen Durchgang.

Ein Fünftel mehr ist keine Kleinigkeit und kein Ausschlusskriterium — es ist die Zahl, gegen die eine
spätere Optimierung gemessen wird.

### 17.9 Wie es getestet wird

- **Depth 0 ändert nichts.** Bitgenau dasselbe Audio mit und ohne Shaper, bei jedem der sieben Module. Das
  ist die Prüfung, die Punkt B trägt: die Felder sind immer da, und solange die Tiefe null ist, sind sie
  folgenlos.
- **Depth > 0 ändert etwas, und zwar im Takt.** Hüllkurve des Ausgangs über einen Takt, Maximum der
  Autokorrelation bei der Zykluslänge. Eine Kurve, die läuft, aber nicht auf dem Takt sitzt, besteht den
  Vergleich mit dem Sollwert nicht.
- **Keine Blockgrößenabhängigkeit.** Derselbe Render bei 64, 100 und 333 Samples pro Block, bitgenau —
  dieselbe Prüfung, die D-105 erzwungen hat.
- **Höchstens zwei Raten pro Rezept** (Option B), über alle 200 Golden-Seeds.
- **Kein Knacks.** Pulse mit Depth 1.0 auf jedem der sieben: die Differenz zweier aufeinanderfolgender
  Ausgangssamples bleibt unter einer Schwelle, die vor der Messung festgelegt wird.
**Gefahren, alle mit ihrer Probe** (`tests/ShaperTests.cpp`, Ergebnisse in D-127):

| Probe | Naheliegender Fehler | Rot in |
|---|---|---|
| MA | Glättung beim Backen weglassen | „Die gebackene Glättung rundet die Pulsflanke" |
| MB | Tiefe als Verstärkung statt als Hub | „Die Kurve nimmt weg und legt nie zu" |
| MC | Modulation wendet die Kurve auch frei laufend an | „Modulation ignoriert ihre Kurve, solange sie frei läuft" |
| MD | Abweichung wieder pro Shaper statt pro Rezept | „Ein Rezept hat höchstens zwei Shaper-Raten" |
| ME | Noise skaliert die Dezibel statt der linearen Verstärkung | „Die Kurve nimmt weg und legt nie zu" |

## 18. Farb-Effekte — 24 Effekte, die den Klang verändern statt ihn zu bewegen (D-141)

Ohne Web-Zugriff geschrieben, aus Wissen, den JUCE-Quellen und den Faderhaus-Plugins, deren DSP hier
wiederverwendet wird (PB Frequency Shifter: Niemitalo-Allpasspaar; PB Formant Filter: Formanttabelle und
TPT-SVF; PB Pitch Shifter / `PitchShifter`: Zwei-Tap-Verschiebung). Referenzen: Zavalishin (*The Art of VA
Filter Design*, SVF), Smith (*PASP*, Kamm, FDN, Allpass), Dattorro (*Effect Design* 1–2, Chorus/Flanger),
Puckette (*Theory and Technique*, Phase-Vocoder-Resynthese), Roads (*Microsound*, Granular).

### 18.1 Was die Farb-Module sind (D-142; vorher eine Ebene, D-141)

Seit D-142 spielen die vier Module Grain, Tone, Lo-Fi und Motion (`dsp/colour/ColourModule`) je einen der 24
Effekte, den ihr Type wählt. Sie sind gewöhnliche `IEffectModule`: die Kette ordnet sie, blendet sie mit ihrem
Mix und umgeht sie; im Modul liegt nur der Effekt (`ColourSlotProcessor`), der Pegelabgleich und die weiche
Decke. Jeder Effekt hat drei Makros A/B/C (0..1) und eine taktsynchrone Kurve aus der Shape-Bibliothek, die A
(als Delle) oder B (beidseitig um den Wert) bewegt. Amount zieht A, Mix und die Kurventiefe gegen null.

```
in ─► … ─► Farb-Modul ─► … ─► Glue
            wet = fx(x) · Pegelabgleich · weiche Decke;   die Kette: out = x + Mix · (wet − x)
```

- **Pegelabgleich** pro Modul: RMS rein gegen RMS raus über 1.5 s, begrenzt auf −12/+6 dB, geglättet über 0.4 s.
  Langsam genug, dass Pump und Chop ihren Rhythmus behalten.
- **Weiche Decke** auf dem nassen Signal: unter 0.9 durchsichtig, darüber tanh gegen 1.0. Nichts aus einem Farb-Modul
  überschreitet Vollaussteuerung (Test: Spitze ≤ 1.0 an allen Ecken aller Effekte).
- **NaN/Inf**: Prüfung pro Block; nicht endlich → Reset des Effekts, Block verworfen, Debug-Assert.
- **Determinismus**: Laufzeit-Zufall nur aus `hash(seed, fxId, sampleIndex, channel)`. Raster (Chop, Scatter,
  Freeze-Takt, Pump-Zyklus) auf **ganzzahligen** Samplepositionen aus der Songposition (D-105). FFT-Rahmen an
  `sampleIndex % hop == 0` ausgerichtet, nicht am Blockanfang. Test: 512er- und 61er-Blöcke bitgleich.
- **Latenz 0**, konstant. Was nachläuft (FFT-Rahmen 2048, Körner), ist der Effekt, keine Latenz — dieselbe Lesart
  wie beim Pitch-Modul (16).
- **Speicher**: jeder Slot hält den Zustand aller 24 Effekte (Ring 3.2 s, FFT 2048, 8 Delaylines à 0.26 s, 16
  SVF-Bänder), alles in `prepare`. Ein Wechsel des Effekts ist Konfiguration plus `reset`, keine Allokation.

### 18.2 Die Effekte

| Effekt | Hörbild | Aufbau | A / B / C |
|---|---|---|---|
| Freeze | ein Moment klingt als Fläche weiter | STFT 2048/512 Hann, Betrag eines Rahmens festhalten, Phase läuft mit Binfrequenz + Jitter | Anteil gehalten / Drift / Haltedauer 2–16 Viertel |
| Smear | Spektrum verschmiert zu Nachhall-Wolke | gleiche STFT, Betrag gleitet mit Zeitkonstante, Nachbar-Bins geglättet, Zufallsphase | Zeit 0.08–3 s / Unschärfe / Neigung |
| Scatter | Körner aus den letzten Takten, versetzt, Oktave/Quinte, rückwärts | Ring, pro Rasterzelle Entscheidung aus Hash | Chance / Tonhöhenstreuung / Zelle 1/32–1/8 |
| Cloud | dichte Körnerwolke | bis 12 Körner, Start aus Hash pro Sample, Hann-Fenster, Panorama | Dichte 6–60/s / Tonhöhen / Korn 60–300 ms |
| Chop | Rückwärts, Wiederholung, halbe Geschwindigkeit, Löcher auf dem Raster | Ring, Lesezeiger pro Zelle | Chance / Stimmung / 1/16 oder 1/8 |
| Vowel | Vokalfilter, Formantverschiebung | 5 Formanten (Tabelle PB Formant Filter), SVF-Bandpässe | Fokus (Q) / Formant ×0.72–1.42, Kurve schiebt Vokal / Vokal |
| Vocoder | Akkord in der Tonart spricht mit der Hüllkurve | 14 Bänder 120–7000 Hz, Analyse mono, Träger Sägezähne + Rauschen | stimmhaft/Rauschen / Akkordart / Release 15–235 ms |
| Resonator | Kamm-Akkord in der Tonart klingt mit | 3–4 Kämme pro Kanal auf Akkordtönen, Dämpfung im Rücklauf, tanh im Loop | Rückkopplung 0.80–0.985 / Helligkeit / Akkordart |
| Ring | Ringmodulation auf dem Grundton | Sinus→weich geclippt, R 90° versetzt | Tiefe / Form / Oktave 2–4 |
| Shift | Frequenzverschiebung, Barber-Pole mit Rückkopplung | Niemitalo-Allpasspaar, analytisches Signal | 3–400 Hz exponentiell / Rückkopplung / Richtung + Spreizung |
| Crush | Aliasing, wenige Bit | Sample-and-Hold mit gebrochenem Faktor ohne Antialiasing, Quantisierung | Faktor 1–32 / Bits 12–3 / Ton |
| Radio | Mittelwellen-Band, Sättigung, Wackeln | HP 380 + LP 1.7–4.3 kHz, tanh, AM 4.3 Hz, Knistern aus Hash | Drive / Wackeln / Band |
| Phone | Telefonband, hart | HP 350–700, LP 3.4–2.2 kHz, Clip, Bitreduktion | Drive / Enge / Körnung |
| Warble | Bandleiern | modulierte Verzögerung 8 ms + Wow + Flutter, Zeit aus Songposition | Wow 0.5–6 ms / Flutter / Wow-Rate 0.3–2.5 Hz |
| Fold | Wavefolder, metallisch | Sinusfalter, DC-Hochpass 20 Hz, Ton-Tiefpass | Drive 1–10 / Bias / Ton |
| Multiband | drei Bänder getrennt verzerrt | SVF-Weichen 120–400 Hz und 1.5–4 kHz | Drive / Neigung tief↔hoch / Weichenlage |
| Exciter | Obertöne oben | Hochpass 2–8 kHz, tanh + Quadrat, zweiter Hochpass gegen DC | Menge / Frequenz / gerade Anteile |
| Sub | Suboktave | Flip-Flop-Teiler auf tiefpassgefilterter Spur × Hüllkurve, zweistufig tiefpassgefiltert | Pegel / Cutoff 60–160 Hz / Spurfilter |
| Octaver | Oktave hoch und tief dazu | Zwei-Tap-Verschiebung je Richtung und Kanal | hoch / tief / Korn 25–75 ms |
| Ensemble | breite Streicher-Schwebung | 3 Stimmen pro Seite 9–17.5 ms, eigene Raten, M/S-Breite | Tiefe / Breite / Rate |
| Jet | Flanger/Phaser mit viel Rückkopplung | Flanger 0.3–6 ms (Feedback ±), Phaser 8 Allpässe 200–3000 Hz | Rückkopplung / Art / Zyklus 2–8 Viertel |
| Shimmer | Hall mit Oktave darüber | FDN 4 Linien Hadamard, +12-Verschiebung in den Eingang | Nachhall 2–10 s / Shimmer / Größe |
| Gated | 80er Gated Reverb | dasselbe FDN, kurz, Tor öffnet auf Transienten, hält 1/16–1/4 | Dichte/Nachhall / Torlänge / Größe |
| Pump | Sidechain-Pumpen | Verstärkungskurve auf dem Beat, 4 ms Anstieg, dann Rückkehr mit Exponent | Tiefe / Kurve / Zyklus 1/8–1/2 |

**Schon vorhanden und nicht doppelt gebaut:** Phaser/Flanger/Chorus (Modulation), Pumpen per RampDown (Gate),
Tonhöhe ±7 (Pitch). Die Ebene ergänzt die extremen Fassungen (Jet, Pump mit Kurve, Octaver), weil die Module
absichtlich maßvoll bleiben.

### 18.3 Fallstricke

- **Feedback**: Resonator, Shift, Jet, Shimmer laufen mit tanh im Rücklauf; Resonator-Feedback endet bei
  0.985. Shimmer-Feedback ist Hadamard × RT60-Verstärkung < 1, der Oktav-Einspeisepfad läuft über tanh.
- **Aliasing**: Fold und Crush aliasen. Bei Crush ist das der Effekt; bei Fold dämpft der Ton-Tiefpass, ein
  Oversampling wäre eine zweite Latenzquelle und ist bewusst nicht da.
- **DC**: Fold (Hochpass 20 Hz), Exciter (zweiter Hochpass), Pump/Chop haben keinen DC-Pfad.
- **Zipper**: Koeffizienten der Filter alle 32 Samples, Makros sind pro Sample moduliert; Colour wirkt über
  geglättete Slot-Blenden (50 ms).
- **Reset**: Wechsel des Effekts setzt den Slot zurück; ein neues Rezept kommt über die Kreuzblende (D-21) in
  einer frisch zurückgesetzten Kette an.
- **Denormals**: `ScopedNoDenormals` steht in `ShuffleEngine::process`; die Stufe läuft darin.

### 18.4 Wie getestet wird

`tests/ColourTests.cpp`: endliche Ausgabe und Spitze ≤ 1.0 für jeden Effekt an fünf Ecken der Makros mit voller
Modulation; Pegel nach 1 s innerhalb −15/+6 dB des Eingangs (Pump, Chop, Gated nur nach oben begrenzt); jeder
Effekt verändert das Signal messbar; gleiche Seeds bitgleich bei 512er- und 61er-Blöcken; zehn Schritte des
Shuffle-Wegs unterscheiden sich spektral um mehr als 1 dB; die mittlere Spektraländerung steigt mit Colour
0 → 0.3 → 0.6 → 1; bei ihrem eigenen Default färbt Subtle weniger als Dirty und Chaos.
