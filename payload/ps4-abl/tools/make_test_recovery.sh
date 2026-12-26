#!/usr/bin/env bash
# Test fixture: a kernel-less v4 recovery.img (as BOARD_EXCLUDE_KERNEL_FROM_
# RECOVERY_IMAGE builds it) and a vbmeta that also describes it, signed with
# the AOSP test key like the product vbmeta.
# usage: make_test_recovery.sh HOST_BIN PRODUCT_OUT AVB_KEY OUTDIR
set -euo pipefail
H=$1 P=$2 KEY=$3 O=$4
mkdir -p $O/root && printf 'ps4-abl recovery fixture\n' > $O/root/RECOVERY_FIXTURE
(cd $O/root && find . | sort | cpio -o -H newc --quiet) | gzip -9n > $O/ramdisk-recovery.img
$H/mkbootimg --header_version 4 --ramdisk $O/ramdisk-recovery.img --cmdline "" --output $O/recovery.img
$H/avbtool add_hash_footer --image $O/recovery.img --partition_name recovery \
  --partition_size 33554432 --algorithm SHA256_RSA4096 --key $KEY
$H/avbtool make_vbmeta_image --output $O/vbmeta.img --algorithm SHA256_RSA4096 --key $KEY \
  --include_descriptors_from_image $P/vbmeta.img --include_descriptors_from_image $O/recovery.img \
  --padding_size 4096
