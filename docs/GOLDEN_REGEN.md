# GOLDEN_REGEN.md — Generator-Version erhöhen und Golden-Dateien neu erzeugen

Eine Golden-Datei ist der Vertrag, der einen Seed bedeuten lässt. Sie wird **nie beiläufig** neu erzeugt:
ein geänderter Eintrag heißt, dass derselbe Seed anders klingt. Dieses Dokument beschreibt den Vorgang,
damit er beim nächsten Mal ohne Nachdenken über die Reihenfolge abläuft.

Erstmals ausgeführt am **2026-09-12** für D-73 (Bandpass-Blend), Version 1 → 2. Die Zahlen in Klammern sind
die aus diesem Durchlauf; sie stehen als Beispiel dafür, was eine plausible Änderung ist.

---

## 0. Vorher: gehört das überhaupt hierher?

Die Version wird erhöht, wenn sich **Module, Ranges, Gewichte oder Regeln** so ändern, dass ein alter Seed
anders klänge (DESIGN 4.1). Nicht erhöht wird sie bei Fehlerkorrekturen an einer Stelle, die noch nie
richtig war, und nicht bei Änderungen, die nur das DSP betreffen und keinen Recipe-Wert verschieben.

Faustregel: **Ändert sich ein Wert in `recipes_v1.json`, ist es ein Versionssprung.** Ändert sich nur das
Klangergebnis bei gleichen Werten, ist es keiner — dann ist es eine DSP-Änderung und gehört in die
DSP-Notes, nicht hierher.

## 1. Die Entscheidung steht in DECISIONS.md, bevor Code entsteht

Mit Optionen, Empfehlung und — wenn es eine Messung gibt — dem **vorher** gesetzten Abnahmekriterium.
Ohne diesen Eintrag gibt es keinen Versionssprung.

## 2. Code ändern

Dazu gehören immer alle vier Orte, an denen eine Regel doppelt existiert:

| Ort | Was |
|---|---|
| `src/core/Recipe.h` | Parametertabelle, Ranges, Gewichte, `paramTable()`-Anzahl |
| `src/core/RecipeGenerator.cpp` | Ziehreihenfolge, Kopplungen, Intensitätsformel |
| `tools/reference/generator_reference.py` | derselbe Generator ein zweites Mal, unabhängig |
| `src/dsp/RecipeApplier.cpp` | Neutral-Tabelle, falls der Parameter auf Amount reagiert |

Der Python-Spiegel ist keine Kür. Er ist die einzige Instanz, die eine Denkfehler-Wiederholung im C++-Code
nicht mitmacht.

## 3. Version erhöhen

```
src/core/Seed.h                      currentGeneratorVersion
tools/reference/shufflefx_reference.py   CURRENT_GENERATOR_VERSION
```

Beide, sonst schlägt der Kreuzvergleich fehl — was in diesem Fall das gewünschte Verhalten ist.

## 4. Golden-Dateien neu erzeugen

```bash
cmake --build build-debug --target ShuffleFX_golden
tools/regen_golden.sh recipes        # oder: hashes | distributions | all
```

**Achtung, eine Kopplung, die nicht offensichtlich ist:** Die Seed-Strings in `hashes_v1.json` tragen das
Versionspräfix (`V1-…` → `V2-…`). Ein Versionssprung ändert diese Datei also mit, obwohl an den Hashes
selbst nichts anders ist. Prüfen, dass wirklich **nur** die `text`-Felder abweichen:

```bash
git diff -U0 tests/golden/hashes_v1.json | grep '^[-+]' | grep -v '"text"'
```

Übrig bleiben dürfen nur die beiden Dateikopfzeilen des Diffs. Alles andere heißt: der Hash-Vertrag selbst
hat sich bewegt, und das ist ein Fehler, kein Versionssprung.

Die Dateinamen behalten ihr `_v1`. Das Suffix ist die **Formatversion** der Datei, nicht die
Generator-Version; die steht im Feld `generatorVersion` darin.

## 5. Den Diff lesen, bevor er committet wird

Nicht „grün, also gut". Der Diff muss erklärbar sein. Skript für die Durchsicht:

