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
    (
        "frameworks/base/libs/hwui/jni/ImageDecoder.cpp",
        "frameworks/base/graphics/java/android/graphics/ImageDecoder.java",
    ),
    (
        "frameworks/base/libs/hwui/jni/BitmapFactory.cpp",
        "frameworks/base/graphics/java/android/graphics/BitmapFactory.java",
    ),
)

# GetMethodIDOrDie(env, <class var>, "name", "(descriptor)") and the static and
# field variants. A lookup that misses aborts in the same place a registration
# does, so the constructor arity matters as much as the method name.
_ID_LOOKUP = re.compile(
    r"\bGet(?P<kind>Static)?(?P<member>Method|Field)IDOrDie\s*\(\s*env\s*,\s*"
    r"(?P<klass>[A-Za-z_][A-Za-z0-9_.]*)\s*,\s*\"(?P<name>[^\"]+)\"\s*,\s*"
    r"\s*\"(?P<descriptor>[^\"]+)\"",
    re.DOTALL,
)

# <var> = ... FindClassOrDie(env, "java/lang/Thing")
_FIND_CLASS = re.compile(
    r"(?P<var>[A-Za-z_][A-Za-z0-9_.]*)\s*=\s*[^;]*?FindClassOrDie\s*\(\s*env\s*,\s*"
    r"\"(?P<klass>[^\"]+)\"",
    re.DOTALL,
)

# A method declaration: a return type, the name, then the parameter list. The
# required space between type and name keeps call sites out, since `obj.name(`
# and `return name(` have no type token of their own.
_JAVA_METHOD = re.compile(
    r"(?:^|[\s;{}])(?!return\b|new\b|throw\b|else\b|case\b|if\b|while\b|for\b|switch\b|catch\b)"
    # One bounded return type: a name, optional generics with no nesting, and
    # any array brackets. Bounded on purpose -- an open-ended character class
    # here backtracks for seconds on a large source file.
    r"[\w.$?]+(?:\s*<[^<>]*>)?(?:\s*\[\s*\])*"
    r"\s+(?P<name>[A-Za-z_][A-Za-z0-9_$]*)\s*"
    r"\((?P<params>[^)]*)\)\s*(?:throws[\w.$,\s]*)?[{;]")
_JAVA_CTOR = re.compile(
    r"(?:^|[\s;{}])(?P<name>[A-Z][A-Za-z0-9_$]*)\s*\((?P<params>[^)]*)\)\s*(?:throws[^{;]*)?\{",
)

# {"name", "(descriptor)", (void*)fn} -- the name and descriptor are what the
# runtime matches against the class, so only those two are captured.
_REGISTRATION = re.compile(
    r"""\{\s*"(?P<name>[A-Za-z_][A-Za-z0-9_]*)"\s*,\s*"(?P<descriptor>\([^"]*)"\s*,""",
    re.VERBOSE,
)

_NATIVE_DECL = re.compile(
    # Modifiers and annotations may follow `native` in any order
    # (`native final @NonNull PlaybackParams name(`), and the return type may
    # carry annotations of its own. All are part of a declaration the runtime
    # still has to match.
    r"\bnative\s+(?:(?:final|static|synchronized|strictfp|public|private|protected)\s+"
    r"|@[\w.]+(?:\([^)]*\))?\s+)*"
    r"[\w.$<>\[\], ?]+?\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\(",
)

# A // or /* */ comment, a string literal, or a character literal: registrations
# inside these are not real, and a commented-out declaration does not satisfy the
# runtime. Character literals must be recognised even though nothing is read out
# of them: a source holding '"' would otherwise open a string that swallows the
# rest of the file, hiding every declaration after it.
_NON_CODE = re.compile(
    r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'",
    re.DOTALL,
)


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


