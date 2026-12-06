#!/usr/bin/env bash
# Fetch and build the pinned DeSmuME library (libdesmume) into .harness/, inside the Flatpak SDK (no sudo).
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
source "$root/tools/harness/pin.env"
h=$root/.harness
mkdir -p "$h"

fetch() { # dir url rev
	[ -d "$1/.git" ] || git clone --quiet "$2" "$1"
	git -C "$1" cat-file -e "$3^{commit}" 2>/dev/null || git -C "$1" fetch --quiet origin "$3"
	git -C "$1" checkout --quiet --detach "$3"
}
fetch "$h/libpcap" "$LIBPCAP_URL" "$LIBPCAP_REV"
fetch "$h/desmume" "${DESMUME_LOCAL:-$DESMUME_URL}" "$DESMUME_REV"

# Without context lines, so no DeSmuME code is copied here. Skips a patch that is already applied.
for patch in "$root"/tools/harness/patches/*.patch; do
	git -C "$h/desmume" apply --unidiff-zero --reverse --check "$patch" 2>/dev/null ||
		git -C "$h/desmume" apply --unidiff-zero "$patch"
done

flatpak run --filesystem="$root" --command=bash org.freedesktop.Sdk//26.08 -c "
	set -e
	if [ ! -f '$h/deps/lib/libpcap.a' ]; then
		cmake -S '$h/libpcap' -B '$h/libpcap/build' -G Ninja -DCMAKE_BUILD_TYPE=Release \
			-DCMAKE_INSTALL_PREFIX='$h/deps' -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF \
			-DDISABLE_DBUS=ON -DDISABLE_RDMA=ON -DDISABLE_BLUETOOTH=ON -DDISABLE_LINUX_USBMON=ON \
			-DDISABLE_NETMAP=ON -DDISABLE_DPDK=ON -DBUILD_WITH_LIBNL=OFF -DENABLE_REMOTE=OFF
		ninja -C '$h/libpcap/build' install >/dev/null
		rm -f '$h'/deps/lib/libpcap.so*
	fi
	export PKG_CONFIG_PATH='$h/deps/lib/pkgconfig:$h/deps/lib64/pkgconfig'
	b='$h/desmume/build'
	[ -f \"\$b/build.ninja\" ] || meson setup \"\$b\" '$h/desmume/desmume/src/frontend/interface' \
		--buildtype=release -Dwarning_level=0
	ninja -C \"\$b\" -j${JOBS:-6}
"
ls -l "$h/desmume/build/libdesmume.so"
