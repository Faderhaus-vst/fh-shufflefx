# Seed-Format

Der Seed ist die ganze Zustandsbeschreibung, die ShuffleFX weitergibt. Zwei Formen:

```
V4-K7M3-QXE            reiner Seed
V4-K7M3-QXE*7FA2C1     modifizierter Seed: Seed + Base32-kodiertes Override-Delta
```

Dieses Dokument beschreibt beide Bitlayouts. Der reine Seed ist seit Phase 2 gebaut und wird hier nur
festgehalten, weil er vorher nirgends vollständig stand. Das Delta ist Phase 7.

---

## 1. Reiner Seed

7 Zeichen Crockford-Base32, Alphabet `0123456789ABCDEFGHJKMNPQRSTVWXYZ` (ohne I, L, O, U), also 35 Bit.

```
[ 2 Bit Modus ][ 30 Bit Zufall ][ 3 Bit Prüfsumme ]
 ^-- die oberen 32 Bit sind der Seed-Wert --^
```

| Feld | Bits | Bedeutung |
|---|---|---|
| Modus | 2 | `0 = Subtle, 1 = Rhythmic, 2 = Dirty, 3 = Chaos`. Teil des Vertrags, wird nie umsortiert (D-30) |
| Zufall | 30 | der eigentliche Wurf |
| Prüfsumme | 3 | die niedrigsten 3 Bit von `splitmix64(seed32)` (D-03) |

Eingabe ist case-insensitiv, Bindestriche optional, `O`→`0` und `I`/`L`→`1` werden tolerant angenommen.
Ein fehlendes `V4-`-Präfix wird als aktuelle Version gelesen (D-30).

Das Präfix ist die **Generator-Version**, nicht die Version dieses Formats. Sie steigt, wenn sich Module,
Ranges, Gewichte oder Regeln so ändern, dass ein alter Seed anders klänge (DESIGN 4.1).

---

## 2. Delta — was überhaupt hineingehört

Ein modifizierter Seed muss dieselbe Kette erzeugen wie die Instanz, aus der er kopiert wurde. Damit ist
die Frage nicht „was kann man kodieren", sondern **„was ändert den Klang"**. Der Zustand einer Instanz ist
`ChainState` — ein Seed-String und `Overrides`. Feld für Feld:

| Feld in `Overrides` | Klingt? | Im Delta |
|---|---|---|
| `params` (gesetzte Werte) | ja | **ja** |
| `added` (manuell hinzugefügt oder zurückgeholt) | ja — das Modul ist in der Kette | **ja**, gelesen aus der Kette (D-145) |
| `removed` (manuell entfernt) | ja — das Modul fehlt | **ja** |
| `rerollCount` | ja — andere Werte aus demselben Seed | **aufgelöst**, siehe unten (D-117) |
| `order` (von Hand gezogen) | ja — Reihenfolge ist hörbar | **ja** |
| `locked` | nein | **nein** (D-117) |
| `bypassed` | ja, aber Projektzustand, nie im Seed (D-29.4) | **nein** |

**Ein Re-Roll hat keine eigene Sektion, er wird beim Kodieren aufgelöst** (D-117). Statt „Modul 3, zweimal
neu gewürfelt" schreibt der Encoder die Werte, die dabei herausgekommen sind, als gewöhnliche
Parametereinträge. Der Grund ist derselbe, aus dem das Rezept quantisierte Werte speichert und keine
Anweisungen: ein Zähler ist versionsabhängig. Derselbe Zähler ergäbe bei einer neuen Generator-Version
andere Werte, und ein geteilter Seed klänge nach dem Sprung anders als beim Absender — ein Fehler, der
erst in einem Jahr auffiele. Der Preis ist Länge: ein re-gewürfeltes Modul kostet 6 bis 10 Einträge. Ein
Re-Roll ist kein typischer Edit, und das ist der richtige Preis.

Ein Lock verändert nichts am Klang; es verändert, was ein **künftiger** Shuffle tut. Wer einen Seed teilt,
teilt eine Kette, keine Absicht für den nächsten Wurf. Die Werte, die ein Lock festhält, stehen ohnehin in
`params` und werden dort übertragen.

---

## 3. Delta — Bitlayout

Nach dem `*` folgt Crockford-Base32 ohne Bindestriche, most significant bit first, am Ende mit Nullen auf
ein Vielfaches von 5 Bit aufgefüllt.

```
[ 3 Bit Formatversion ][ 4 Bit Sektionsmaske ][ Sektionen in fester Reihenfolge ][ 5 Bit Prüfsumme ]
```

| Feld | Bits | Bedeutung |
|---|---|---|
| Formatversion | 3 | dieses Dokument ist Version 4 (D-145: acht Walzen, siehe 3.1 bis 3.3). Version 3 (D-135: Filter-Typ, Delay-Zeit und Modulations-Rate haben von Hand wählbare Optionen dazubekommen und werden über die längere Liste quantisiert), Version 2 (D-134: Raten 0..10) und Version 1 (Raten 0..7) werden weiter gelesen, jede über die Listen ihres Stands. Ein Delta mit unbekannter Version wird abgelehnt, nicht geraten |
| Sektionsmaske | 4 | welche der vier Sektionen folgen, in dieser Bitreihenfolge: `Struktur`, `Parameter`, `Slots`, `Reihenfolge` |
| Prüfsumme | 5 | die niedrigsten 5 Bit von `fnv1a64` über alle vorhergehenden Bits als Bytes |

Die Maske ist der Grund, warum ein typischer Edit kurz bleibt: wer einen Regler bewegt, zahlt nur für die
Parameter-Sektion.

