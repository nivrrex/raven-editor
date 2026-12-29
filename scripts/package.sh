#!/bin/sh
# Builds a Release binary and packages it as a Debian .deb with desktop entry and icons.
# Usage: scripts/package.sh [build-dir]
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build="${1:-$root/build-package}"
version=$(sed -n 's/^project(raven_editor VERSION \([^ ]*\).*/\1/p' "$root/CMakeLists.txt")
arch=$(dpkg --print-architecture)
outdir="$build/package"
pkgname="raven-editor"
compat="${RAVEN_COMPAT_X86:-0}"
cmake_extra=""
suffix=""
case "$compat" in
	1|ON|on|true|TRUE)
		cmake_extra="-DRAVEN_COMPAT_X86=ON"
		suffix="_compat"
		;;
esac
debfile="$outdir/${pkgname}_${version}-99_${arch}${suffix}.deb"
stage="$outdir/${pkgname}_${version}-99_${arch}${suffix}"

# shellcheck disable=SC2086
cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release $cmake_extra
cmake --build "$build" --parallel 4

rm -rf "$stage" "$debfile"
mkdir -p "$stage/DEBIAN"
DESTDIR="$stage" cmake --install "$build" --prefix /usr >/dev/null
# Install documentation and licenses under /usr/share/doc (Debian convention).
docdir="$stage/usr/share/doc/$pkgname"
mkdir -p "$docdir"
cp "$root/README.md" "$root/THIRD_PARTY.md" "$root/KNOWN_LIMITS.md" "$docdir/"
cp "$root/third_party/raven/LICENSE" "$docdir/LICENSE-Raven.txt"
cp "$root/third_party/mimalloc/LICENSE" "$docdir/LICENSE-mimalloc.txt"
cp "$root/third_party/stringzilla/LICENSE" "$docdir/LICENSE-StringZilla.txt"
installed_kb=$(du -sk "$stage/usr" | awk '{print $1}')
cat > "$stage/DEBIAN/control" <<EOF2
Package: ${pkgname}
Version: ${version}~99
Section: editors
Priority: optional
Architecture: ${arch}
Installed-Size: ${installed_kb}
Depends: libc6, libx11-6, libxext6
Maintainer: Raven Editor <noreply@localhost>
Description: C11 desktop text editor built on Raven
 Lightweight tabbed/single-window text editor with syntax highlighting,
 line/column editing, find/replace, UTF-8/GBK/ANSI and a CPU software
 renderer (optional Vulkan backend).
EOF2
dpkg-deb --build --root-owner-group "$stage" "$debfile" >/dev/null
rm -rf "$stage"
echo "packaged: $debfile"
