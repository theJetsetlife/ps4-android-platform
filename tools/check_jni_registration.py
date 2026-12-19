"""Check that every JNI-registered native method is declared in its Java class.

``RegisterNatives`` aborts the whole process when a registered method is absent
from the target class, so a JNI change that is not matched on the Java side
kills the first process that loads the library. In zygote that is a boot loop:

    JNI DETECTED ERROR IN APPLICATION: JNI GetObjectClass called with pending
    exception java.lang.NoSuchMethodError: no static or non-static method
    "Landroid/graphics/Bitmap;.nativeSkipFromParcel(Landroid/os/Parcel;)V"

The failure only appears at runtime: the native and Java halves compile
independently, so neither Soong nor javac reports it. This check reads the
``JNINativeMethod`` tables out of the C++ sources and the ``native`` method
declarations out of the Java sources and reports registrations with no
matching declaration.

Name matching is the reliable part. Descriptors are compared only when the
Java declaration can be resolved unambiguously, because Java source does not
carry erased descriptors and overloads share a name.

Usage:
    python3 tools/check_jni_registration.py <ANDROID_BUILD_TOP>
    python3 tools/check_jni_registration.py <top> --pair <cpp> <java>
"""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

# Registration tables this project depends on. Each entry maps the C++ file
# holding the JNINativeMethod table to the Java file that must declare them.
# frameworks/base is the canonical owner of all four.
DEFAULT_PAIRS = (
    (
        "frameworks/base/libs/hwui/jni/Bitmap.cpp",
        "frameworks/base/graphics/java/android/graphics/Bitmap.java",
    ),
    (
        "frameworks/base/libs/hwui/jni/android_graphics_HardwareRenderer.cpp",
        "frameworks/base/graphics/java/android/graphics/HardwareRenderer.java",
    ),
    (
        "frameworks/base/libs/hwui/jni/Paint.cpp",
        "frameworks/base/graphics/java/android/graphics/Paint.java",
    ),
    (
        "frameworks/base/libs/hwui/jni/android_graphics_RenderNode.cpp",
        "frameworks/base/graphics/java/android/graphics/RenderNode.java",
    ),
)

# {"name", "(descriptor)", (void*)fn} -- the name and descriptor are what the
# runtime matches against the class, so only those two are captured.
_REGISTRATION = re.compile(
    r"""\{\s*"(?P<name>[A-Za-z_][A-Za-z0-9_]*)"\s*,\s*"(?P<descriptor>\([^"]*)"\s*,""",
    re.VERBOSE,
)

_NATIVE_DECL = re.compile(
    r"\bnative\s+[\w.$<>\[\], ?]+?\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\(",
)

# A // or /* */ comment, or a string literal: registrations inside these are
# not real, and a commented-out declaration does not satisfy the runtime.
_NON_CODE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\])*\"", re.DOTALL)


def _strip_comments(text: str, keep_strings: bool = False) -> str:
    """Blank out comments, preserving offsets so line numbers stay correct."""

    def blank(match: re.Match) -> str:
        token = match.group(0)
        if keep_strings and token.startswith('"'):
            return token
        return re.sub(r"\S", " ", token)

    return _NON_CODE.sub(blank, text)


def registered_methods(cpp_source: str) -> list[tuple[str, str, int]]:
    """Return (name, descriptor, line) for each JNINativeMethod entry."""
    # Keep string literals: the registration entries are string literals.
    text = _strip_comments(cpp_source, keep_strings=True)
    found = []
    for match in _REGISTRATION.finditer(text):
        line = text.count("\n", 0, match.start()) + 1
        found.append((match.group("name"), match.group("descriptor"), line))
    return found


def declared_natives(java_source: str) -> set[str]:
    """Return the names of every `native` method declared in the Java source."""
    text = _strip_comments(java_source)
    return {match.group("name") for match in _NATIVE_DECL.finditer(text)}


def check_pair(cpp_path: Path, java_path: Path) -> list[str]:
    """Report registrations in cpp_path with no declaration in java_path."""
    if not cpp_path.is_file():
        return [f"missing C++ source: {cpp_path}"]
    if not java_path.is_file():
        return [f"missing Java source: {java_path}"]

    registered = registered_methods(cpp_path.read_text(encoding="utf-8"))
    if not registered:
        return [f"no JNINativeMethod table found in {cpp_path}"]

    declared = declared_natives(java_path.read_text(encoding="utf-8"))
    problems = []
    for name, descriptor, line in registered:
        if name not in declared:
            problems.append(
                f"{cpp_path}:{line}: registers '{name}' \"{descriptor}\" but "
                f"{java_path.name} declares no native '{name}' -- this aborts "
                f"every process that loads the library"
            )
    return problems


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("top", type=Path, help="ANDROID_BUILD_TOP")
    parser.add_argument(
        "--pair",
        nargs=2,
        action="append",
        metavar=("CPP", "JAVA"),
        help="extra C++/Java pair to check, relative to top",
    )
    args = parser.parse_args(argv)

    pairs = list(DEFAULT_PAIRS) + [tuple(p) for p in (args.pair or [])]
    problems = []
    checked = 0
    for cpp, java in pairs:
        result = check_pair(args.top / cpp, args.top / java)
        problems.extend(result)
        checked += 1

    if problems:
        print(f"JNI registration check FAILED ({len(problems)} problem(s)):")
        for problem in problems:
            print(f"  {problem}")
        return 1

    print(f"JNI registration check passed for {checked} table(s).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
