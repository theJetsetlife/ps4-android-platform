#!/usr/bin/env bash
# Release channels, each with its own key. Uses throwaway keys with the real
# names: the private release keys are not needed.
# usage: channel_test.sh LAYOUT.sfdisk PRODUCT_OUT AVBTOOL AOSP_TEST_KEY
set -euo pipefail
LAYOUT=$1 OUT=$2 AVBTOOL=$3 TEST_KEY=$4
B=build/chan; rm -rf $B; mkdir -p $B
cp "$TEST_KEY" $B/aosp-testkey_rsa4096.pem
for k in ps4-stable ps4-beta ps4-dev unknown; do
  openssl genpkey -quiet -algorithm RSA -pkeyopt rsa_keygen_bits:4096 -out $B/${k}_rsa4096.pem &
done
wait
for k in ps4-stable ps4-beta ps4-dev aosp-testkey unknown; do
  "$AVBTOOL" extract_public_key --key $B/${k}_rsa4096.pem --output $B/${k}_rsa4096.avbpubkey
  "$AVBTOOL" make_vbmeta_image --output $B/$k.img --algorithm SHA256_RSA4096 --key $B/${k}_rsa4096.pem \
    --include_descriptors_from_image "$OUT/vbmeta.img" --padding_size 4096
done
python3 tools/embed_keys.py $B/keys.c $B/{ps4-stable,ps4-beta,ps4-dev,aosp-testkey}_rsa4096.avbpubkey
make -s $B/channel_test
truncate -s 128G $B/disk.img
sed 's/USERDATA_SECTORS/134217728/' "$LAYOUT" | sfdisk -q $B/disk.img >/dev/null
$B/channel_test $B/disk.img "$OUT/boot.img" "$OUT/init_boot.img" "$OUT/recovery.img" $B
rm -rf $B
