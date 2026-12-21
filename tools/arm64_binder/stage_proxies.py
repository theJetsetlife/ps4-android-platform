"""Resolve Ruby proxy dependencies in the temporary VM only."""
from pathlib import Path
import re
import shutil
import subprocess
import sys


def stage(product, root):
    lib = root / "system/lib64"
    bionic = root / "apex/com.android.runtime/lib64/bionic"
    search = [lib, bionic, product / "system/lib64"]
    for module in ("art", "i18n", "os.statsd", "neuralnetworks", "tethering"):
        search.append(product / f"apex/com.android.{module}/lib64")

    # This VM has no apexd or linkerconfig service. Use one isolated test
    # filesystem and fail if a DT_NEEDED entry has no product provider.
    pending = [file.name for file in lib.glob("libproxy_arm64_to_x86_64_*.so")]
    seen = set()
    while pending:
        name = pending.pop()
        if name in seen:
            continue
        if name != Path(name).name:
            raise ValueError(f"Unexpected dependency path {name}")
        for directory in search:
            provider = directory / name
            if not provider.is_symlink() and provider.is_file():
                break
        else:
            raise ValueError(f"Missing x86-64 library {name}")
        if directory not in (lib, bionic):
            dest = lib / name
            if dest.is_symlink() or dest.exists():
                raise ValueError(f"Conflicting library {name}")
            shutil.copyfile(provider, dest)
        table = subprocess.check_output(["readelf", "-dW", provider], text=True,
                                        env={"LC_ALL": "C", "PATH": "/usr/bin:/bin"})
        pending.extend(re.findall(r"\(NEEDED\).*?\[(.*?)\]", table))
        seen.add(name)

    icu = Path("apex/com.android.i18n/etc/icu")
    shutil.copytree(product / icu, root / icu)
    print(f"Resolved {len(seen)} host libraries including proxies")


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
