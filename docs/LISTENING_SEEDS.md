# LISTENING_SEEDS.md — siebzehn Seeds für den Hörtest

**Blind.** Hier steht absichtlich nicht, worauf ein einzelner Seed hinauswill. Wer weiß, welcher leiser sein
soll, hört es auch. Die Zuordnung steht in `docs/LISTENING_SEEDS_KEY.md` und gehört **nach** dem Urteil
gelesen, nicht vorher.

**Stand 2026-10-27, Generator-Version 5, neu gemessen** (D-122). Die vorige Liste stammte vom 2026-09-12
und war durch zwei Versionssprünge entwertet: sie war nach Eigenschaften der Rezepte ausgesucht, und 161
beziehungsweise 187 der 200 Rezepte hatten sich seitdem bewegt. **Die Rollen sind dieselben geblieben, die
Seeds dahinter sind neu** — ausgewählt aus einer Messung aller 200 Golden-Seeds durch dieselbe Kette, die
das Plugin fährt.

Zwei Einträge sind dazugekommen (16 und 17), weil seit Version 5 jedes Modul einen Shaper hat und damit
eine Frage im Raum steht, die es im September nicht gab.

Was hier steht, ist nur, was du brauchst, um fair zu hören: welcher Modus, und wie lang die Kette ist.

| # | Seed | Modus | Module |
|---|---|---|---|
| 1 | `V5-6V3J-PPB` | Subtle | 1 |
| 2 | `V5-X3G5-SAX` | Chaos | 4 |
| 3 | `V5-PPFF-PCW` | Dirty | 3 |
| 4 | `V5-1KNS-6TS` | Subtle | 1 |
| 5 | `V5-65PK-98S` | Subtle | 2 |
| 6 | `V5-7RE0-EFQ` | Subtle | 1 |
| 7 | `V5-13EZ-SVB` | Subtle | 3 |
| 8 | `V5-XNC9-JQE` | Chaos | 4 |
| 9 | `V5-0KTX-KQD` | Subtle | 2 |
| 10 | `V5-R54P-N6P` | Chaos | 5 |
| 11 | `V5-3GTX-Q83` | Subtle | 2 |
| 12 | `V5-22MZ-ZJC` | Subtle | 2 |
| 13 | `V5-VD2S-YAC` | Chaos | 5 |
| 14 | `V5-RD4Z-CBK` | Chaos | 5 |
| 15 | `V5-9ZY4-0FW` | Rhythmic | 4 |
| 16 | `V5-G5HH-GHJ` | Dirty | 3 |
| 17 | `V5-VKD9-26J` | Chaos | 3 |

Alle siebzehn klingen vollständig — seit Phase 6 ist jedes Modul gebaut, die Spalte „gebaut x/y" der alten
Liste hat sich damit erledigt.

## So wird gehört: A/B im selben Slot

Ein Mixer-Slot, ein Material, nur das Plugin an und aus. Alles andere gleich lassen — kein zweiter Slot,
keine zweite Spur, keine Lautstärkekorrektur dazwischen.

1. Plugin in einen Mixer-Slot, Material anspielen, das Bass **und** Höhen hat. Ein Drumloop mit Kick ist
   der härteste Fall und der aussagekräftigste.
2. Seed eintippen, Enter. Der Shuffle-Knopf **überschreibt** den Seed, also nicht drücken, solange du an
   einem bestimmten hörst.
3. **Drei Sekunden laufen lassen, bevor du urteilst.** Das ist kein Ritual: der Autogain hebt mit einer
   Zeitkonstante von 2 Sekunden an. Wer sofort nach dem Einschalten vergleicht, hört den halb angehobenen
   Zustand und nicht den eingeschwungenen. Beim Absenken sind es 250 ms, das merkt man nicht.
4. Slot-LED aus, drei Sekunden, Slot-LED an, drei Sekunden. So oft wie nötig.

Zwei Dinge, die dabei nicht stören sollen:

- Das Plugin meldet **1 ms Latenz** (Limiter-Lookahead). Beim Umschalten verschiebt sich das Timing um
  diesen Betrag. Für ein Lautheitsurteil ist das bedeutungslos, für ein Timing-Urteil wäre es keins.
- Beim Einschalten kann es einmal kurz klicken. Die Module starten aus dem Reset; der Crossfade greift beim
  Shuffle, nicht beim Einschalten.

## Was ich von dir brauche

**Erste Frage, für alle siebzehn:** Kommt dir das Plugin gegenüber Bypass **leiser** vor, gleich
laut, oder lauter? Drei Stufen reichen, und „weiß nicht" ist eine brauchbare Antwort — sie ist
sogar die wichtigste, wenn sie oft vorkommt.

```
  1  V5-6V3J-PPB    leiser / gleich / lauter / weiß nicht
  2  V5-X3G5-SAX    leiser / gleich / lauter / weiß nicht
  3  V5-PPFF-PCW    leiser / gleich / lauter / weiß nicht
  4  V5-1KNS-6TS    leiser / gleich / lauter / weiß nicht
  5  V5-65PK-98S    leiser / gleich / lauter / weiß nicht
  6  V5-7RE0-EFQ    leiser / gleich / lauter / weiß nicht
  7  V5-13EZ-SVB    leiser / gleich / lauter / weiß nicht
  8  V5-XNC9-JQE    leiser / gleich / lauter / weiß nicht
  9  V5-0KTX-KQD    leiser / gleich / lauter / weiß nicht
 10  V5-R54P-N6P    leiser / gleich / lauter / weiß nicht
 11  V5-3GTX-Q83    leiser / gleich / lauter / weiß nicht
 12  V5-22MZ-ZJC    leiser / gleich / lauter / weiß nicht
 13  V5-VD2S-YAC    leiser / gleich / lauter / weiß nicht
 14  V5-RD4Z-CBK    leiser / gleich / lauter / weiß nicht
 15  V5-9ZY4-0FW    leiser / gleich / lauter / weiß nicht
 16  V5-G5HH-GHJ    leiser / gleich / lauter / weiß nicht
 17  V5-VKD9-26J    leiser / gleich / lauter / weiß nicht
```

