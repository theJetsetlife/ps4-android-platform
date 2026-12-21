# Match the original temporary banner, then use the pinned final UTS timestamp.
init/utsversion-tmp.h: private override KBUILD_BUILD_TIMESTAMP :=
# The original built-in default ramfs predates the final incremental link.
usr/initramfs_data.cpio: private override KBUILD_BUILD_TIMESTAMP := @1797716887
