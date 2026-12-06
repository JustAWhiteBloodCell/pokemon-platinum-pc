#!/usr/bin/env bash
# Run a harness script with Python inside the Flatpak SDK that libdesmume was built in. Headless: no window, no audio.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
extra=()
for a in "$@"; do [ -e "$a" ] && extra+=(--filesystem="$(cd "$(dirname "$a")" && pwd)":ro); done
exec flatpak run --filesystem="$root" "${extra[@]}" --env=SDL_AUDIODRIVER=dummy --env=SDL_VIDEODRIVER=dummy \
	--env=PYTHONDONTWRITEBYTECODE=1 --command=python3 org.freedesktop.Sdk//26.08 -I "$@"