def declared_native_arities(java_source: str) -> dict[str, set[int]]:
    """Map each declared native method to the parameter counts it declares.

    A registration whose name matches but whose signature does not is not a
    match at all: the runtime reports NoSuchMethodError for the descriptor it
    was given, which aborts registration exactly like a missing method.
    """
    text = _strip_comments(java_source)
    arities: dict[str, set[int]] = {}
    for match in _NATIVE_DECL.finditer(text):
        start = match.end() - 1  # at the '('
        depth = 0
        end = None
        for index in range(start, len(text)):
            if text[index] == "(":
                depth += 1
            elif text[index] == ")":
                depth -= 1
                if depth == 0:
                    end = index
                    break
        if end is None:
            continue
        params = text[start + 1:end].strip()
        if not params:
            count = 0
        else:
            count = 1
            depth = 0
            for char in params:
                if char in "<(":
                    depth += 1
                elif char in ">)":
                    depth -= 1
                elif char == "," and depth == 0:
                    count += 1
        arities.setdefault(match.group("name"), set()).add(count)
    return arities


def declared_natives(java_source: str) -> set[str]:
    """Return the names of every `native` method declared in the Java source."""
    text = _strip_comments(java_source)
    return {match.group("name") for match in _NATIVE_DECL.finditer(text)}


def descriptor_arity(descriptor: str) -> int | None:
    """Count the parameters in a JNI method descriptor, or None if malformed."""
    if not descriptor.startswith("("):
        return None
    params = descriptor[1:].split(")")[0]
    count = 0
    index = 0
    while index < len(params):
        while index < len(params) and params[index] == "[":
            index += 1
        if index >= len(params):
            return None
        if params[index] == "L":
            end = params.find(";", index)
            if end == -1:
                return None
            index = end + 1
        elif params[index] in "ZBCSIJFD":
            index += 1
        else:
            return None
        count += 1
    return count


def java_constructor_arities(java_source: str, class_name: str) -> set[int]:
    """Return the parameter counts of every declared constructor."""
    text = _strip_comments(java_source)
    arities = set()
    for match in _JAVA_CTOR.finditer(text):
        if match.group("name") != class_name:
            continue
        params = match.group("params").strip()
        if not params:
            arities.add(0)
            continue
        depth = 0
        count = 1
        for char in params:
            if char in "<(":
                depth += 1
            elif char in ">)":
                depth -= 1
            elif char == "," and depth == 0:
                count += 1
        arities.add(count)
    return arities


def java_member_names(java_source: str) -> set[str]:
    """Every identifier the Java source declares as a method or field."""
    text = _strip_comments(java_source)
    names = set(re.findall(r"\b([A-Za-z_][A-Za-z0-9_$]*)\s*\(", text))
    names |= set(re.findall(r"\b([A-Za-z_][A-Za-z0-9_$]*)\s*(?:=[^=]|;)", text))
    return names


def java_method_arities(java_source: str, method_name: str) -> set[int]:
    """Return the parameter counts of every declaration of one method name."""
    text = _strip_comments(java_source)
    arities = set()
    for match in _JAVA_METHOD.finditer(text):
        if match.group("name") != method_name:
            continue
        params = match.group("params").strip()
        if not params:
            arities.add(0)
            continue
        depth = 0
        count = 1
        for char in params:
            if char in "<(":
                depth += 1
            elif char in ">)":
                depth -= 1
            elif char == "," and depth == 0:
                count += 1
        arities.add(count)
    return arities


