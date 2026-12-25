# Screenshots

CLAUDE.md 1.3 verlangt bei jeder GUI-Änderung einen Screenshot hier, zum Vergleich mit
`docs/ui-mockup.html`.

**Für die provisorische Phase-3-Oberfläche fehlt er.** Die Standalone-App baut und startet auf macOS, aber
diese Sitzung hat weder Bildschirmaufnahme- noch Bedienungshilfen-Rechte: `screencapture` antwortet mit
„could not create image from display", `osascript` mit Fehler −1719. Beides sind Systemrechte, die nur der
Nutzer erteilen kann.

Aufnahme von Hand, falls gewünscht:

```bash
open "build-release/ShuffleFX_artefacts/Release/Standalone/ShuffleFX.app"
# dann cmd-shift-4, Leertaste, Fenster anklicken, Datei hierher als phase3-provisional.png
```

Die Oberfläche zeigt drei Dinge: den Titel, den aktuellen Seed in großer Schrift, einen SHUFFLE-Knopf und
darunter die Kette des Rezepts. Module in Klammern stehen im Rezept, sind aber noch nicht gebaut. Sie ist
bewusst schmucklos — Phase 4 ersetzt sie vollständig, und bis dahin wäre jede Optik hier weggeworfene
Arbeit.

**Seit D-145** entstehen die Bilder ohne Bildschirmaufnahme: das Ziel `ShuffleFX_screenshots` bedient den echten Editor
und schreibt PNGs. Es shuffelt wirklich und schreibt damit in den Seed-Verlauf des Rechners, auf dem es läuft; also
mit eigenem `HOME` starten.

```bash
cmake --build build-release --target ShuffleFX_screenshots
HOME=/tmp/shothome build-release/ShuffleFX_screenshots /tmp/shots 1
```
