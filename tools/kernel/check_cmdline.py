#!/usr/bin/env python3
"""Check the composed PS4 kernel command line keeps the IOMMU policy intact.

The ACK 6.18.21 x86 setup code (arch/x86/kernel/setup.c) builds the boot
command line from CONFIG_CMDLINE. With CONFIG_CMDLINE_BOOL=y and
CONFIG_CMDLINE_OVERRIDE unset, the loader's command line is appended after the
built-in one, so a loader argument such as ``amd_iommu=off`` or ``iommu=off``
silently cancels the built-in ``amd_iommu=force_isolation``. This tool
composes the command line the same way and rejects such arguments. It only
reads files; it cannot prove what a loader passes at boot.

Usage:
  check_cmdline.py RESOLVED_CONFIG --loader FILE
      Compose CONFIG_CMDLINE with the loader's boot-argument file.
  check_cmdline.py RESOLVED_CONFIG --proc-cmdline FILE
      Check a captured /proc/cmdline (already composed by the kernel).

Rejected (matching the pinned parsers in drivers/iommu/amd/init.c,
arch/x86/kernel/pci-dma.c and drivers/iommu/iommu.c):
  amd_iommu=<any option starting with "off">
  iommu=<any option starting with "off" or "pt">
  iommu.passthrough=<true>
  iommu.strict=<false>
  acpi=off (arch/x86/kernel/acpi/boot.c: no ACPI tables, so no IVRS table
            and no AMD IOMMU is detected)
and the composed line must contain amd_iommu=force_isolation. In --loader
mode a bootconfig that would be applied ("bootconfig" on the line or
CONFIG_BOOT_CONFIG_FORCE=y) is also rejected, because its kernel.* keys are
added by the kernel and are only visible in a captured /proc/cmdline.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

REQUIRED = ("amd_iommu", "force_isolation")
# lib/ctype.c whitespace, including Latin-1 NBSP (0xa0).
_SPACE = " \t\n\v\f\r\xa0"


def _config_value(config: str, key: str) -> str | None:
    """Return the raw value of CONFIG_KEY, or None when it is not set."""
    prefix = f"CONFIG_{key}="
    for line in config.splitlines():
        if line.startswith(prefix):
            return line[len(prefix):]
    return None


def builtin_cmdline(resolved_config: Path) -> tuple[str, bool]:
    """Return (CONFIG_CMDLINE, override) from a resolved Kconfig file."""
    config = resolved_config.read_text(encoding="utf-8")
    if _config_value(config, "CMDLINE_BOOL") != "y":
        return "", False
    raw = _config_value(config, "CMDLINE")
    if raw is None or len(raw) < 2 or raw[0] != '"' or raw[-1] != '"':
        raise ValueError("CONFIG_CMDLINE_BOOL=y without a quoted CONFIG_CMDLINE")
    value = re.sub(r"\\(.)", r"\1", raw[1:-1])
    return value, _config_value(config, "CMDLINE_OVERRIDE") == "y"


def bootconfig_forced(resolved_config: Path) -> bool:
    """Return True when CONFIG_BOOT_CONFIG_FORCE applies bootconfig always."""
    config = resolved_config.read_text(encoding="utf-8")
    return (_config_value(config, "BOOT_CONFIG") == "y" and
            _config_value(config, "BOOT_CONFIG_FORCE") == "y")


def compose(builtin: str, override: bool, loader: str) -> str:
    """Mirror the CONFIG_CMDLINE_BOOL branch of x86 setup_arch()."""
    if override:
        return builtin
    if builtin:
        return f"{builtin} {loader}"
    return loader


def _next_arg(args: str) -> tuple[str, str | None, str]:
    """Mirror lib/cmdline.c next_arg(): return (param, value, rest).

    Quotes toggle whitespace splitting; only a leading quote of the argument
    or of its value and the matching final quote are removed, as the kernel
    does by writing NUL bytes into the argument.
    """
    quoted = args.startswith('"')
    if quoted:
        args = args[1:]
    in_quote = quoted
    equals = 0
    i = 0
    while i < len(args):
        if args[i] in _SPACE and not in_quote:
            break
        if equals == 0 and args[i] == "=":
            equals = i
        if args[i] == '"':
            in_quote = not in_quote
        i += 1
    token = list(args[:i])
    value_start = None
    if equals:
        token[equals] = "\0"
        value_start = equals + 1
        if value_start < len(token) and token[value_start] == '"':
            value_start += 1
            if token[i - 1] == '"':
                token[i - 1] = "\0"
    if quoted and i > 0 and token[i - 1] == '"':
        token[i - 1] = "\0"
    text = "".join(token)
    param = text.split("\0", 1)[0]
    value = None if value_start is None else text[value_start:].split("\0", 1)[0]
    rest = args[i + 1:] if i < len(args) else ""
    return param, value, rest.lstrip(_SPACE)


def kernel_params(cmdline: str) -> list[tuple[str, str | None]]:
    """Split like the kernel's parse_args()/next_arg().

    Parameters after a bare "--" go to init, not to kernel handlers.
    Dashes in names are treated as underscores, as parameq() does.
    """
    params: list[tuple[str, str | None]] = []
    rest = cmdline.lstrip(_SPACE)
    while rest:
        name, value, rest = _next_arg(rest)
        if value is None and name == "--":
            break
        params.append((name.replace("-", "_"), value))
    return params


def _options(value: str | None) -> list[str]:
    return [item for item in (value or "").split(",") if item]


def _kstrtobool(value: str | None) -> bool | None:
    """Mirror lib/kstrtox.c kstrtobool(); None for -EINVAL."""
    if not value:
        return None
    first = value[0].lower()
    if first in "1yte":
        return True
    if first in "0nfd":
        return False
    if first == "o" and len(value) > 1:
        return {"n": True, "f": False}.get(value[1].lower())
    return None


def check(cmdline: str) -> list[str]:
    """Return one diagnostic per argument that weakens the IOMMU policy."""
    failures: list[str] = []
    isolated = False
    for name, value in kernel_params(cmdline):
        shown = name if value is None else f"{name}={value}"
        if name == "amd_iommu":
            options = _options(value)
            if any(option.startswith("off") for option in options):
                failures.append(f"{shown}: disables the AMD IOMMU")
            if any(option.startswith(REQUIRED[1]) for option in options):
                isolated = True
        elif name == "iommu":
            for option in _options(value):
                if option.startswith("off"):
                    failures.append(f"{shown}: sets no_iommu")
                elif option.startswith("pt"):
                    failures.append(f"{shown}: requests passthrough DMA")
        elif name == "iommu.passthrough":
            parsed = _kstrtobool(value)
            if parsed is not False:
                failures.append(f"{shown}: requests or may request passthrough DMA")
        elif name == "acpi" and value == "off":
            failures.append(f"{shown}: skips ACPI tables, so the IVRS table and AMD IOMMU "
                            "are not detected")
        elif name == "iommu.strict":
            parsed = _kstrtobool(value)
            if parsed is not True:
                failures.append(f"{shown}: weakens strict DMA invalidation")
    if not isolated:
        failures.append("amd_iommu=force_isolation is absent from the composed command line")
    return failures


def bootconfig_failures(cmdline: str, forced: bool) -> list[str]:
    """Report a bootconfig that a composed loader line cannot account for.

    init/main.c setup_boot_config() loads the initrd (or embedded) bootconfig
    when "bootconfig" precedes "--" or CONFIG_BOOT_CONFIG_FORCE=y, and
    prepends its "kernel." keys to the parsed command line, so they can carry
    amd_iommu=off or passthrough. A captured /proc/cmdline includes them.
    """
    if forced or any(name == "bootconfig" for name, _ in kernel_params(cmdline)):
        return ["bootconfig is applied: its kernel.* keys are not in the composed line; "
                "check a captured /proc/cmdline with --proc-cmdline"]
    return []


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 3 or args[1] not in ("--loader", "--proc-cmdline"):
        print(__doc__, file=sys.stderr)
        return 2
    try:
        builtin, override = builtin_cmdline(Path(args[0]))
        forced = bootconfig_forced(Path(args[0]))
        # Latin-1 keeps one character per byte, as the kernel parses bytes.
        supplied = Path(args[2]).read_text(encoding="latin-1").replace("\0", " ").strip()
    except (OSError, ValueError) as error:
        print(f"invalid command line input: {error}", file=sys.stderr)
        return 2
    if args[1] == "--loader":
        cmdline = compose(builtin, override, supplied)
        failures = check(cmdline) + bootconfig_failures(cmdline, forced)
    else:
        cmdline = supplied
        failures = check(cmdline)
    print(f"composed: {cmdline}")
    for failure in failures:
        print(f"REJECTED {failure}")
    print(f"failures: {len(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