```bash
python3 - <<'PY'
import json, subprocess
new = json.load(open('tests/golden/recipes_v1.json'))
old = json.loads(subprocess.run(['git','show','HEAD:tests/golden/recipes_v1.json'],
                                capture_output=True, text=True).stdout)
for a, b in zip(old["recipes"], new["recipes"]):
    for m in set(a["params"]) | set(b["params"]):
        pa, pb = a["params"].get(m, []), b["params"].get(m, [])
        if pa != pb[:len(pa)]:
            print(a["text"], m, "\n   alt", pa, "\n   neu", pb)
PY
```

Erwartet wird genau das, was die Änderung vorhersagt. Beim Durchlauf 2026-09-12: jeder Filter bekommt einen
zehnten Wert, und **sechs** von 200 Rezepten ändern darüber hinaus etwas — alle sechs mit Bandpass, weil die
Kontrast-Regel bei gesunkener Bandpass-Intensität ein anderes Modul als das leiseste wählt oder anders
skaliert. Hätte sich ein Rezept ohne Bandpass geändert, wäre das ein Hinweis auf einen Fehler gewesen.

## 6. Beide Kreuzvergleiche laufen lassen

```bash
python3 tools/reference/check_golden.py tests/golden
ctest --test-dir build-debug --output-on-failure
```

`check_golden.py` prüft die Datei gegen die **Python**-Implementierung, `ctest` gegen die **C++**-. Nur wenn
beide zustimmen, ist die Datei ein Vertrag und nicht bloß ein Protokoll dessen, was C++ gerade tut.

Eine Prüfung gegen einen zweiten **Compiler** gibt es seit dem Wegfall von Windows nicht mehr (D-09,
herabgestuft). Der Python-Spiegel trägt den Vertrag jetzt allein — er ist dafür auch die bessere Instanz,
weil er nicht nur einen anderen Compiler, sondern eine andere Implementierung ist.

## 7. Mutationsprobe

Die naheliegende Fehlimplementierung der neuen Regel einbauen und prüfen, dass die neue Golden-Datei
anschlägt (CLAUDE.md 1.3). Schlägt sie nicht an, deckt die Datei die Änderung nicht ab, und dann ist der
Versionssprung wertlos. Ergebnis gehört in die Meldung.

## 8. Commit

Ein Commit, der die Codeänderung **und** die Golden-Dateien enthält. Getrennt zu committen erzeugt einen
Zwischenstand, in dem die Tests rot sind. Die Commit-Message nennt: was sich ändert, warum, welche D-Nummer,
alte und neue Version, und wie viele Rezepte sich über den neuen Parameter hinaus bewegt haben.

## 9. Was der Versionssprung **nicht** leistet

Es gibt keinen versionierten Generator-Pfad. Ein `V1-`-String parst weiter, rendert aber nach den aktuellen
Regeln — Version 1 ist stillgelegt, nicht bewahrt (D-74). Ab dem ersten Release gilt DESIGN 4.1 wörtlich,
und dann muss vor dem nächsten Sprung erst der versionierte Pfad existieren.

---

### 9a. Was sonst noch an den alten Werten hing

Nach den Golden-Dateien, und vor der Meldung: **nachsehen, welche Dokumente konkrete Seeds nennen.** Ein
Sprung verschiebt nicht nur `recipes_v1.json`, sondern jede Liste, die einen Seed wegen einer Eigenschaft
seines Rezepts aufführt.

Der Fall, aus dem dieser Schritt stammt: die fünfzehn blinden Hörtest-Seeds in `docs/LISTENING_SEEDS.md`
waren nach Gate-Tiefe, Filtertyp und gemessenem Pegel ausgesucht. Der Sprung auf Version 4 hat sie
entwertet, und aufgefallen ist es erst beim Durchsehen der Dokumente, nicht beim Sprung selbst (D-122).

```bash
grep -rln "V[0-9]-[0-9A-Z]\{4\}-[0-9A-Z]\{3\}" docs/
```

## 10. Was auf den Sammelsprung auf Version 4 wartet

