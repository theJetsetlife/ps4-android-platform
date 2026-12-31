#!/usr/bin/env bash
# Rebuild every kexec blob from this source and ../magic.h.
#   build-all.sh          rebuild googlebook-loader-elf/kexec/<fw>/kexec.bin
#   build-all.sh --check  only compare with the blobs in the repository
# The stored blobs were built with GCC 16.2.1; other compilers give other bytes.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
dest=../googlebook-loader-elf/kexec; tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT; bad=0
for def in $(grep -oE 'PS4_[0-9]+_[0-9]+' ../magic.h | sort -u -V); do
    IFS=_ read -r _ major minor <<< "$def"; fw=$major$minor
    make -s FW_DEFINE="$def" BUILD_DIR="$tmp/$fw" 2> "$tmp/log" || { cat "$tmp/log"; exit 1; }
    if [ "${1:-}" = --check ]; then
        cmp "$tmp/$fw/kexec.bin" "$dest/$fw/kexec.bin" || bad=1
    else
        mkdir -p "$dest/$fw"; cp "$tmp/$fw/kexec.bin" "$dest/$fw/kexec.bin"
    fi
done
[ $bad = 0 ] && echo "kexec blobs: OK" || { echo "kexec blobs: DIFFERENT"; exit 1; }
