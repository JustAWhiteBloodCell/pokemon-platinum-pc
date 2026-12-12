#!/bin/sh
# The Flatpak's command (docs/design/release.md): the play program with the field rules shipped beside it and the
# save in the app's own data folder. Arguments after these win, as the last of each is the one read.
data="${XDG_DATA_HOME:-$HOME/.local/share}"
mkdir -p "$data"
exec /app/bin/pt_play --rules /app/share/pt-engine/field --save "$data/game.sav" "$@"
