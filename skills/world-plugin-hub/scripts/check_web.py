"""Preflight a packaged WPH 0.3.1 web root. No writes, browser or external packages."""
import argparse
import ctypes
from html.parser import HTMLParser
import os
from pathlib import Path
import posixpath
import re
import stat
import sys
from urllib.parse import unquote, urlsplit

TYPES = set("html css js mjs json png webp jpg jpeg gif svg ico woff woff2 ttf".split())
MIB = 1024 * 1024


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def inspect(path):
    info = path.lstat()
    require(not stat.S_ISLNK(info.st_mode) and not (
        getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
    ), f"link or reparse point: {path}")
    return info


def snapshot(root):
    require(root.is_absolute() and root.parent != root and ".." not in root.parts,
            "provide an absolute directory below a local drive root, without '..'")
    if os.name == "nt":
        require(re.fullmatch(r"[A-Za-z]:", root.drive) and
                ctypes.windll.kernel32.GetDriveTypeW(ctypes.c_wchar_p(root.anchor)) == 3,
                "root must be on a local fixed drive")
    require(len(str(root).encode("utf-16-le")) <= 4096, "root exceeds 2048 UTF-16 units")
    for folder in [*reversed(root.parents), root]:
        require(stat.S_ISDIR(inspect(folder).st_mode), f"not a directory: {folder}")
    files = {}
    count = total = 0
    folders = [(root, 0)]
    while folders:
        folder, depth = folders.pop()
        for path in folder.iterdir():
            count += 1
            require(count <= 512 and depth <= 12, f"too many entries or too deep: {path}")
            info = inspect(path)
            if stat.S_ISDIR(info.st_mode):
                folders.append((path, depth + 1))
                continue
            key = path.relative_to(root).as_posix()
            if path.suffix[1:].lower() not in TYPES:
                print(f"SKIP unsupported file: {key}")
                continue
            require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1, f"not a single regular file: {key}")
            require(re.fullmatch(r"[A-Za-z0-9_./@-]{1,512}", key), f"invalid relative path: {key}")
            total += info.st_size
            require(info.st_size <= 8 * MIB and total <= 32 * MIB, f"size limit exceeded: {key}")
            files[key] = info.st_size
    require(files.get("index.html", 0) > 0, "missing or empty index.html (case sensitive)")
    return files


class Entry(HTMLParser):
    """Check common literal references. Does not evaluate JS, CSS or dynamic imports."""
    def __init__(self, files):
        super().__init__()
        self.files = files

    def handle_starttag(self, tag, attrs):
        attr = dict(attrs)
        require(tag not in ("base", "iframe"), f"blocked tag: {tag}")
        require(not any(k.startswith("on") and v for k, v in attrs), f"inline handler on {tag}")
        if tag == "script":
            kind = (attr.get("type") or "").lower().strip()
            if kind in ("application/json", "application/ld+json"):
                return
            url = attr.get("src")
            require(url, "inline script blocked, use a local src")
        elif tag == "link" and "stylesheet" in (attr.get("rel") or "").lower().split():
            url = attr.get("href")
        elif tag == "img" and attr.get("src"):
            url = attr["src"]
            if url.lower().startswith("data:"):
                return
        else:
            return
        require(url, f"empty URL in {tag}")
        parts = urlsplit(url)
        require(not parts.scheme and not parts.netloc and not url.startswith("//"), f"external asset: {url}")
        key = posixpath.normpath("/" + unquote(parts.path)).lstrip("/")
        require(key in self.files, f"missing or case-mismatched asset: {url}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    try:
        files = snapshot(args.root)
        entry = Entry(files)
        entry.feed((args.root / "index.html").read_text(encoding="utf-8-sig"))
        entry.close()
    except (OSError, ValueError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    print(f"PASS: {len(files)} served files, {sum(files.values())} bytes; tree and direct HTML references only")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
