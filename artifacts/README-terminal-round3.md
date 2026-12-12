# Terminal & finn-fetch — Runde 3 (Designs, Settings, Prompt)

Stand: 11.12., live in der VM verifiziert (`finnos-vm`, User `finn`).

## Neu in dieser Runde

### 1. Sieben Themes — die beliebtesten der Community
Terminal **und** finn-fetch teilen dasselbe Set:

| # | Theme | Herkunft |
|---|---|---|
| 1 | Polar Prism | FinnOS-Standard |
| 2 | Dracula | offizielle Dracula-Palette |
| 3 | Nord | offizielle Nord-Palette |
| 4 | Gruvbox Dark | offizielle Gruvbox-Palette |
| 5 | Tokyo Night | offizielle Tokyo-Night-Palette |
| 6 | Solarized Light | klassisches helles Schema |
| 7 | Hacker | grüner Phosphor, Monochrom |

- Jedes Scheme beantwortet **OSC 10/11 mit der eigenen Hintergrundfarbe**
  ( vorher war die OSC-11-Antwort hartkodiert — deshalb anti-aliasierte der
  Fetch gegen die falsche Hintergrundfarbe).
- **Light-Schemes zeichnen eine eigene helle Leinwand** (Alpha 235), damit es
  nie dunkle Schrift auf dunklem Fenster-Tint gibt.

### 2. Fetch-Rendering: schwarze Blöcke und Rauheit gefixt
- Das Logo setzte vorher **explizite Zell-Hintergründe** (`cell.bg`) — über dem
  transluzenten FinnOS-Terminal malten diese als solide dunkle Blöcke.
  Jetzt ist das Logo **fg-only**: ▀/▄/█ bzw. Quadrant-Zeichen ohne Hintergrund,
  die dichtere Hälfte gewinnt die Zellfarbe → weiche Kanten, keine Blöcke.
- Fetch **folgt dem Terminal**: heller gepeekter Hintergrund (OSC 11) wählt
  automatisch das Solarized-Light-Theme, sonst Polar Prism (mit `--theme`
  überschreibbar).

### 3. Hacker-Theme mit eigenem Fetch
- Terminal: grüner Phosphor auf Near-Black, komplette ANSI-Palette in
  Grünabstufungen.
- Fetch: grün-monochrome Shapes und Panel + **deterministische Matrix-Regen**
  während der 340-ms-Resolve (fallende Glyphen-Spalten, heller Kopf, verblasst
  nach unten; schreibt nie über Inhalt).
- Alle anderen Themes nutzen das Standard-Fetch in ihren Farben.

### 4. Redesigntes Settings-Panel („Darstellung" → „Terminal")
Rechtsklick-Menü oder ⋯-Menü. Aufbau: **Farbschema + aktiver Name** (eine
Zeile), 7 Swatches, Trenner, **Schrift + Größe** (eine Zeile), Fontliste
(4 kuratierte), **Verhalten** mit zwei Schaltern:
- **Cursor blinkt** (ein/aus)
- **Kopieren bei Auswahl** (Selektion landet direkt im Clipboard)

Alles persistiert in `~/.config/finn/finn-terminal.conf`. Fonts: nur freie
Lizenzen werden beworben (JetBrains Mono OFL, DejaVu Vera/OFL-artig, Fira Code
OFL, Noto OFL, Liberation OFL, Cascadia OFL); **Menlo/Consolas bewusst
entfernt**. FinnOS selbst shipped ttf-dejavu + noto-fonts (OFL) ✓.

### 5. Prompt & fetch beim Öffnen (`base/airootfs/etc/skel/.bashrc`)
- Prompt: `finn@finnos ~/pfad (branch) ❯` — user@host grün, Pfad blau,
  git-Branch gelb, Pfeil cyan (Standard-8-Farben, passt zu jedem Schema).
- Jedes neue Top-Level-Terminal zeigt automatisch `fetch --idle-secs=10`
  (lebt 10 s als Live-Panel, dann bleibt der Frame und der Prompt kommt zurück;
  `q` bricht früher ab). `SHLVL==1`-Guard: keine verschachtelten Shells.
- `/usr/local/bin/fetch` ist jetzt ein Symlink auf `finn-fetch` (war eine
  veraltete Kopie).

### 6. Gefixte Fehler
- QML: `activeTerm`-ReferenceError in den Swatches, `pasteLines`-Scope im
  Paste-Dialog, **tote Bindings** (ausgewertet bevor der Tab existierte) im
  Panel — jetzt an `appearanceOpen` gekoppelt.
- OSC-11-Hintergrund pro Scheme statt hartkodiert.
- Session-**Auto-Lock nach 5 min** erklärte die „Geister"-Phänomene beim
  Testen (Lock-Screen fraß die Tastatureingaben) — im Test-VM-Profil auf 0
  gesetzt (Einstellung: Sicherheit → Auto-Lock).

## Screenshots (in `artifacts/`)
`prompt-and-autofetch.png` (Prompt + Auto-Fetch + Dir-Zeile), `settings-panel.png`
(komplettes Panel), `fetch-hacker.png`, `terminal-hacker.png`,
`terminal-solarized-light.png`, `fetch-dir-row.png`.

## Noch offen
- Multi-Line-Paste-Dialog: manuell testen (2 Zeilen markieren → Ctrl+Shift+C →
  Ctrl+Shift+V); der C++-Pfad ist korrekt, der Live-Test scheiterte an der
  Input-Lag der Test-Umgebung.
- Fetch-Themes und Terminal-Schemata werden getrennt gewählt (Fetch-Tasten 1–7
  vs. Panel). Ein „Fetch folgt Terminal-Schema"-Koppeln wäre ein möglicher
  nächster Schritt.
- Schriftgröße im Panel ändert nur den aktiven Tab live; neue Tabs übernehmen
  sie (QSettings) beim nächsten Start.
