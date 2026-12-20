#!/usr/bin/env python3
"""Scale the pinned Googlebook Ruby boot animation for the PS4 1080p display."""

import argparse
import hashlib
import io
from pathlib import Path
import sys
from zipfile import ZIP_STORED, ZipFile, ZipInfo

from PIL import Image


SOURCE_SHA256 = "e76c29d47140fc3fa6bc38fe16a88693021c683f33ec110c4bfa18cdb3096a08"
SOURCE_DESC = "2880 1800 60\nc 1 120 partA\nc 1 0 part0\n"
SOURCE_FRAME_SIZE = (1402, 1800)
SOURCE_TRIM = "1402x1800+739+0"
TARGET_DESC = "1920 1080 60\nc 1 120 partA\nc 0 0 part0\n"
TARGET_FRAME_SIZE = (841, 1080)
TARGET_TRIM = "841x1080+539+0"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path,
                        help="bootanimation.zip extracted from Ruby's system_a EROFS")
    parser.add_argument("output", type=Path, help="destination PS4 bootanimation.zip")
    args = parser.parse_args()

    source_hash = digest(args.source)
    if source_hash != SOURCE_SHA256:
        raise ValueError(f"unexpected Ruby source SHA-256: {source_hash}")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.source) as original:
        names = [item.filename for item in original.infolist()]
        if len(names) != len(set(names)):
            raise ValueError("source animation contains duplicate ZIP entries")
        if original.read("desc.txt").decode("ascii") != SOURCE_DESC:
            raise ValueError("unexpected Ruby source animation description")

        images = [name for name in names if name.startswith(("partA/", "part0/"))
                  and name.lower().endswith(".png")]
        trim_files = [name for name in names if name in ("partA/trim.txt", "part0/trim.txt")]
        counts = {part: sum(name.startswith(part + "/") and name.lower().endswith(".png")
                            for name in images)
                  for part in ("partA", "part0")}
        if counts != {"partA": 1, "part0": 241} or len(images) != 242:
            raise ValueError(f"unexpected Ruby frame counts: {counts}")
        if set(trim_files) != {"partA/trim.txt", "part0/trim.txt"}:
            raise ValueError("Ruby animation is missing a part trim file")

        expected_trim = {
            "partA/trim.txt": 1,
            "part0/trim.txt": counts["part0"],
        }
        for name, count in expected_trim.items():
            lines = original.read(name).decode("ascii").splitlines()
            if lines != [SOURCE_TRIM] * count:
                raise ValueError(f"unexpected trim metadata in {name}")

        transformed = {}
        for name in images:
            with Image.open(io.BytesIO(original.read(name))) as image:
                if image.size != SOURCE_FRAME_SIZE:
                    raise ValueError(f"unexpected dimensions in {name}: {image.size}")
                has_alpha = image.mode in ("RGBA", "LA") or (
                    image.mode == "P" and "transparency" in image.info
                )
                image = image.convert("RGBA" if has_alpha else "RGB")
                image = image.resize(TARGET_FRAME_SIZE, Image.Resampling.LANCZOS)
                encoded = io.BytesIO()
                image.save(encoded, format="PNG", optimize=True, compress_level=9)
                transformed[name] = encoded.getvalue()

        output_bytes = io.BytesIO()
        with ZipFile(output_bytes, "w", compression=ZIP_STORED) as adapted:
            for name in names:
                if name.endswith("/"):
                    continue
                info = ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                info.compress_type = ZIP_STORED
                info.create_system = 3
                info.external_attr = 0o100644 << 16
                if name == "desc.txt":
                    data = TARGET_DESC.encode("ascii")
                elif name in expected_trim:
                    data = ((TARGET_TRIM + "\n") * expected_trim[name]).encode("ascii")
                elif name in transformed:
                    data = transformed[name]
                else:
                    raise ValueError(f"unexpected non-frame entry in Ruby animation: {name}")
                adapted.writestr(info, data)

    args.output.write_bytes(output_bytes.getvalue())
    output_hash = digest(args.output)
    lock = args.output.with_name("bootanimation.sha256")
    lock.write_text(f"{output_hash}  {args.output.name}\n")
    print(f"Scaled {len(images)} frames to {TARGET_FRAME_SIZE[0]}x{TARGET_FRAME_SIZE[1]}")
    print("Canvas: 1920x1080 at 60 fps; 96 px black side margins preserve the source aspect")
    print("Animation: 2-second Googlebook intro, then 60 fps loop until boot completes")
    print(f"Output: {args.output} ({args.output.stat().st_size} bytes)")
    print(f"SHA-256: {output_hash}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"Ruby boot animation adaptation failed: {error}")