def check_id_lookups(cpp_source: str, java_source: str, java_class: str,
                     cpp_name: str, java_name: str) -> list[str]:
    """Report GetMethodID/GetFieldID lookups the Java class cannot satisfy."""
    text = _strip_comments(cpp_source, keep_strings=True)
    # A variable reused for more than one class (`clazz` reassigned from
    # Surface to Rect) cannot be attributed to either without following control
    # flow, so it is left alone rather than reported against the wrong class.
    assignments: dict[str, set[str]] = {}
    for match in _FIND_CLASS.finditer(text):
        assignments.setdefault(match.group("var").strip(), set()).add(
            match.group("klass")
        )
    # A nested class such as RenderNode$PositionUpdateListener is declared in
    # the outer class's file, so its lookups are checkable against the same
    # source and must not be skipped.
    def _in_file(klass: str) -> bool:
        return klass == java_class or klass.startswith(java_class + "$")

    own_vars = {
        var
        for var, classes in assignments.items()
        if classes and all(_in_file(klass) for klass in classes)
    }
    if not own_vars:
        return []

    # Each variable's own class decides which constructor to compare against:
    # a lookup through ImageDecoder$DecodeException names that nested class's
    # constructor, not the outer class's.
    var_class = {
        var: next(iter(classes))
        for var, classes in assignments.items()
        if var in own_vars and len(classes) == 1
    }
    members = java_member_names(java_source)
    problems = []
    for match in _ID_LOOKUP.finditer(text):
        if match.group("klass").strip() not in own_vars:
            continue
        line = text.count("\n", 0, match.start()) + 1
        name = match.group("name")
        descriptor = match.group("descriptor")
        if name == "<init>":
            klass = var_class.get(match.group("klass").strip(), java_class)
            simple = klass.rsplit("/", 1)[-1].split("$")[-1]
            arities = java_constructor_arities(java_source, simple)
            wanted = descriptor_arity(descriptor)
            if wanted is not None and arities and wanted not in arities:
                problems.append(
                    f"{cpp_name}:{line}: looks up a {simple} constructor taking "
                    f"{wanted} argument(s) \"{descriptor}\" but {java_name} "
                    f"declares only {sorted(arities)} -- this aborts every "
                    f"process that loads the library"
                )
        elif name not in members:
            problems.append(
                f"{cpp_name}:{line}: looks up '{name}' \"{descriptor}\" but "
                f"{java_name} declares no such member -- this aborts every "
                f"process that loads the library"
            )
        else:
            wanted = descriptor_arity(descriptor)
            declared = java_method_arities(java_source, name)
            if wanted is not None and declared and wanted not in declared:
                problems.append(
                    f"{cpp_name}:{line}: looks up '{name}' taking {wanted} "
                    f"argument(s) \"{descriptor}\" but {java_name} declares it "
                    f"with {sorted(declared)} -- this aborts every process that "
                    f"loads the library"
                )
    return problems


_TABLE_DEF = re.compile(
    r"JNINativeMethod\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\[\s*[^\]]*\]\s*=\s*\{",
)
_REGISTER_CALL = re.compile(
    r"RegisterMethodsOrDie\s*\(\s*env\s*,\s*(?:\"(?P<lit>[^\"]+)\"|"
    r"(?P<const>[A-Za-z_][A-Za-z0-9_:]*))\s*,\s*(?P<table>[A-Za-z_][A-Za-z0-9_]*)",
)


