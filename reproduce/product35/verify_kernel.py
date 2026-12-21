"""Compare the uncompressed x86 kernel payload and relocation records to Product 35."""
import hashlib
from pathlib import Path
import sys


def verify(out):
    compressed = out / "arch/x86/boot/compressed"
    image = bytearray((compressed / "vmlinux.bin").read_bytes())
    # Exact offsets of the kernel and both embedded x86 vDSO GNU build IDs.
    # Only mask those 60 bytes in memory, never in the executable.
    for pos in (47377176, 46155104, 46171100):
        if image[pos - 16:pos] != bytes.fromhex("040000001400000003000000474e5500"):
            raise ValueError(f"Unexpected build ID note at offset {pos}")
        image[pos:pos + 20] = bytes(20)
    if hashlib.sha256(image).hexdigest() != "ef349f51b9048249e629f7f91ed7dc4a2f87f776f7d01423708021102ba81f71":
        raise ValueError("Uncompressed kernel differs outside the three build IDs")
    relocations = (compressed / "vmlinux.relocs").read_bytes()
    if hashlib.sha256(relocations).hexdigest() != "427d47fbfe24a9bd7d4edd4289dc7d0b57cbe31305cd8f419431f86b14378cae":
        raise ValueError("Kernel relocation records differ")
    print("Kernel payload matches except for excluded build IDs. Relocations match exactly.")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))
