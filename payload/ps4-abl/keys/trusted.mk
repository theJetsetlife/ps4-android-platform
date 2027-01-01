# The vbmeta keys in every copy of ps4-abl: the loader payload, Android and
# recovery. After a change, run `make build/keys.c` and tools/sync_ps4_abl.py
# and rebuild the loader payload.
#
# A console accepts one channel only, see enum abl_channel in src/misc.h. The
# AOSP test key works until the first successful start of a channel image. It is
# there so existing consoles can update; anybody can sign with it. Remove it
# when no console needs that step any more.
ABL_TRUSTED := ps4-stable_rsa4096.avbpubkey ps4-beta_rsa4096.avbpubkey \
  ps4-dev_rsa4096.avbpubkey aosp-testkey_rsa4096.avbpubkey
