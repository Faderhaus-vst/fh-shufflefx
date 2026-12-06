# LISTENING_SEEDS_KEY.md — die Auflösung zu `LISTENING_SEEDS.md`

*Stand 2026-10-27, Generator-Version 5. Siebzehn Seeds, neu gemessen (D-122). Die Liste vom 2026-09-12 ist
ersetzt: sie war nach Eigenschaften der Rezepte ausgesucht, und die Sprünge auf Version 4 und 5 hatten 161
beziehungsweise 187 der 200 Rezepte bewegt. Die Rollen sind dieselben, die Seeds dahinter sind neu.*

**Nicht vor dem Urteil lesen.** Wer weiß, welcher Seed leiser sein soll, hört es auch — das ist der ganze
Grund, warum die Liste blind ist.

Angelegt, bevor das Urteil vorlag, damit die Zuordnung nicht nachträglich passend gemacht werden kann.

## Gemessen

Ausgang gegen trocken über die letzten fünf von zwanzig Sekunden mit dem eingefrorenen Testsignal, durch
dieselbe Kette, die das Plugin fährt (`ShuffleEngine`) — dieselbe `measure()`-Funktion, die auch die
Pegelstatistik benutzt, keine zweite Meinung darüber, was die Kette tut. „gesättigt" heißt: der Autogain
sitzt an seiner +6-dB-Grenze und kann nicht weiter.

Die vollständige Erhebung über alle 200 Seeds steht in `tests/listening-survey.tsv` und entsteht neu mit:

```bash
./build-release/ShuffleFX_tests_artefacts/Release/ShuffleFX_tests "Survey for the blind listening list"
```

| # | Seed | ungewichtet | K-gewichtet | Korrektur | Gate | Filter | langsamer Shaper | wofür in der Liste |
|---|---|---|---|---|---|---|---|---|
| 1 | V5-6V3J-PPB | -0.93 dB | -1.20 dB | 1.85 dB | — | — | — | Delay allein, Nullmessung |
| 2 | V5-X3G5-SAX | -3.84 dB | -0.17 dB | 3.52 dB | — | HP 443Hz sweep 0.00 blend 0.92 | distortion 1/4 d0.25 | **Kandidat D-78**, stärkster ungewichteter Abfall |
| 3 | V5-PPFF-PCW | 0.81 dB | -0.90 dB | 1.82 dB | 0.83/Swing | LP 3326Hz sweep 0.08 blend 0.59 | — | **Gate mit hoher Tiefe** (D-82) |
| 4 | V5-1KNS-6TS | -0.72 dB | -0.91 dB | 4.26 dB | — | BP 1023Hz sweep 0.20 blend 0.60 | — | Bandbetonung D-75, Filter allein |
| 5 | V5-65PK-98S | -11.30 dB | -11.43 dB | 6.00 dB, gesättigt | 0.55/RampUp | BP 828Hz sweep 0.03 blend 0.82 | — | der mit Abstand leiseste: Gate **und** Bandpass |
| 6 | V5-7RE0-EFQ | 0.62 dB | -0.93 dB | 1.58 dB | — | LP 3955Hz sweep 0.09 blend 0.62 | — | Tiefpass allein, Gegenprobe zu 4 und 9 |
| 7 | V5-13EZ-SVB | -1.34 dB | -0.18 dB | 0.82 dB | — | HP 101Hz sweep 0.15 blend 0.80 | — | **Attrappe**: Hochpass, knapp innerhalb der Grenze |
| 8 | V5-XNC9-JQE | 0.12 dB | -0.28 dB | 3.30 dB | 0.37/RampUp | — | — | **Gate mit niedriger Tiefe** (D-82) |
| 9 | V5-0KTX-KQD | -2.20 dB | -2.27 dB | 6.00 dB, gesättigt | — | BP 699Hz sweep 0.22 blend 0.74 | — | Bandbetonung D-75, zweiter Fall |
| 10 | V5-R54P-N6P | -0.91 dB | -4.34 dB | 6.00 dB, gesättigt | — | LP 5135Hz sweep 0.31 blend 0.43 | distortion 1/2 d0.27 | **umgekehrter Fall**: ungewichtet in Ordnung, K-gewichtet leise |
| 11 | V5-3GTX-Q83 | 0.42 dB | -0.45 dB | 1.04 dB | — | — | — | Reverb mit Space, Fahne aus D-71 |
| 12 | V5-22MZ-ZJC | -3.19 dB | -0.65 dB | 5.01 dB | — | HP 366Hz sweep 0.00 blend 0.98 | — | **Kandidat D-78**, zweitstärkster Abfall |
| 13 | V5-VD2S-YAC | 0.77 dB | -1.29 dB | 5.66 dB | 0.81/RampDown | — | — | tiefes Gate, **und trotzdem fast kein Pegelverlust** |
| 14 | V5-RD4Z-CBK | -9.37 dB | -10.69 dB | 6.00 dB, gesättigt | 0.77/Offbeat | BP 1168Hz sweep 0.10 blend 0.60 | — | Gate und Bandpass in voller Kette |
| 15 | V5-9ZY4-0FW | -0.37 dB | -0.76 dB | 5.84 dB | 0.48/Staircase | — | — | Delay, Reverb und Gate ohne Filter |
| 16 | V5-G5HH-GHJ | -0.32 dB | -1.30 dB | 5.07 dB | 0.66/DoubleHit | — | distortion 1/2 d0.32 | **langsamer Drive-Shaper** (D-127) |
| 17 | V5-VKD9-26J | 1.26 dB | -0.46 dB | 3.73 dB | — | — | noise 1/2 d0.43 | **langsamer Level-Shaper** (D-127) |

