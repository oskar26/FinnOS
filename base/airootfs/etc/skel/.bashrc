#
# ~/.bashrc — FinnOS default
#

# If not running interactively, don't do anything
[[ $- != *i* ]] && return

alias ls='ls --color=auto'
alias grep='grep --color=auto'

# FinnOS prompt im Zweizeilen-Stil (wie es viele moderne Setups haben):
#   ╭─● finn@finnos  ~/pfad  (branch)
#   ╰─❯
# user@host grün, Pfad blau, git-Branch gelb, Rahmenpfeil cyan — nur
# Standard-8-Farben, funktioniert in jedem Farbschema.
__finn_git_branch() {
    local b
    b=$(git symbolic-ref --quiet --short HEAD 2>/dev/null) || return
    printf ' (%s)' "$b"
}
# Adaptiver Prompt: in schmalen Splits (< 34 Spalten) ohne user@host-Zeile,
# damit der Prompt nie mitten im Wort umbricht.
__finn_ps1() {
    if (( ${COLUMNS:-80} < 34 )); then
        PS1='\[\e[1;36m\]❯\[\e[0m\] \[\e[1;34m\]\w\[\e[33m\]$(__finn_git_branch)\[\e[0m\] '
    else
        PS1='\[\e[1;32m\]╭─\u@\h\[\e[0m\] \[\e[1;34m\]\w\[\e[33m\]$(__finn_git_branch)\[\e[0m\]\n\[\e[1;36m\]╰─❯\[\e[0m\] '
    fi
}
PROMPT_COMMAND="__finn_ps1${PROMPT_COMMAND:+;$PROMPT_COMMAND}"
PS1='\[\e[1;32m\]╭─\u@\h\[\e[0m\] \[\e[1;34m\]\w\[\e[33m\]$(__finn_git_branch)\[\e[0m\]\n\[\e[1;36m\]╰─❯\[\e[0m\] '

# finn-fetch begrüßt jedes neue Top-Level-Terminal mit dem Systempanel —
# als Banner OHNE Steuerung (keine Hotkeys, keine Fußzeile): der Frame
# bleibt stehen, der Prompt erscheint sofort danach. Interaktiv mit allen
# Steuerungen bleibt `fetch` jederzeit manuell aufrufbar.
if [[ $SHLVL == 1 && -t 1 ]] && command -v fetch >/dev/null 2>&1; then
    # Live-Banner: Animationen + laufende Werte, aber ohne Tastensteuerung.
    # Im Terminal-Einstellungen-Fenster abschaltbar (banner=0 in fetch.conf).
    if ! grep -qsE "^banner=(0|false)" "$HOME/.config/finn/fetch.conf"; then
        fetch --idle-quiet --idle-secs=12
    fi
fi
