#!/usr/bin/env python3
"""Check that Kconfig merge-fragment settings survived olddefconfig.

Adapted from the legacy Googlebook helper at
googlebook/check-kernel-fragments.py in commit
cf5b843aa2cf809fde5f481b46f80a1c175fde3d. This tool only reads files.

Usage: check_fragments.py RESOLVED_CONFIG FRAGMENT [FRAGMENT ...]

A required-unset entry ("# CONFIG_X is not set" or "CONFIG_X=n") passes only
when the resolved config records X as not set; an absent X is reported.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path
from typing import Iterable


SET_LINE = re.compile(r"^CONFIG_([A-Za-z0-9_]+)=(.*)$")
UNSET_LINE = re.compile(r"^# CONFIG_([A-Za-z0-9_]+) is not set$")
VALUE = re.compile(r'^(?:[ymn]|-?[0-9]+|0[xX][0-9a-fA-F]+|"(?:\\.|[^"\\])*")$')


def parse(path: Path) -> tuple[dict[str, str], set[str]]:
    """Return explicitly set values and symbols required to be unset."""
    wanted: dict[str, str] = {}
    unset: set[str] = set()
    for line_number, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw_line.strip()
        match = SET_LINE.fullmatch(line)
        if match:
            if not VALUE.fullmatch(match.group(2)):
                raise ValueError(f"{path}:{line_number}: invalid Kconfig value: {line}")
            if match.group(2) == "n":
                if match.group(1) in wanted:
                    raise ValueError(f"{path}:{line_number}: conflicting setting for CONFIG_{match.group(1)}")
                unset.add(match.group(1))
                continue
            if match.group(1) in unset:
                raise ValueError(f"{path}:{line_number}: conflicting setting for CONFIG_{match.group(1)}")
            previous = wanted.get(match.group(1))
            if previous is not None and previous != match.group(2):
                raise ValueError(f"{path}:{line_number}: conflicting setting for CONFIG_{match.group(1)}")
            wanted[match.group(1)] = match.group(2)
            continue
        match = UNSET_LINE.fullmatch(line)
        if match:
            if match.group(1) in wanted:
                raise ValueError(f"{path}:{line_number}: conflicting setting for CONFIG_{match.group(1)}")
            unset.add(match.group(1))
            continue
        if line.startswith("# CONFIG_") or (line and not line.startswith("#")):
            raise ValueError(f"{path}:{line_number}: invalid Kconfig fragment line: {line}")
    if not wanted and not unset:
        raise ValueError(f"{path}: no Kconfig assignments found")
    return wanted, unset


def check(resolved_config: Path, fragments: Iterable[Path]) -> list[str]:
    """Return one diagnostic per setting that differs from the resolved config."""
    resolved, resolved_unset = parse(resolved_config)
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
            elif key not in resolved_unset:
                # Kconfig records a disabled symbol it writes as "# CONFIG_X
                # is not set". Absence means a misspelled or renamed symbol,
                # or one Kconfig did not write (unmet dependencies or no
                # prompt). Report it: a typo would otherwise pass while the
                # intended option stays enabled through the base config.
                failures.append(
                    f"{label}: CONFIG_{key} must be unset, absent from resolved config "
                    "(misspelled, renamed or dependency unmet)"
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
    except (OSError, ValueError) as error:
        print(f"invalid kernel config input: {error}", file=sys.stderr)
        return 2
    for failure in failures:
        print(f"MISSING {failure}")
    print(f"fragments checked: {len(fragments)}, failures: {len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
