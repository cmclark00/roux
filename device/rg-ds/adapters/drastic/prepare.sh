#!/usr/bin/env bash
# Restrict the private inputs to required files. Never import game saves.
set -euo pipefail
if (( $# != 3 )); then
    echo "Usage: $0 WORKSPACE LOCAL-INPUTS RCHEEVOS" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
dest=$(realpath -m "$1")/rgds
inputs=$(realpath "$2")
mkdir -p "$dest"
stage=$(mktemp -d "$dest/.gamma.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
(cd "$inputs/core" && sha256sum -c <<'SUMS'
3b27eee0c480df818e5adfde227f4b92ce57bc468562f7f7f079a121b8dcd902  libdrastic_arm64.so
ab2636e9c9a53d1d0d77a1fecf34267de7a78114b2587de467c1769236644399  libdrastic_cpu.so
SUMS
)
"$here/build.sh" "$inputs/src" "$3" "$stage"
for file in core/libdrastic_{arm64,cpu}.so data/game_database.xml data/config/LC_default.dat \
    data/system/{drastic_bios_arm7,drastic_bios_arm9,nds_firmware_modified}.bin; do
    install -Dm644 "$inputs/$file" "$stage/$file"
done
python3 "$here/libraries.py" "$inputs" "$stage"
chmod 755 "$stage/runtime/linker64"
tar -C "$stage" -cf "$stage/local.tar" core data runtime probe LICENSE-rcheevos
mv "$stage/local.tar" "$dest/gamma.tar"
