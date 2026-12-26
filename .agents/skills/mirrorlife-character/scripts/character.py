"""Read-only character asset checks. Python 3.10+, standard library only.

Use a stable, local folder. No extraction, downloads, project discovery, or
file names in reports. A deep scan additionally fingerprints file contents.
"""
import argparse
from collections import defaultdict
from contextlib import contextmanager
import hashlib
import json
import math
import os
from pathlib import Path
import re
import stat
import struct
import sys
import zipfile

TYPES = {
    "project": ".humanoit .blend .usd .usda .usdc .usdz",
    "mesh": ".glb .gltf .fbx .obj .vrm .ply",
    "groom": ".abc",
    "texture": ".png .jpg .jpeg .tga .webp .exr .hdr .tif .tiff .dds",
    "unreal": ".umap .uasset",
}
KIND = {ext: k for k, extensions in TYPES.items() for ext in extensions.split()}
MAX_JSON = 8 * 1024 * 1024
MAX_MEMBERS = 8192
MAX_DIRECTORY = 8 * 1024 * 1024
MAX_LEAVES = 100_000


class Invalid(ValueError):
    """Only fixed public error codes may be passed here."""


def check_part(name):
    if (not name or name in (".", "..") or any(c in name for c in "\\:/\0")
            or name.endswith((" ", ".")) or any(ord(c) < 32 for c in name)
            or re.fullmatch(r"(?i:con|prn|aux|nul|conin\$|conout\$|(?:com|lpt)[1-9¹²³])", name.split(".")[0].strip())):
        raise Invalid("unsafe_path")


def checked(path):
    info = path.lstat()
    attrs = getattr(info, "st_file_attributes", 0)
    if stat.S_ISLNK(info.st_mode) or attrs & 0x400:  # FILE_ATTRIBUTE_REPARSE_POINT
        raise Invalid("link_or_reparse_point")
    if stat.S_ISREG(info.st_mode):
        if info.st_nlink != 1:
            raise Invalid("linked_file")
    elif not stat.S_ISDIR(info.st_mode):
        raise Invalid("unsupported_file_type")
    return info


def local(raw, directory=False):
    # Inspect the spelling before resolution. resolve() would follow links.
    p = Path(raw)
    if (not os.fspath(raw) or os.fspath(raw).startswith(("//", "\\\\"))
            or (p.anchor and not p.is_absolute())):
        raise Invalid("unsafe_path")
    path = p if p.is_absolute() else Path.cwd() / p
    if path.anchor.startswith(("//", "\\\\")):
        raise Invalid("unsafe_path")
    node = Path(path.anchor)
    for part in path.parts[1:]:
        check_part(part)
        node /= part
        info = checked(node)
        if node != path and not stat.S_ISDIR(info.st_mode):
            raise Invalid("unsafe_path")
    if stat.S_ISDIR(checked(path).st_mode) != directory:
        raise Invalid("expected_folder" if directory else "expected_file")
    return path


@contextmanager
def open_local(path):
    path = local(path)
    before = checked(path)
    flags = os.O_RDONLY | getattr(os, "O_BINARY", 0) | getattr(os, "O_NOFOLLOW", 0)
    with os.fdopen(os.open(path, flags), "rb") as src:
        info = os.fstat(src.fileno())
        if not os.path.samestat(before, info) or info.st_nlink != 1:
            raise Invalid("file_changed")
        yield src
        end = os.fstat(src.fileno())
        if (info.st_size, info.st_mtime_ns) != (end.st_size, end.st_mtime_ns):
            raise Invalid("file_changed")


def scan(folder, deep=False):
    pending = [local(folder, directory=True)]
    report = {}
    fingerprints = defaultdict(list)
    while pending:
        current = local(pending.pop(), directory=True)
        for path in current.iterdir():
            check_part(path.name)
            info = checked(path)
            if stat.S_ISDIR(info.st_mode):
                pending.append(path)
                continue
            kind = KIND.get(path.suffix.lower())
            if kind is None:
                continue
            row = report.setdefault(kind, {"count": 0, "bytes": 0})
            row["count"] += 1
            row["bytes"] += info.st_size
            if deep:
                h = hashlib.sha256()
                with open_local(path) as src:
                    for chunk in iter(lambda: src.read(1024 * 1024), b""):
                        h.update(chunk)
                fingerprints[kind].append(h.digest())
    for kind, hashes in fingerprints.items():
        # Content multiset, including duplicates, independent of private names.
        report[kind]["content_set_sha256"] = hashlib.sha256(b"".join(sorted(hashes))).hexdigest()
    return {"by_type": report, "files": sum(v["count"] for v in report.values())}


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise Invalid("duplicate_key")
        result[key] = value
    return result


def document(src):
    data = src.read(MAX_JSON + 1)
    if len(data) > MAX_JSON:
        raise Invalid("json_too_large")
    result = json.loads(data.decode("utf-8-sig"), object_pairs_hook=unique)
    if not isinstance(result, dict):
        raise Invalid("expected_json_object")
    return result


