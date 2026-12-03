#!/usr/bin/env bash
# End-to-end test of the actual transport wrapper and the patched virtual wire.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
bash "$root/scripts/prepare_ebus.sh" "$build/library" simulation
cd "$build"
flags=(-std=c++17 -pthread -DPOSIX=1 -DEBUS_SIMULATION=1 "-I$build/library/src")
find library/src -name '*.cpp' -print0 |
  xargs -0 -P4 -n1 "${CXX:-g++}" "${flags[@]}" -c
"${CXX:-g++}" "${flags[@]}" "$root/tests/ebus_transport.cpp" ./*.o -o test
./test
