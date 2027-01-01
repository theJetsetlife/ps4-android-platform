#!/usr/bin/env bash
# Each key stage against vbmeta signed by the release key, the AOSP test key
# and an unknown key. Uses throwaway keys: the real release key is not needed.
# usage: keys_test.sh LAYOUT.sfdisk PRODUCT_OUT AVBTOOL AOSP_TEST_KEY
set -euo pipefail
LAYOUT=$1 OUT=$2 AVBTOOL=$3 TEST_KEY=$4
B=build/keyt; rm -rf $B; mkdir -p $B
cp "$TEST_KEY" $B/test.pem
for k in release unknown; do openssl genpkey -quiet -algorithm RSA -pkeyopt rsa_keygen_bits:4096 -out $B/$k.pem; done
for k in release test unknown; do
  "$AVBTOOL" extract_public_key --key $B/$k.pem --output $B/$k.avbpubkey
  "$AVBTOOL" make_vbmeta_image --output $B/$k.img --algorithm SHA256_RSA4096 --key $B/$k.pem \
    --include_descriptors_from_image "$OUT/vbmeta.img" --padding_size 4096
done
truncate -s 128G $B/disk.img
sed 's/USERDATA_SECTORS/134217728/' "$LAYOUT" | sfdisk -q $B/disk.img >/dev/null
check() { # STAGE KEY EXPECTED
  printf 'keys: %s build, %s key: ' "$1" "$2"
  $B/$1 $B/disk.img "$OUT/boot.img" "$OUT/init_boot.img" $B/$2.img "$3" 2>$B/log.txt || { cat $B/log.txt; exit 1; }
}
python3 tools/embed_keys.py $B/bridge.c $B/release.avbpubkey $B/test.avbpubkey
python3 tools/embed_keys.py $B/only.c $B/release.avbpubkey
make -s $B/bridge KEYT_TABLE=$B/bridge.c; make -s $B/only KEYT_TABLE=$B/only.c
check bridge release green; check bridge test green; check bridge unknown refused
check only release green; check only test refused; check only unknown refused
rm -rf $B