**Punkte 1 und 1b sind am 2026-09-15 ausgeführt (Version 3 → 4, 161 von 200 Rezepten geändert), Punkt 2c
am 2026-09-25 (Version 4 → 5, 187 von 200).** Seitdem ist **2b** dazugekommen (D-126) und wartet wie 2 bis 4 auf eine Entscheidung; es ist
der Posten, der den nächsten Sprung auslösen wird, weil er jedes Rezept trifft. Die Liste bleibt stehen, weil 2 bis 4 noch am Hörtest hängen; die beiden erledigten Zeilen sind
unten als solche gekennzeichnet und nicht gelöscht, damit nachvollziehbar bleibt, was in diesem Sprung
zusammen lief und was nicht.

Stand **2026-09-14**. Diese Liste steht hier, damit nach dem Hörtest klar ist, was in *einem* Zug passiert,
statt es dann zusammenzusuchen. Jeder Punkt verschiebt Recipe-Werte, also gehört jeder hierher und keiner
in einen eigenen Sprung — drei Sprünge hintereinander wären dreimal ungültige Seeds für dieselbe Sache.

**Die Reihenfolge ist nicht beliebig, und 1 und 1b stehen deshalb zusammen vorn.** Punkt 1 ändert jeden
Sub-Seed und damit jede Ziehung; **Punkt 1b ändert, woraus gezogen wird.** Beide vor dem Gegenhören. Wer
die Gewichte vorher anpasst, hört sie auf einem Strom und aus einer Modulmenge, die es danach nicht mehr
gibt, und muss zweimal hören.

1b ist der einzige Punkt, der auch **ohne** Hörtest feststeht: ein zwölftes Modul ist kein Abwägen, sondern
eine Erweiterung. Der Audio-Teil ist gebaut und gemessen; nur die Anmeldung in `ModuleId` und die
Golden-Dateien warten auf den gemeinsamen Sprung, weil es keinen Sinn hat, sie zweimal zu erzeugen.

| # | Was | Herkunft | Ändert |
|---|---|---|---|
| ~~1~~ **erledigt 2026-09-15** | **Sub-Seeds auf die unteren 30 Bit**, Modus separat übergeben | D-119 | jede Ziehung jedes Moduls — der größte Einzelposten |
| ~~1b~~ **erledigt 2026-09-15** | **`ModuleId::pitch`**: zwölftes Modul, eigene Klasse, Kosten 30, Position nach Filter und vor Distortion, Gewichte pro Modus | D-121, DSP_NOTES 16 | **woraus** gezogen wird — ein zwölfter Kandidat verschiebt jede Auswahl, auch in Rezepten ohne Pitch |
| 2 | Gewichte pro Modus gegenhören, 50 Shuffles je Modus, Anpassungen eintragen | TASKS Phase 7 | Modulauswahl und Häufigkeiten |
| 2b | **Modulzahl 3–6 in allen Modi** (30/35/25/10), D-49 ersetzt. Dazu `maxModules` überall auf **6** und ein gemeinsames Budget von **140** — entschieden am 2026-09-20 | D-126 | **wie viele** Module gezogen werden, in jedem Rezept |
| ~~2c~~ **erledigt 2026-09-25** | **Shaper auf jedem Modul** (D-127): sieben neue, je fünf Parameter, `maxParamsPerModule` 12 → 15, Shape-Felder immer sichtbar, neue Raten-Verwandtschaft für 7.5 | D-127, DSP_NOTES 17 | jedes Rezept wird größer, und jede Ziehung verschiebt sich |
| 3 | Kopplungen 7.4 und Dämpfung 7.7 mit echten Modulen hören, Faktoren ggf. anpassen | TASKS Phase 5 | die gedämpften Werte |
| 4 | Reverb-Typ: Dichte bei Room, Helligkeit bei Plate — falls der Hörtest sagt, dass die Profile nicht reichen | D-19, TASKS Phase 5 | Reverb-Bereiche |

**Zu 2b gehört eine Prüfung, die keine Zahl ist, und sie läuft mit Punkt 2 zusammen.**

