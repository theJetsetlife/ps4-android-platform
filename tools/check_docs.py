"""Check local links and footnotes in tracked and non-ignored untracked Markdown."""
from pathlib import Path
import re
import subprocess
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]


def slug(title):
    plain = re.sub(r"\[([^]]+)\]\([^)]+\)", r"\1", title)
    return re.sub(r"[^\w -]", "", plain.strip().lower()).replace(" ", "-")


def main():
    files = set(subprocess.check_output(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard"],
        cwd=ROOT,
        text=True,
    ).splitlines())
    pages = {}
    anchors = {}
    errors = []
    links = 0
    for name in sorted(files):
        if not name.endswith(".md"):
            continue
        body = (ROOT / name).read_text()
        body = re.sub(r"(?ms)^ *```[^\n]*\n.*?^ *``` *$", "", body)
        pages[name] = body
        anchors[name] = set()
        for heading in re.findall(r"(?m)^#{1,6} +(.+)$", body):
            base = candidate = slug(heading)
            i = 0
            while candidate in anchors[name]:
                i += 1
                candidate = f"{base}-{i}"
            anchors[name].add(candidate)
        defs = re.findall(r"(?m)^\[\^([\w-]+)\]:", body)
        refs = re.findall(r"\[\^([\w-]+)\](?!:)", body)
        if set(defs) != set(refs) or len(set(defs)) != len(defs):
            errors.append(f"{name}: unmatched or duplicate footnotes")
    for name, body in pages.items():
        for raw in re.findall(r"\]\(([^\s)]+)\)", body):
            url = urlsplit(raw)
            if url.scheme or url.netloc:
                continue
            links += 1
            target = (ROOT / name).parent / unquote(url.path) if url.path else ROOT / name
            target = target.resolve()
            if not target.is_relative_to(ROOT):
                errors.append(f"{name}: outside checkout {raw}")
                continue
            dest = str(target.relative_to(ROOT))
            if dest not in files and not any(f.startswith(dest + "/") for f in files):
                errors.append(f"{name}: missing {raw}")
            if url.fragment and unquote(url.fragment) not in anchors.get(dest, set()):
                errors.append(f"{name}: missing anchor {raw}")
    if errors:
        raise SystemExit("\n".join(errors))
    print(f"Checked {len(pages)} Markdown files, {links} local links and named footnotes")


if __name__ == "__main__":
    main()
