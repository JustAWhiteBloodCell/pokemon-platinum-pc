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
# Each process of a run stays under PT_HARNESS_MEMORY MiB of data (default 4096): past it its allocations fail and the
# run dies alone, not the desktop (docs/harness.md, Memory). A systemd scope would not hold: flatpak moves the sandbox
# into a scope of its own. The limit is per process, so a script that starts runs side by side bounds how many.
ulimit -d $((${PT_HARNESS_MEMORY:-4096} * 1024))
exec flatpak run --filesystem="$root" "${extra[@]}" --env=SDL_AUDIODRIVER=dummy --env=SDL_VIDEODRIVER=dummy \
	--env=PYTHONDONTWRITEBYTECODE=1 --command=python3 org.freedesktop.Sdk//26.08 -I "$@"
