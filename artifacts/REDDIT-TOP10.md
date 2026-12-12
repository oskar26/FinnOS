# Top 10 gewünschte Terminal-Features (Communities: Reddit/Lemmy/HN/V2EX/GitHub)

Quellen: [microsoft/terminal Discussion #12932](https://github.com/microsoft/terminal/discussions/12932), [Lemmy „2025 features"](https://lemmy.world/post/23740006), [V2EX Terminal-Thread](https://www.v2ex.com/t/1205213), [Kitty 0.40 Text-Sizing-Thread](https://m.lemmy.pt/posts/lemmy.pt/c/linux@lemmy.ml/comments/8304358), [Phoronix Kwi-Diskussion](https://www.phoronix.com/forums/forum/software/desktop-linux/1674041-kwi-0-2-released-as-kde-s-new-very-promising-terminal-emulator).

| # | Wunsch | Häufigkeit | Bedeutung für FinnOS |
|---|--------|------------|----------------------|
| 1 | **Copy/Paste korrekt — auch über SSH (OSC 52)** | sehr hoch | Clipboard-Integration über Remote-Sessions; OSC 52 write/read im VT-Layer |
| 2 | **Kitty-Graphics-Protocol / Bilder im Terminal** | sehr hoch | Bilder, Previews (fzf, chafa, nix), Icons inline |
| 3 | **Smooth Scrolling + animierter Cursor** | hoch | Sanfter Scrollverlauf, Cursor-Glide (wie Neovide/Kitty 0.40) |
| 4 | **Tab/Pane-Management: Tear-off, Broadcast-Input, Sync-Eingabe** | hoch | Tabs v2: Tabs in Fenster ziehen, Eingabe an mehrere Panes |
| 5 | **Sixel/Text-Sizing-Protocol (gemischte Schriftgrößen)** | mittel-hoch | „Text Sizing Protocol" für Prompts/Markdown im Terminal |
| 6 | **Keyboard-Text-Selection + vi-mode-Navigation** | mittel | Suche, Kopieren, Wortweisen Sprung ohne Maus |
| 7 | **Restorable Sessions (Tabs/Buffer nach Neustart)** | mittel | Session-Persistenz, „letzten Tab wiederherstellen" |
| 8 | **Leichtgewichtigkeit: RAM/VRAM, Startzeit** | mittel-hoch (Phoronix/V2EX) | foot als Benchmark: kein GPU-Zwang, kleine PSS |
| 9 | **Scrollback-Performance bei GB-Historie + Export/Logging** | mittel (V2EX, AI-CLI-Ära) | Ringbuffer, snelle Suche über riesige Historie |
| 10 | **SSH-First-Features: rz/sz, ssh-config, ProxyCommand** | mittel (V2EX) | Native SSH-Integration mit bekanntem Config-Verhalten |

## Bonus-Wünsche (gelistet, aber außerhalb Top 10)
- Emoji-Rendering korrekt, Hover-Links mit Modifikator, Auto-Logging, Trigger/Actions
- Transparenz/Blur (stabil), „no login/no AI" Plainness (Warp-Gegner)
- Bildeinfügen (Paste Image), Multi-Sync-Input

## FinnOS-Stärken, die die Communities explizit loben (beibehalten!)
- Eigenes Theme-System mit Live-Follow, Fetch mit flotten Werten, Tabs ohne Login-Zwang, schnelle Starts.
