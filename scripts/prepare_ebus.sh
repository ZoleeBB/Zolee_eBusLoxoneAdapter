#!/usr/bin/env bash
# Build-time dependency only. Run with a new or empty destination directory.
set -euo pipefail

rev=1c9f4f929d6bfb6bd1b23877b4bfbcd5c76f9b75
repo=https://github.com/yuhu-/ebus.git
here=$(cd -- "$(dirname -- "$0")" && pwd)
dest=${1:?Usage: prepare_ebus.sh EMPTY_OUTPUT_DIRECTORY}
mkdir -p -- "$dest"
dest=$(cd -- "$dest" && pwd)
if [[ -n $(ls -A -- "$dest") ]]; then
  echo "Output library directory must be empty" >&2
  exit 1
fi

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
git -C "$tmp" init --quiet
git -C "$tmp" fetch --quiet --depth=1 "$repo" "$rev"
git -C "$tmp" checkout --quiet --detach FETCH_HEAD
[[ $(git -C "$tmp" rev-parse HEAD) == "$rev" ]]
git -C "$tmp" apply --whitespace=error "$here/ebus-c6.patch"

# Arduino uses src/ as its public and private include root.
mkdir "$tmp/arduino"
lib="$tmp/arduino"
mkdir "$lib/src"
cp "$tmp/LICENSE" "$lib"
cp -R "$tmp/include/ebus" "$lib/src/ebus"
for dir in app core models platform utils; do
  cp -R "$tmp/src/ebus/$dir" "$lib/src/$dir"
done
case "${2:-firmware}" in
  firmware) rm -r "$lib/src/platform/posix" "$lib/src/platform/simulation" ;;
  simulation) ;;  # Native transport regression tests also use the simulated line.
  *) echo "Second argument must be firmware or simulation" >&2; exit 1 ;;
esac
rm "$lib"/src/app/client* "$lib"/src/app/telegram_* "$lib/src/platform/socket.hpp"
cat > "$lib/src/ZoleeEbus.h" <<'HEADER'
#pragma once
#include "ebus/controller.hpp"
HEADER
cat > "$lib/library.properties" <<'PROPERTIES'
name=ZoleeEbus
version=1.0.0
author=Roland Jax and contributors
maintainer=ZoleeBB
sentence=Embedded eBUS transport for the ESP32-C6 Stick.
paragraph=Pinned GPL-3.0-or-later eBUS protocol core with the C6 port and no network bridges.
category=Communication
url=https://github.com/yuhu-/ebus
architectures=esp32
includes=ZoleeEbus.h
PROPERTIES
cp -R "$lib/." "$dest/"
