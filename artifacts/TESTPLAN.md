# FinnOS-Terminal & finn-fetch — dein Testplan

Die VM (`finnos-vm`) ist vorbereitet: neuer Build installiert, Auto-Lock
deaktiviert, ein Terminal ist offen, `fetch` ist ein Symlink auf `finn-fetch`.
Einfach am VM-Fenster abarbeiten — jeder Punkt sagt, was du tun musst und was
du sehen solltest.

## A. Beim Öffnen (läuft automatisch)

1. **Terminal schließen und neu öffnen** (Dock → Terminal oder `finn-session --launch terminal`).
   *Erwartet:* Sofort nach dem Prompt erscheint das **finn-fetch Ultra-Panel**
   mit Rahmen (`╭─…╮`), user@host-Kopf, **Dir-Zeile** mit deinem aktuellen
   Verzeichnis, CPU-Sparkline, RAM-/Disk-Balken und der Swatch-Reihe.
   Das Panel lebt ~10 s als Live-Anzeige (CPU-Werte zählen, Glanz wandert),
   dann bleibt der Frame stehen und der Prompt kommt zurück.
   *Früher abbrechen:* `q` drücken — die Hint-Zeile verschwindet sauber.

2. **Prompt prüfen:** `finn@finnos ~/pfad ❯` — user@host grün, Pfad blau,
   Pfeil cyan. In einem git-Repo: gelbe `(branch)`-Angabe hinter dem Pfad
   (`mkdir /tmp/gittest && cd /tmp/gittest && git init`).

3. **Dir-Zeile:** `cd /tmp && fetch` — die Zeile `Dir  /tmp` muss den Pfad
   zeigen; in $HOME als `~`.

## B. Settings-Panel (rechtsklick → „Darstellung")

4. **Rechtsklick ins Terminal** → Menü zeigt: Copy, Paste, Select All,
   Copy All Output, Search, **Darstellung**, Open URL, New Tab, Split View,
   Clear Terminal.
5. **„Darstellung" anklicken.** Erwartet (oben rechts):
   - „Terminal"-Titel
   - **Farbschema**-Zeile mit aktivem Namen (z. B. „Polar Prism")
   - **7 runde Swatches** (Nr. 6 = hell/cream, Nr. 7 = grün)
   - **Schrift / Größe 13 px** + Fontliste (Adwaita Mono, DejaVu Sans Mono,
     Monospace, Noto Sans Mono — nur freie Lizenzen)
   - **− / +**-Buttons ändern die Größe live (10–28 px)
   - **Verhalten**: „Cursor blinkt" (an) und „Kopieren bei Auswahl" (aus)
6. **Schemata durchklicken** — das ganze Terminal (Prompt, Farbechtekst,
   Sparsamkeit des Fetch beim nächsten Start) färbt sich um:
   1 Polar Prism · 2 Dracula · 3 Nord · 4 Gruvbox Dark · 5 Tokyo Night ·
   6 Solarized Light (hell!) · 7 Hacker (grün).
7. **Persistenz:** Schema + Font wählen, Terminal schließen und neu öffnen —
   Einstellungen müssen erhalten bleiben
   (`cat ~/.config/finn/finn-terminal.conf`).
7b. **Eigenes Theme:** im Terminal `finn-theme new MeinTheme` ausführen, die
   Datei `~/.config/finn/terminal-themes/MeinTheme.conf` nach Lust und Laune
   editieren, im Panel auf **↻** klicken → das Theme erscheint als 8. Swatch
   und lässt sich wählen; `fetch --theme=MeinTheme` nutzt es ebenfalls.
7c. **Fetch folgt live:** bei laufendem `fetch` das Schema im Panel wechseln —
   das Panel färbt sich innerhalb ~1 s um, ohne fetch neu zu starten.
8. **„Cursor blinkt" ausschalten** → der Block-Cursor steht still. Wieder an.
9. **„Kopieren bei Auswahl" an** → Text markieren → in jedem anderen Fenster
   Ctrl+V einfügen können (ohne Ctrl+Shift+C).

## C. Fetch-Themes

10. `fetch` starten und **Tasten 1–7** drücken — das Panel färbt sich live um,
    unten steht der Theme-Name. **7 = Hacker**: alles grün-monochrom, und beim
    erneuten `fetch` (oder `[r]`) fällt **Matrix-Regen** über den Aufbau.
    `[s]` wechselt den Shader (half/quad/braille), `[p]` pausiert,
    `[r]` wiederholt die Animation.
11. **Fetch folgt dem Terminal-Schema:** Terminal auf Dracula stellen, neues
    Tab öffnen (oder Terminal neu starten) — der Auto-Fetch erscheint in
    Dracula-Farben. Das koppelt `FINN_TERM_THEME`, das der Terminal an die
    Shell übergibt.

## D. QoL / Features

12. **Split View (Browser-Stil):** Split-Symbol (zwei Rechtecke) in der
    Tab-Leiste — bei nur einem Tab wird automatisch ein **echter zweiter Tab**
    angelegt; beide liegen nebeneinander, getrennt durch eine Linie. Klick in
    die rechte Hälfte macht diesen Tab aktiv und tauscht die Panes. Erneut
    klicken = zurück zu einem Pane.
13. **Suche:** Ctrl+Shift+F → Suchleiste, Treffer werden gelb/purpur
    hervorgehoben, Enter/Shift+Enter blättert, Esc schließt.
14. **Copy All Output:** Rechtsklick → „Copy All Output" → irgendwo einfügen.
15. **Multi-Line-Paste-Schutz (wichtigster Resttest!):**
    zwei Befehle ausgeben lassen (`echo a` ⏎ `echo b`), beide Zeilen mit der
    Maus **über die Zeilengrenze** markieren, **Ctrl+Shift+C**, dann
    **Ctrl+Shift+V** → der Dialog **„Paste multiple lines?"** muss erscheinen
    (Cancel bricht ab, Paste fügt per Bracketed Paste ein, ohne auszuführen).
    *Einzeiler* einfügen → kein Dialog, Text landet direkt am Prompt.
16. **Ctrl+Click auf eine URL** in der Ausgabe (z. B. `echo https://finn-os.org`
    ausführen, dann Ctrl+Klick) → finn-open öffnet den Browser.
17. **Ctrl+Scroll** im Terminal = Schriftgröße; **Ctrl+Shift+K** = Screen +
    Scrollback leeren.

## Bekannte, bewusst offene Punkte
- Fetch-Themes und Terminal-Schema sind gekoppelt (Env), lassen sich im
  laufenden Fetch aber weiterhin frei mit 1–7 übersteuern.
- Der Multi-Line-Dialog (Punkt 15) konnte automatisiert nicht zuverlässig
  getestet werden (Eingabe-Lag der VM) — deshalb bitte von Hand prüfen.