### 3.1 Sektion „Struktur" — hinzugefügt und entfernt

```
[ 10 Bit added ][ 10 Bit removed ]
```

Ein Bit pro Modul in der Reihenfolge von `ModuleId`, **ohne Glue** — Glue ist immer in der Kette und kann
weder hinzugefügt noch entfernt werden (CLAUDE.md, Modul-Grenzen). Bit 0 ist `time`, Bit 9 ist `reverb`.

**Seit Format 4 aus der Kette gelesen** (D-145): eingetragen ist, was spielt, obwohl der reine Seed es nicht zieht, und was
er zieht, ohne dass es spielt. So stehen auch gehaltene Walzen nach einem Spin im String. Alle Werte und die Reihenfolge
sind gegen die Kette angegeben, die der Seed mit dieser Struktur ergibt.

### 3.2 Sektion „Parameter"

```
[ 8 Bit Anzahl ][ Eintrag ] × Anzahl      (bis Format 3: 6 Bit)
Eintrag: [ 4 Bit moduleId ][ 4 Bit paramId ][ 12 Bit Wert ]
```

Höchstens 255 Einträge; bis Format 3 waren es 63, und acht gehaltene Walzen haben rund 120. `moduleId` ist der `ModuleId`-Index, `paramId` der Index in der Parametertabelle
des Moduls (höchstens 12, also passen 4 Bit).

**Der Wert ist über den Editier-Bereich quantisiert, nicht über den Wurf-Bereich** (D-114). Der Slider im
Panel reicht weiter als das, woraus der Generator würfelt; ein Wert dort draußen hat im Wurf-Bereich
keinen Index. Wer hier `paramRange()` einsetzt, schreibt Code, der kompiliert, richtig aussieht und jeden
Wert außerhalb des Wurfbereichs still auf dessen Rand zieht.

```
index = round( position(editRange, wert) × 4095 )
wert  = wertBei(editRange, index / 4095)
```

`position` und `wertBei` sind dieselbe Abbildung, die das Panel benutzt, logarithmisch wo die Achse es
ist. 12 Bit sind feiner als die 1024 Stufen des Rezepts, damit eine Rundfahrt durch das Delta einen
gewürfelten Wert nicht verschiebt.

Auswahlparameter (Type, Shape, Rate …) speichern den Optionsindex direkt, linksbündig in denselben 12 Bit.

### 3.3 Sektion „Slots" — Time

Time hat keine Parametertabelle, sondern ein bis zwei Slots (D-15). Seine Overrides heißen `slot0.mode`
und passen nicht in `paramId:4bit`.

```
[ 4 Bit Anzahl ][ Eintrag ] × Anzahl      (bis Format 3: 2 Bit)
Eintrag: [ 1 Bit slot ][ 3 Bit feldId ][ 10 Bit Wert ]
```

| feldId | Feld | Wertbereich |
|---|---|---|
| 0 | mode | 0–5 |
| 1 | position | 0–5 |
| 2 | length | 0–2, abhängig vom Modus |
| 3 | every | 0–2 |
| 4 | speed | 0–1023 |
| 5 | smooth | 0–1023 |
| 6 | Anzahl der Slots, ab Format 4 | 1–2 |

Die Werte sind roh, nicht umskaliert: sie sind bereits Indizes oder quantisierte Werte im Rezept.

### 3.4 Sektion „Reihenfolge"

```
[ 4 Bit Länge ][ 4 Bit moduleId ] × Länge
```

Die von Hand gezogene Reihenfolge, ohne Glue. Länge höchstens 15.

### 3.5 Was das für typische Edits kostet

| Edit | Bits | Zeichen |
|---|---|---|
| ein Regler bewegt | 3 + 4 + 8 + 20 + 5 = 40 | 8 |
| drei Regler bewegt | 3 + 4 + 8 + 60 + 5 = 80 | 16 |
| ein Modul entfernt | 3 + 4 + 20 + 5 = 32 | 7 |
| ein Modul entfernt, ein Regler bewegt | 3 + 4 + 20 + 6 + 20 + 5 = 58 | 12 |
| Reihenfolge gezogen (4 Module) | 3 + 4 + 4 + 16 + 5 = 32 | 7 |

Das Ziel aus DESIGN 10.6 — typische Edits unter 12 Zeichen — ist damit für die Fälle erreicht, die
wirklich typisch sind. Drei Regler gleichzeitig sind es nicht.

---

## 4. Was beim Dekodieren passiert, wenn etwas nicht stimmt

Ein Delta wird **abgelehnt, nicht repariert** — dieselbe Regel wie beim reinen Seed (DESIGN 12.5). Ein
halb angenommenes Delta wäre eine Kette, von der niemand sagen kann, welche sie ist.

| Fall | Verhalten |
|---|---|
| Prüfsumme stimmt nicht | abgelehnt |
| Formatversion unbekannt | abgelehnt |
| Zeichen außerhalb des Alphabets | abgelehnt |
| Bits zu Ende, bevor eine Sektion fertig ist | abgelehnt |
| `moduleId` oder `paramId` gibt es nicht | abgelehnt |
| Wert außerhalb des Feldbereichs | geklemmt, nicht abgelehnt |

Der letzte Fall ist die eine Ausnahme und sie hat einen Grund: Bereiche hängen an der Generator-Version.
Ein Delta aus einer älteren Version kann einen Wert tragen, den der heutige Bereich nicht mehr hergibt.
Klemmen macht daraus die nächstgelegene Kette; ablehnen machte daraus nichts.
