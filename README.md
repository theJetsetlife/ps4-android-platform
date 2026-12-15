# PS4 Android Platform

An independent Android 17 desktop port for original, Slim and Pro PS4 systems.
The intended Android product is `ps4_android` and the device is `ps4`.
The first component merges display synchronization fences on x86-64 Jaguar.
It borrows input descriptors and transfers ownership of the result to the caller.
See [build instructions](BUILDING.md). Integration with the display HAL and hardware testing remain open.

The scanout library registers single-plane linear XRGB8888 or ARGB8888
buffers on a DRM device supporting explicit framebuffer modifiers. The allocator
owns the GEM handle. The caller must retire the framebuffer before removal.
DMA-BUF import, plane selection and presentation remain separate work.