Ein gemeinsames Budget heißt, dass die Modi sich **nur noch über die Gewichte** unterscheiden — welche
Module gezogen werden —, nicht mehr über Anzahl und nicht mehr über Kosten. Subtle war bisher der Modus,
der wenig und leise macht, und diese Zurückhaltung kam **zur Hälfte aus dem kleinen Budget**: 65 Punkte
hießen drei Module und keine teuren. Nach 2b hat Subtle dieselben 140 wie Chaos.

**Beim Bauen ist deshalb zu prüfen, ob Subtle seinen Charakter behält.** Und falls nicht, steht die Antwort
schon fest, damit sie später nicht neu erfunden wird:

> **Nicht ein kleineres Budget für Subtle, sondern schärfere Gewichte** — teure Module dort seltener, und
> die Intensitäts-Ranges enger. Ein eigenes Budget für Subtle wäre die Modusunterscheidung über die Kosten
> durch die Hintertür, und genau die schafft 2b ab.

Das sind Gewichte, also **Punkt 2**, der ohnehin am Gegenhören hängt. 2 und 2b laufen damit im selben Zug:
die Zahlen aus 2b verschieben, woraus gehört wird, und das Urteil aus 2 entscheidet, ob die Gewichte
nachgezogen werden müssen.

**Was ausdrücklich *nicht* dazugehört:**

- **D-108** (nach dem Sprung: 16 von 135 Rezepten ohne Gate über der Reichweite des Autogains, im Mittel 1.95 dB). Das ist eine Eigenschaft der
  asymmetrischen Glättung aus D-18, kein Generator-Wert. Der `[!mayfail]`-Marker bleibt, und wenn der
  Hörtest sagt, dass die Asymmetrie anders aussehen soll, ist das eine **DSP**-Änderung: sie verschiebt
  keinen Wert in `recipes_v1.json`.
- **D-96** (zweiter Build mit IIR-Oversampler). Eine CMake-Option, kein Generator.
- Alles am Delta-Format. Die Formatversion in `docs/SEED_FORMAT.md` ist von der Generator-Version
  getrennt und steigt unabhängig.

**Danach, im selben Zug:** die auskommentierte Zeile in `tests/SeedTests.cpp` einschalten —
`CHECK (subtle.swing == chaos.swing)`. Sie ist die Prüfung, dass Punkt 1 wirklich das tut, was D-04
verspricht, und sie liegt dort fertig, damit sie nicht neu erfunden wird. **Erledigt: sie steht seit dem
Sprung ohne Kommentarzeichen da und ist grün.**

### 10.1 Was der Sprung auf Version 4 tatsächlich bewegt hat

Der Golden-Diff ist durchgesehen und erklärbar, und die schärfste Signatur ist die, die sich *nicht*
bewegt hat:

- **161 von 200 Rezepten geändert**, Pitch kommt in 49 vor.
- **Subtle: 50 von 50 Swing-Werte unverändert.** Subtles Modus-Bits sind 00, also kann D-119 dort per
  Konstruktion nichts verschieben — genau das sagt die eingeschaltete Zeile in `SeedTests.cpp`. Hätte sich
  dort etwas bewegt, wäre die Maske falsch gesetzt.
- In den drei anderen Modi haben 35 von 150 denselben Swing behalten; das ist Zufall bei einem Wert aus
  wenigen Stufen, kein Befund.
- Kein Subtle-Rezept hat sich geändert, ohne dass Pitch beteiligt war.

**Mutationsproben gegen die neuen Golden-Dateien** (Schritt 7), beide schlagen an:

| Probe | Naheliegender Fehler | Ergebnis |
|---|---|---|
| A | Maske weggelassen, `subSeed (seed, …)` wie in Version 3 | `[golden]` rot |
| B | Pitch-Spalte der Modulgewichte auf 0 — die stille Nullfüllung, vor der der Kommentar in `RecipeGenerator.cpp` warnt | `[golden]` rot |

## Version 8 → 9 (D-145, 2026-12-22)

Anzahl 1 bis 8 statt Zielanzahl und Budget, Mix-Absenkung ab fünf Modulen. Jedes Rezept ändert sich;
`recipes_v1.json` und `hashes_v1.json` sind neu erzeugt. Der Python-Spiegel wurde nur in der Versionsnummer
nachgezogen: er ist seit D-142 rot und bleibt es.
