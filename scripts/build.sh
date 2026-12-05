#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
output=${1:?Usage: scripts/build.sh <output-directory> <positive-build-number>}
number=${2:?Missing build number}
[[ $number =~ ^[1-9][0-9]{0,9}$ ]] && (( number <= 4294967295 )) || { echo "Invalid build number" >&2; exit 1; }
mkdir -p "$output"
output=$(cd "$output" && pwd)
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
bash "$root/scripts/prepare_ebus.sh" "$temp/ZoleeEbus"
fqbn='esp32:esp32:esp32c6:FlashSize=4M,FlashMode=dio,FlashFreq=40,PartitionScheme=no_fs,CDCOnBoot=cdc'
arduino-cli compile --fqbn "$fqbn" --library "$temp/ZoleeEbus" \
    --build-path "$temp/compiled" \
    --build-property "compiler.S.extra_flags=\"-Wa,-I$root/assets/display/pixels\"" \
    --build-property "compiler.cpp.extra_flags=-DZOLEE_RELEASE_NUMBER=${number}U" "$root/firmware"
# Confirm Arduino startup dispatches to our deferred health-check hook.
grep -Eq '^verifyRollbackLater +.*/sketch/ota[.]cpp[.]o$' "$temp/compiled/firmware.ino.map"
python3 "$root/scripts/package_ota.py" "$temp/compiled/firmware.ino.bin" "$number" "$output/zolee-ebus-c6.ota"
cp "$temp/compiled/firmware.ino.merged.bin" "$output/zolee-ebus-c6-factory.bin"
# Preserve the exact patched library alongside the corresponding firmware release.
cat "$root/scripts/THIRD_PARTY_NOTICES.txt" "$root/assets/display/Barlow-OFL.txt" > "$output/THIRD_PARTY_NOTICES.txt"
tar -czf "$output/ebus-c6-source.tar.gz" -C "$temp" ZoleeEbus
(cd "$output" && sha256sum zolee-ebus-c6.ota zolee-ebus-c6-factory.bin ebus-c6-source.tar.gz THIRD_PARTY_NOTICES.txt > SHA256SUMS)
