#!/bin/sh
# Fetches the Windows software Vulkan runtime bundled in the Windows release:
#   vulkan_lvp.dll + lvp_icd.x86_64.json  (Mesa lavapipe, MIT)
#   vulkan-1.dll                          (Khronos Vulkan-Loader, Apache-2.0)
# Usage: scripts/fetch-lavapipe.sh <output-dir>
set -eu
out="${1:-lavapipe-win64}"
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mesa_url="https://github.com/pal1000/mesa-dist-win/releases/download/26.3.3/mesa3d-26.3.3-release-msvc.7z"
mesa_sha="13e1eac06eae95235d9fc539479e76249aae620073db2a9f3724c25a4d92f48c"
loader_url="https://repo.msys2.org/mingw/mingw64/mingw-w64-x86_64-vulkan-loader-1~1.4.370.0-1-any.pkg.tar.zst"
loader_sha="af736b3a5b1fa4d97fc6543ef3e294635c13fbb359939b969c467f8dff942e05"
curl -fsSL -o "$tmp/mesa.7z" "$mesa_url"
echo "$mesa_sha  $tmp/mesa.7z" | sha256sum -c -
if command -v 7z >/dev/null 2>&1; then
  (cd "$tmp" && 7z x -y mesa.7z x64/vulkan_lvp.dll x64/lvp_icd.x86_64.json >/dev/null)
else
  echo "7z is required to extract the Mesa archive" >&2; exit 1
fi
curl -fsSL -o "$tmp/vkloader.pkg.tar.zst" "$loader_url"
echo "$loader_sha  $tmp/vkloader.pkg.tar.zst" | sha256sum -c -
tar --zstd -xf "$tmp/vkloader.pkg.tar.zst" -C "$tmp" mingw64/bin/vulkan-1.dll
cp "$tmp/x64/vulkan_lvp.dll" "$tmp/x64/lvp_icd.x86_64.json" "$tmp/mingw64/bin/vulkan-1.dll" "$out/"
echo "lavapipe files written to $out"
