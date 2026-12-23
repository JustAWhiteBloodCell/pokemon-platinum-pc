#!/bin/sh
# Run by the scripts that build in the Flatpak SDK. Prints the flatpak flags that share one compiler cache among all
# worktrees, which the sandbox would otherwise keep from the host, and the pinned sources tools/fetch.py downloaded.
# usage: flatpak run $(tools/build_env.sh) ...
cache=${XDG_CACHE_HOME:-$HOME/.cache}
mkdir -p "$cache/pokemon-platinum-pc-ccache" "$cache/pokemon-platinum-pc-sources"
echo "--filesystem=$cache/pokemon-platinum-pc-ccache --env=CCACHE_DIR=$cache/pokemon-platinum-pc-ccache --env=CCACHE_MAXSIZE=20G" \
	"--filesystem=$cache/pokemon-platinum-pc-sources:ro --env=PT_SOURCES=$cache/pokemon-platinum-pc-sources"
