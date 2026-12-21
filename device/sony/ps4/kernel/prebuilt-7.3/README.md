# PS4 Linux 7.3 kernel prebuilt

`bzImage` is the selected PS4 Linux 7.3.0 kernel candidate. Its SHA-256 is
`08e5244a491d1ebe529920b3e139b5c0d2264e1d377eac560a59a3eddd3a6ee6`.

It was built from the PS4 kernel checkout at commit
`d43da64c7ce678a14384409d1625556551df93d1`, with the local PS4 GPU/bridge
working-tree changes present at build time. The corresponding config enables
AMD KVM, vsock, and vhost-vsock; it has no embedded initramfs. Android's AOSP
boot image supplies the Android ramdisk and the PS4 BoardConfig command line.

This prebuilt lets the AOSP product package the selected 7.3 kernel. Rebuild it
from the PS4 kernel tree before replacing the prebuilt after kernel changes.