def check_directory(src):
    # Bound the central directory before ZipFile builds a list of archive entries.
    # Single-disk ZIP only. ZIP64 and prefixed/concatenated archives are out of scope.
    end = src.seek(0, os.SEEK_END)
    start = max(0, end - 65557)
    src.seek(start)
    tail = src.read(65557)
    i = tail.rfind(b"PK\x05\x06")
    if i < 0 or i + 22 > len(tail):
        raise Invalid("invalid_archive")
    disk, disk0, count, total, size, offset, comment = struct.unpack_from("<4H2IH", tail, i + 4)
    if (disk or disk0 or count != total or total > MAX_MEMBERS or size > MAX_DIRECTORY
            or i + 22 + comment != len(tail) or size + offset != start + i
            or tail[max(0, i - 20):i - 16] == b"PK\x06\x07"):
        raise Invalid("unsupported_archive")
    src.seek(0)


def project(src):
    check_directory(src)
    with zipfile.ZipFile(src) as z:
        if len(z.infolist()) > MAX_MEMBERS:
            raise Invalid("too_many_members")
        names = set()
        for member in z.infolist():
            name = member.orig_filename
            parts = name.removesuffix("/").split("/")
            for part in parts:
                check_part(part)
            key = "/".join(parts).casefold()
            kind = stat.S_IFMT(member.external_attr >> 16)
            if (name != member.filename or key in names or member.flag_bits & 1
                    or kind not in (0, stat.S_IFREG, stat.S_IFDIR)
                    or member.external_attr & 0x400):
                raise Invalid("unsafe_archive_member")
            names.add(key)
        if "project.json" not in z.namelist():
            raise Invalid("missing_project_json")

        def read(key):
            entry = z.getinfo(key)
            if entry.file_size > MAX_JSON or entry.compress_size > MAX_JSON + 65536:
                raise Invalid("json_too_large")
            if entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
                raise Invalid("unsupported_compression")
            with z.open(entry) as f:
                return document(f)

        data = read("project.json")
        if "wardrobe.json" in z.namelist():
            data["wardrobe"] = read("wardrobe.json")
        return data


SECTIONS = {
    "appearance": {"skin", "eyes", "face", "head", "hair", "groom", "detail"},
    "body": {"body", "proportions", "morphs", "pose"},
    "wardrobe": {"wardrobe", "clothes", "outfit"},
}
GROUP = {k: section for section, fields in SECTIONS.items() for k in fields}


def native(path):
    with open_local(path) as src:
        data = document(src) if Path(path).suffix.lower() == ".json" else project(src)
    # Keys remain internal, including user-defined names and extension fields.
    fields = {}

    def visit(section, key, obj):
        if len(key) > 96:
            raise Invalid("structure_too_deep")
        if isinstance(obj, dict) and obj:
            for k, v in obj.items():
                visit(section, key + (k,), v)
        elif isinstance(obj, list) and obj:
            for i, v in enumerate(obj):
                visit(section, key + (i,), v)
        else:
            if isinstance(obj, float) and not math.isfinite(obj):
                raise Invalid("invalid_number")
            if len(fields) >= MAX_LEAVES:
                raise Invalid("too_many_fields")
            fields[(section, key)] = (type(obj), obj)

    for name, value in data.items():
        visit(GROUP.get(name, "other"), (name,), value)
    return fields


def summarize(fields):
    report = defaultdict(int)
    for section, key in fields:
        report[section] += 1
    return {"leaves": len(fields), "by_section": report}


def diff(a, b):
    report = {}
    for key in a.keys() | b.keys():
        if key in a and key in b and a[key] == b[key]:
            continue
        change = "added" if key not in a else "removed" if key not in b else "changed"
        counts = report.setdefault(key[0], {"added": 0, "removed": 0, "changed": 0})
        counts[change] += 1
    return {"equal": not report, "by_section": report}


class Parser(argparse.ArgumentParser):
    def error(self, message):
        raise Invalid("invalid_arguments")


def main():
    parser = Parser(prog="character.py", description=__doc__, allow_abbrev=False)
    commands = parser.add_subparsers(dest="action", required=True)
    inventory = commands.add_parser("scan", help="Count supported assets recursively.", allow_abbrev=False)
    inventory.add_argument("folder")
    inventory.add_argument("--deep", action="store_true", help="Hash the contents of each asset class.")
    inspect = commands.add_parser("native", help="Count JSON leaves in a Humanoit ZIP or a JSON object.")
    inspect.add_argument("file")
    compare = commands.add_parser("diff", help="Count structural and value changes, without exposing values.")
    compare.add_argument("a")
    compare.add_argument("b")
    args = parser.parse_args()
    if args.action == "scan":
        return scan(args.folder, args.deep)
    if args.action == "native":
        return summarize(native(args.file))
    return diff(native(args.a), native(args.b))


if __name__ == "__main__":
    try:
        print(json.dumps(main(), sort_keys=True))
    except Invalid as exc:
        print(json.dumps({"error": str(exc)}), file=sys.stderr)
        sys.exit(2)
    except (Exception, KeyboardInterrupt):
        print('{"error": "unreadable_or_invalid_input"}', file=sys.stderr)
        sys.exit(2)
