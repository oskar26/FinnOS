# Handoff — Terminal/Fetch Polish-Runde 2 (2026-12-11)

## Stand
Alle 8 Punkte der Nutzer-Runde bearbeitet; verifiziert auf VM2 (`finn-viewer-test`, Port 2223):

1. **Paletten**: Design-Panel + Dropdown lesen `schemeColors(idx)` (echte ANSI-Farben je Scheme).
2. **Logo**: Komplettrebuild — Lp-Sparkle-Stern (stabil, kein Zentrumsläch), Zellraster-Snapping der Formzentren, HalfBlock-Standard (8×9-Pixel), Vollblock+Zellfarbe (kein Banding), Braille-Weichkanten, Shading (Top-Light/Rim/Glow). 4×-Nearest-Zoom: **clean** (shots/star-zoom5.png, shots/logo-zoom8.png).
3. **Split-Bug**: `toggleSplit()` sendet Strg+L an den linken Pane (stale Banner weg) — shots/vm2-split-rain.png (linker Pane clean).
4. **Regen überall**: `[m]` schaltet in ALLEN Themes (Nicht-Hacker gedimmt 0.45); Buffer wird nur erweitert, wenn Höhe/Breite passen (kein Wrap-Müll mehr). Standard aus; Hacker immer an.
5. **Runde Canvas-Ecken** (12 px) — Wallpaper sichtbar an den Ecken (Pixel-Check).
6. **Suche neugebaut**: 360px-Toolbar, blauer „n/m"-Zähler, rotes „keine Treffer" (Breite korrekt), ▲/▼/✕. Verifiziert: shots/vm2-searchbar3.png.
7. **Live-Banner**: bashrc startet `fetch --idle-quiet --idle-secs=12`; Idle rendert ohne Tastensteuerung; Getipptes bleibt buffering. GUI-Diff über 4 s zeigt Updates im Bannerbereich. Fetch verwirft späte OSC-11-Antworten beim Exit NUR wenn nie geantwortet (Nutzertasten bleiben).
8. **Reddit-Top-10**: finn os/artifacts/REDDIT-TOP10.md (Quellen: MS-Terminal #12932, Lemmy 2025-Thread, V2EX, Kitty-0.40-Thread, Phoronix Kwi).

## Details/Näheres
- ssh-Tests mit `ssh -t` brechen Fetch bei stdin-EOF ab (SIGHUP ~400 ms) — Idle-Loop-Neversehen war Artefakt; GUI-Test bestätigt Idle.
- ydotool tippt US-Layout → „wayland" erscheint als „wazland" auf DE-Layout (kein Bug).
- QML-Deprecation (onTextEdited-Parameter) ist gefixt (0 „not declared" im Journal).
- Debug-Ausgaben aus finn-fetch.cpp entfernt.

## Offen / Nächstes
- VM1-Sync (Binärdateien + bashrc) — VM1 wird vom anderen Agent genutzt; Disk war mal voll, vorher `df -h` prüfen.
- Zähler „9/8"-Lesung im Such-Overlay ggf. Off-by-One prüfen (niedrige Prio).
- Fetch-Theme-Auswahl + Regen-Settings auch im Darstellung-Panel (statt nur Hotkeys).
- Multi-Line-Paste-Dialog: manueller Resttest (TESTPLAN Punkt 15).

## Deploy-Kommandos (VM2)
```
rsync -a --exclude build --exclude .git "finn os/" finnos-vm2:/data/finnos/
ssh finnos-vm2 'cd /data/finnos && cmake --build build --target finn-terminal finn-fetch && sudo cmake --install build --prefix /usr/local && sudo cp base/airootfs/etc/skel/.bashrc /home/finn/.bashrc && sudo pkill -x finn-terminal'
```

---

# Nachtrag Runde 3 (gleicher Tag): offene Punkte erledigt

1. **Such-Zähler**: kein Off-by-one (Start am letzten Treffer = "8/8" by design).
2. **Panel wiederhergestellt + erweitert**: Der Such-Overlay-Rewrite hatte das Darstellungs-Panel versehentlich gelöscht (lag zwischen den Kommentar-Markern). Geborgen aus unreachable Commit `0718f810`, aufgerüstet: Theme-Dropdown (8-Farb-Mini-Palette via `schemeColors`), Klappliste, **neu: Fetch-Regen-Zeile (aus/dezent/stark)**.
3. **Fetch-Regen Ende-zu-Ende**: `~/.config/finn/fetch.conf` (`rain=`, `shader=`) — Panel schreibt (`setFetchRain`), Fetch liest beim Start, folgt live (500 ms), Hotkeys `[m]`/`[s]` schreiben zurück (1,2-s-Rückkopplungsschutz). Verifiziert: Datei → laufender Fetch regnet; Panel-Klick „aus" → Fetch stoppt Regen.
4. **Multi-Line-Paste bestanden**: Dialog „3 lines" (Zählung zählt nur nicht-leere Zeilen), Escape schließt (Overlays haben jetzt `focus:` beim Öffnen, auch Multi-Tab-Close). Nichts wird beim Abbruch ausgeführt.
5. **VM1-Sync**: rsync fehlgeschlagen (code 12) → scp-Fallback; beide Binaries gebaut+installiert, bashrc aktuell. Terminal NICHT neu gestartet (anderer Agent). Neues QML/Binary aktiv beim nächsten Terminal-Start.
6. wl-clipboard auf VM2 installiert; VM2-Platte 95 % (328 MB frei).

Screenshots: `shots/vm2-panel2.png` (Panel mit Dropdown + Regen-Zeile), `shots/vm2-conf-rain.png` (Config-Regen), `shots/vm2-paste2.png` (Dialog „3 lines").

---

# Runde 4 (gleicher Tag): Nutzer-Feedback abgearbeitet

1. **„Darstellung lässt sich nicht öffnen"** → VM1 lief noch mit dem alten Binary; Terminal neu gestartet, Panel verifiziert (vm1-panel.png).
2. **Fetch responsive im Split** — drei Root-Causes gefixt:
   - `drawLogoInto` nutzte `cfg.logoCols` statt der responsiven Breite (Overlap!)
   - Boxbreite war fix 46 Spalten → jetzt dynamisch 24–48, Balken wandern mit / entfallen schmal
   - Kopfzeile + Swatch-Zeile passen sich an (userHost-Kappe 22, Swatches reduzieren sich)
   - `toggleSplit` räumt beide Panes und rendert `fetch --once` frisch (vm2-split4.png: beide Panes clean)
3. **Suche**: startet beim ersten Treffer (1/N); Highlighting verifiziert.
4. **Terminal-Einstellungen-Fenster** (⋯ → Einstellungen): Schriftgröße, Cursor-Blink, Copy-on-Select, Paste-Warnung, Scrollback (1000–50000, live), Auto-Banner an/aus, Fetch-Regen. Auto-Banner via `banner=` in fetch.conf, bashrc respektiert es (vm2-nobanner.png: Tab ohne Banner).
5. VM2: de_DE-Locale wirklich generiert (Warning weg), Auto-Lock=0 (hat gesperrt!), wl-clipboard da.
6. Beide VMs auf Stand; VM1-Terminal neu gestartet.

### Nächste Kandidaten (Reddit-Top-10-Umsetzung, „mit Sorgfalt")
- OSC 52 (Clipboard über SSH) im VT-Layer
- Bilder im Terminal (Kitty-Graphics-Protokoll) — größerer Batzen
- Smooth Scrolling / Cursor-Glide
- Tab-Tear-off, Broadcast-Input
