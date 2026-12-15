#!/usr/bin/env python3
"""Check that Kconfig merge-fragment settings survived olddefconfig.

Adapted from the legacy Googlebook helper at
googlebook/check-kernel-fragments.py in commit
cf5b843aa2cf809fde5f481b46f80a1c175fde3d. This tool only reads files.

Usage: check_fragments.py RESOLVED_CONFIG FRAGMENT [FRAGMENT ...]
"""

from __future__ import annotations

import re
import sys
from pathlib import Path
from typing import Iterable


SET_LINE = re.compile(r"^CONFIG_([A-Za-z0-9_]+)=(.*)$")
UNSET_LINE = re.compile(r"^# CONFIG_([A-Za-z0-9_]+) is not set$")


def parse(path: Path) -> tuple[dict[str, str], set[str]]:
    """Return explicitly set values and symbols required to be unset."""
    wanted: dict[str, str] = {}
    unset: set[str] = set()
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        match = SET_LINE.fullmatch(line)
        if match:
            wanted[match.group(1)] = match.group(2)
            continue
        match = UNSET_LINE.fullmatch(line)
        if match:
            unset.add(match.group(1))
    return wanted, unset


def check(resolved_config: Path, fragments: Iterable[Path]) -> list[str]:
    """Return one diagnostic per setting that differs from the resolved config."""
    resolved, _ = parse(resolved_config)
    failures: list[str] = []
    for fragment in fragments:
        wanted, unset = parse(fragment)
        label = fragment.name
        for key, value in sorted(wanted.items()):
            actual = resolved.get(key, "not set")
            if actual != value:
                failures.append(
                    f"{label}: CONFIG_{key}={value} requested, resolved {actual}"
                )
        for key in sorted(unset):
            if key in resolved:
                failures.append(
                    f"{label}: CONFIG_{key} must be unset, resolved {resolved[key]}"
                )
    return failures


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    resolved_config = Path(args[0])
    fragments = [Path(value) for value in args[1:]]
    try:
        failures = check(resolved_config, fragments)
    except OSError as error:
        print(f"cannot read kernel config input: {error}", file=sys.stderr)
        return 2
    for failure in failures:
        print(f"MISSING {failure}")
    print(f"fragments checked: {len(fragments)}, failures: {len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
