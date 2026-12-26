# libavb (unmodified)

Copied without changes from AOSP `external/avb` at commit
`ba2dec4b035b0a3b61c5f8f8a74d86bcd450b1ee` ("Snap for 15066319 from 9670c9fa9f4f0407ad54ebf9396eb5d4cbf46676 to 26Q2-release").

- Sources: the `avb_sources` list of `external/avb/Android.bp`, plus the
  portable C crypto backend `libavb/crypto` (`avb_crypto_ops_impl_crypto`).
- Not copied: `avb_sysdeps_posix.c` (ps4-abl provides `src/avb_sysdeps.c`),
  the BoringSSL backend, libavb_ab, libavb_cert, libavb_user, tools and tests.
- License: see `LICENSE` (MIT, Apache-2.0 for some files; per-file headers).
- `SHA256SUMS` pins every file; `make test` checks it, so any edit here fails
  the build.