## Wie das Urteil zu lesen ist

**Die D-78-Frage — welches Maß beschreibt, was gehört wird.** Drei Hochpässe stehen gegeneinander: **2**
(−3.84 dB ungewichtet, −0.17 K-gewichtet) und **12** (−3.19 gegen −0.65) sind die Kandidaten, **7** ist die
Attrappe bei −1.34 ungewichtet und −0.18 K-gewichtet.

- Werden **2 und 12** als leiser gemeldet und **7** nicht, trennt das Ohr bei rund 2 dB ungewichtet, und
  die ungewichtete Messung beschreibt, was gehört wird → **D-78 Option 2**.
- Wird **10** als leiser gemeldet und **2** und **12** nicht, misst die K-Gewichtung, was gehört wird →
  **D-78 Option 1**, meine Empfehlung. Nummer 10 ist der umgekehrte Fall: ungewichtet fast richtig
  (−0.91 dB), K-gewichtet deutlich leise (−4.34 dB).
- Werden **2, 12 und 10** gemeldet, sind beide Maße unvollständig und Option 3 kommt in Frage: K-gewichtet
  regeln, ungewichtete Drift begrenzen.

**Die Gate-Frage (D-82).** Drei Tiefen, und die Reihenfolge ist absichtlich nicht monoton: **3** hat 0.83
bei Swing, **13** hat 0.81 bei RampDown und verliert trotzdem fast nichts (+0.77 dB), **8** hat nur 0.37.
Wer „tiefes Gate" mit „leise" gleichsetzt, liegt bei 13 falsch — und wenn das Urteil 13 als leise meldet
und 3 nicht, hört es nicht den Pegel, sondern die Bewegung.

**Die Bandbetonungsfrage (D-75).** **4** und **9** sind Bandpässe mit hohem Blend (0.60 und 0.74), **6** ist
der Tiefpass als Gegenprobe. Klingen 4 und 9 nach einer Resonanzspitze und 6 nicht, ist die Betonung der
Bandpass und nicht der Filter an sich.

**Die beiden Ausreißer.** **5** (−11.30 dB) und **14** (−9.37 dB) sitzen beide am +6-dB-Anschlag und sind
die leisesten der Grundgesamtheit. Fallen sie nicht auf, ist die ±1.5-dB-Bedingung für dieses Material zu
streng gefasst, und der Befund gehört gegen das Testsignal geprüft, nicht gegen das Maß.

**Neu, zur Shaper-Frage aus D-127.** **16** trägt einen Drive-Shaper auf 1/2 mit Tiefe 0.32, **17** einen
Level-Shaper auf 1/2 mit Tiefe 0.43 — beide langsamer als die 250 ms, mit denen der Autogain absenkt.
Klingt die Bewegung wie beabsichtigt, oder wie ein Pumpen, das gegen sich selbst arbeitet? Falls letzteres:
die Antwort ist die Kopplungsregel aus DESIGN 7.4 (Shaper-Rate auf Drive und Level nicht langsamer als
1/8), **nicht** eine Änderung am Autogain.

**Nummer 1 und 11 sind die Nullmessungen.** 1 ist Delay allein, 11 ist Reverb mit Space — beide ohne
auffälligen Pegelversatz. Wer sie als leiser oder lauter meldet, meldet die Grenze seiner eigenen
Unterscheidung, und das ist eine brauchbare Information über die anderen fünfzehn.

**Eine Abweichung gegenüber der alten Liste, ausgesprochen:** Rolle 11 hieß früher „Reverb allein". Unter
Version 5 gibt es unter den 200 Golden-Seeds **kein** Rezept mehr mit nur Reverb; die Rolle ist deshalb auf
„Reverb in einer Kette von höchstens zwei Modulen" erweitert, und die Wahl fiel auf Space als Partner, weil
Space pannt und die Fahne nicht zeitlich verschmiert.

## Danach

Ich löse auf, welcher Seed wofür in der Liste war, und trage dein Urteil in D-75 (Bandbetonung), D-78
(Pegelmaß), D-82 (Gate) und D-127 (Shaper gegen Autogain) ein. Erst dann wird an etwas geändert.
