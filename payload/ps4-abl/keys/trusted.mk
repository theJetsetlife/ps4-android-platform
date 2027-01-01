# The vbmeta keys ps4-abl accepts: in the loader payload, in Android and in
# recovery. Change this list, run `make build/keys.c` and tools/sync_ps4_abl.py,
# and rebuild the loader payload.
#
# bridge   the release key and the AOSP test key. Its images are still signed
#          with the test key, so the ps4-abl already on a console accepts them.
#          Anybody can sign with the test key: this stage protects nothing yet.
# release  the release key only. Ship it after the bridge release.
ABL_KEY_STAGE ?= bridge
ABL_KEYS_bridge := ps4-release_rsa4096 aosp-testkey_rsa4096
ABL_KEYS_release := ps4-release_rsa4096
ifeq ($(ABL_KEYS_$(ABL_KEY_STAGE)),)
$(error ABL_KEY_STAGE must be bridge or release, not "$(ABL_KEY_STAGE)")
endif
ABL_TRUSTED := $(addsuffix .avbpubkey,$(ABL_KEYS_$(ABL_KEY_STAGE)))