def _balanced_block(text: str, open_index: int) -> str:
    """The text between the brace at open_index and its match."""
    depth = 0
    for index in range(open_index, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return text[open_index : index + 1]
    return text[open_index:]


def tables(cpp_source: str) -> dict[str, list[tuple[str, str, int]]]:
    """Map each JNINativeMethod array's name to the methods it registers.

    A file often holds one table per class -- ColorFilter.cpp has six -- so the
    methods have to be read per array. Comparing a whole file's registrations
    against one class reports every other class's methods as missing.
    """
    text = _strip_comments(cpp_source, keep_strings=True)
    out: dict[str, list[tuple[str, str, int]]] = {}
    for match in _TABLE_DEF.finditer(text):
        start = text.index("{", match.end() - 1)
        block = _balanced_block(text, start)
        line_offset = text.count("\n", 0, start)
        entries = []
        for entry in _REGISTRATION.finditer(block):
            line = line_offset + block.count("\n", 0, entry.start()) + 1
            entries.append((entry.group("name"), entry.group("descriptor"), line))
        out[match.group("name")] = entries
    return out


def registrations(cpp_source: str) -> list[tuple[str, str]]:
    """Each RegisterMethodsOrDie call as (java class, table name)."""
    text = _strip_comments(cpp_source, keep_strings=True)
    out = []
    for match in _REGISTER_CALL.finditer(text):
        klass = match.group("lit")
        if not klass:
            name = match.group("const").rsplit("::", 1)[-1]
            found = re.search(
                r"\b" + re.escape(name) + r"\s*(?:\[[^\]]*\])?\s*=\s*\"(?P<value>[^\"]+)\"",
                text,
            )
            if not found:
                continue
            klass = found.group("value")
        out.append((klass, match.group("table")))
    return out


def check_pair(cpp_path: Path, java_path: Path) -> list[str]:
    """Report registrations in cpp_path with no declaration in java_path."""
    if not cpp_path.is_file():
        return [f"missing C++ source: {cpp_path}"]
    if not java_path.is_file():
        return [f"missing Java source: {java_path}"]

    registered = registered_methods(cpp_path.read_text(encoding="utf-8"))
    if not registered:
        return [f"no JNINativeMethod table found in {cpp_path}"]

    java_source = java_path.read_text(encoding="utf-8")
    declared = declared_natives(java_source)
    arities = declared_native_arities(java_source)
    problems = []
    for name, descriptor, line in registered:
        if name not in declared:
            problems.append(
                f"{cpp_path}:{line}: registers '{name}' \"{descriptor}\" but "
                f"{java_path.name} declares no native '{name}' -- this aborts "
                f"every process that loads the library"
            )
            continue
        wanted = descriptor_arity(descriptor)
        declared_counts = arities.get(name, set())
        if wanted is not None and declared_counts and wanted not in declared_counts:
            problems.append(
                f"{cpp_path}:{line}: registers '{name}' \"{descriptor}\" taking "
                f"{wanted} argument(s) but {java_path.name} declares it with "
                f"{sorted(declared_counts)} -- the runtime matches on the whole "
                f"signature, so this aborts every process that loads the library"
            )

    # The reverse direction does not abort at registration: it throws
    # UnsatisfiedLinkError the first time something calls the method, which can
    # be long after boot.
    registered_names = {name for name, _, _ in registered}
    for name in sorted(declared - registered_names):
        problems.append(
            f"{java_path}: declares native '{name}' but {cpp_path.name} "
            f"registers no such method -- this throws UnsatisfiedLinkError when "
            f"it is called"
        )

    cpp_source = cpp_path.read_text(encoding="utf-8")
    java_class = _java_class_of(cpp_source, java_path)
    if java_class:
        problems.extend(
            check_id_lookups(cpp_source, java_source, java_class,
                             str(cpp_path), java_path.name)
        )
    return problems


def _java_class_of(cpp_source: str, java_path: Path) -> str | None:
    """The JNI class name this file registers against, e.g. android/graphics/Bitmap."""
    text = _strip_comments(cpp_source, keep_strings=True)
    stem = java_path.stem
    candidates = []
    for match in re.finditer(
        r"RegisterMethodsOrDie\s*\(\s*env\s*,\s*(?:\"(?P<literal>[^\"]+)\"|"
        r"(?P<name>[A-Za-z_][A-Za-z0-9_:]*))",
        text,
    ):
        literal = match.group("literal")
        if literal:
            candidates.append(literal)
            continue
        # Most tables pass a constant rather than a literal
        # (`RegisterMethodsOrDie(env, kClassPathName, ...)`); resolve it from
        # its definition, or the file's lookups go unchecked.
        name = match.group("name").rsplit("::", 1)[-1]
        for define in re.finditer(
            r"\b" + re.escape(name) + r"\s*(?:\[[^\]]*\])?\s*=\s*\"(?P<value>[^\"]+)\"",
            text,
        ):
            candidates.append(define.group("value"))
    for candidate in candidates:
        if candidate.rsplit("/", 1)[-1] == stem:
            return candidate
    return None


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
