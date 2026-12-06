#!/usr/bin/env bash
# Run a harness script with Python inside the Flatpak SDK that libdesmume was built in. Headless: no window, no audio.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
harness=$(readlink -f "$root/.harness")
extra=()
# A worktree links .harness to the main checkout's; the sandbox must see where the link points.
[ "$harness" != "$root/.harness" ] && extra+=(--filesystem="$harness")
# Files named on the command line from elsewhere (the ROM) are shown read-only. Not those inside the repository or
# .harness: a read-only mount there would hide them from writes (an existing screenshot could not be replaced).
for a in "$@"; do
	[ -e "$a" ] || continue
	d=$(cd "$(dirname "$a")" && pwd -P)
	case "$d/" in "$root"/* | "$harness"/*) ;; *) extra+=(--filesystem="$d":ro) ;; esac
done
exec flatpak run --filesystem="$root" "${extra[@]}" --env=SDL_AUDIODRIVER=dummy --env=SDL_VIDEODRIVER=dummy \
	--env=PYTHONDONTWRITEBYTECODE=1 --command=python3 org.freedesktop.Sdk//26.08 -I "$@"