**Zusatzfrage, nur wo ein Gate hörbar ist:** Wo das Signal im Takt auf- und zugeht — klingt der Pegelverlust
nach dem Effekt oder nach einem Fehler? Das ist die Frage zu D-82. Welche Seeds ein Gate haben, steht
absichtlich nicht hier; wo keins ist, entfällt sie von selbst.

**Zweite Frage, unabhängig davon:** Bei welchen Seeds klingt der Filter nach einem **milden Filter** und bei
welchen nach einer **Betonung** — als säße eine Resonanzspitze auf dem Signal statt eines Filters davor?
Das ist die Frage zu D-75. Nicht jeder der siebzehn hat einen Filter; wo keiner ist, entfällt sie.

**Dritte Frage, frei:** Welche der siebzehn würdest du benutzen, welche nicht, und woran liegt es.

---

## Alle Hörfragen an einer Stelle

Stand **2026-09-15**. Die Liste steht hier, weil sie sonst über TASKS, DECISIONS und dieses Dokument
verteilt liegt und beim Hören zusammengesucht werden müsste. Jede Zeile blockiert etwas.

| Frage | Woran sie hängt | Was danach passiert |
|---|---|---|
| **Bandbetonung** — klingt der Filter nach einem milden Filter oder nach einer Resonanzspitze? | D-75 | entweder bleibt der Bandpass-Blend, oder die Sättigungsquote wird anders gelöst |
| **Pegelmaß** — gewichtet oder ungewichtet, welches Maß gilt für die ±1.5 dB? | D-78 | die Abnahmebedingung aus Phase 3 bekommt ihre Messvorschrift |
| **Oversampler** — FIR mit linearer Phase gegen polyphasen IIR mit einem Achtel der Latenz | D-96 | entweder bleibt FIR, oder die gemeldete Latenz sinkt von 59.5 auf 4.4 Samples |
| **Die 16 Ausreißer** — stört, dass sie leiser sind, oder nicht? (nachgemessen am 2026-09-15: 16 von 135, im Mittel 1.95 dB) | D-102, D-108 | entweder bleibt die asymmetrische Glättung, oder sie wird geändert (eine DSP-Änderung, kein Versionssprung) |
| **Gate-Pegelverlust** — Effekt oder Fehler? | D-82 | — |
| **Reverb-Scheitelfaktor** — 6.52 gegen ein Ziel von 6: reicht es? | D-71 | entweder bleibt Schroeder-Moorer, oder es braucht eine andere Topologie |
| **Pitch: die Blende** — gleichleistend oder linear? | D-121 | die Blende in der Übergabe des Shifters |
| **Langsame Drive- und Level-Shaper** — bügelt das Autogain sie aus? | D-127, D-18 | entweder bleibt es, oder eine **Generator-Regel**: Shaper-Rate auf Drive und Level nicht langsamer als 1/8 |
| **Die Gewichte** — 50 Shuffles pro Modus, Pitch eingeschlossen | TASKS Phase 7 | die Gewichte, und mit ihnen der nächste Versionssprung |

**Zur Pitch-Frage, weil sie einen bestimmten Reiz braucht:** gleichleistend ist richtig, wenn die beiden
Abgriffe unkorreliert sind, linear, wenn sie dasselbe Signal mit kleinem Versatz sind. Auf einem stehenden
Ton gewinnt linear, auf **einem Schlag** sollte gleichleistend gewinnen — und genau dort lässt es sich
schlechter messen als hören. Der Fall, auf den es ankommt, ist eine Drumspur mit einem deutlichen
Intervall (Quinte), wo die beiden Abgriffe ein Korn — 40 ms — auseinander lesen. Klingt die Übergabe nach
einem kurzen Loch oder nach einem kurzen Buckel, ist das Gesetz falsch herum.

**Zur Autogain-Frage, weil sie eine bestimmte Rate braucht:** Glue regelt mit 2 s hoch und **250 ms
runter** (D-18). Ein Drive- oder Level-Shaper auf 1/2 oder 1/1 moduliert langsamer als diese 250 ms, und
das Autogain zieht den Rhythmus wieder heraus, den der Shaper hineinlegt; dazu kappt der Limiter die lauten
Phasen. Auf 1/8 und schneller passiert das nicht.

Zu hören ist also ein Rezept mit **Distortion oder Noise und einer langsamen Shaper-Rate**: klingt die
Bewegung wie beabsichtigt, oder wie ein Pumpen, das gegen sich selbst arbeitet?

**Die Antwort steht schon fest, falls es stört:** nicht das Autogain ändern — das macht das Richtige —,
sondern eine Regel im Generator, die Drive- und Level-Shaper nicht langsamer als 1/8 ziehen lässt. Das ist
ein Kopplungskandidat für DESIGN 7.4 und gehört dann in den nächsten Sammelsprung.

## Danach

Ich löse auf, welcher Seed wofür in der Liste war, und trage dein Urteil in D-75 (Bandbetonung) und D-78
(Pegelmaß) ein. Erst dann wird an beidem etwas geändert.
