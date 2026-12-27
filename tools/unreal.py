"""Install or verify MirrorLife Unreal project assets. Python 3.10+, standard library."""
from __future__ import annotations

import argparse
import hashlib
from http.client import HTTPException
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import zipfile
import zlib

INDEX = Path(__file__).resolve().with_name("unreal-assets.json")
OUTPUT = INDEX.parent.parent / "Unreal"
AUTHOR_INDEX = INDEX.with_name("authoring-assets.json")
AUTHOR_FILES = {"Authoring/" + name for name in (
    "README.md", "contact.bin", "geometry.bin", "layout.json", "materials.json",
    "mesh-index.json", "read_mesh.py", "texture-index.json",
)}
READER_SHA256 = "1b0b25686bf5426b64253378cc21383565179eab66e97e0c4e5295326996032d"
CHUNK = 1024 * 1024
RESERVED = re.compile(r"(?i)(?:CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(?:COM|LPT)[1-9¹²³])")
ASSETS = {".uasset", ".umap", ".ubulk", ".uexp", ".bin", ".json", ".txt", ".png", ".wav", ".rlv"}
NOTICES = {"", ".md", ".txt", ".json", ".html", ".license"}


class AssetError(ValueError):
    """Public diagnostics may include validated index names, never local paths."""


class TransferError(OSError):
    """Transfer diagnostics without URLs, response text or OS errors."""


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.exit(2, "unreal.py: Invalid arguments. Run with --help for usage.\n")


def label(name: str) -> str:
    return name if re.fullmatch(r"[A-Za-z0-9_./-]+", name) else "(asset)"


def check_record(item: dict) -> str:
    """Require portable relative paths, byte counts and exact SHA-256 digests."""
    name = item["path"]
    if (not isinstance(name, str) or re.search(r'[\\:*?"<>|\x00-\x1f]', name)
            or any(not p or p.endswith((" ", ".")) or RESERVED.fullmatch(p.split(".")[0].rstrip())
                   for p in name.split("/"))
            or type(item["bytes"]) is not int or item["bytes"] < 0
            or not re.fullmatch(r"[0-9a-f]{64}", item["sha256"])):
        raise AssetError("Invalid asset record")
    return name


def select(index: dict, requested: list[str], *, authoring: bool = False) -> list[dict]:
    if (index["schema"] != 1 or not re.fullmatch(r"\d+\.\d+", index["engine"])
            or not re.fullmatch(r"[0-9a-f]{40}", index["revision"])
            or not re.fullmatch(r"\w[\w-]*/\w[\w.-]*", index["dataset"], re.ASCII)
            or not isinstance(index["packages"], list) or not index["packages"]):
        raise AssetError("Invalid project asset index")
    ids, archives, files = set(), set(), set()
    for pack in index["packages"]:
        key = pack["id"]
        archive = check_record(pack)
        basename = PurePosixPath(archive).name.casefold()
        if (not re.fullmatch(r"[a-z0-9][a-z0-9_-]*", key) or key in ids
                or not re.fullmatch(r"unreal/v\d+\.\d+\.\d+/[\w.-]+\.zip", archive, re.ASCII)
                or basename in archives or not pack["bytes"]
                or not isinstance(pack["files"], list) or not pack["files"]):
            raise AssetError("Invalid or duplicate package")
        if authoring != (key == "authoring"):
            raise AssetError("The optional source archive requires --authoring and its bundled index.")
        ids.add(key)
        archives.add(basename)
        for item in pack["files"]:
            name = check_record(item)
            suffix = PurePosixPath(name).suffix.lower()
            allowed = ((not authoring and name.startswith("Content/") and suffix in ASSETS)
                       or (name.startswith(f"ThirdParty/{key}/") and suffix in NOTICES)
                       or (authoring and name in AUTHOR_FILES))
            if name == "Authoring/read_mesh.py" and item["sha256"] != READER_SHA256:
                raise AssetError("Unexpected mesh reader version")
            if not allowed or name.casefold() in files:
                raise AssetError("Invalid or duplicate asset path")
            files.add(name.casefold())
    if set(requested) - ids:
        raise AssetError("Unknown pack. Run with --list to see available IDs.")
    return [p for p in index["packages"] if not requested or p["id"] in requested]


def local_path(root: Path, name: str) -> Path:
    """Reject existing links, junctions and other redirects under the output root."""
    path = root
    for part in ("", *name.split("/")):
        path /= part
        try:
            info = path.lstat()
        except FileNotFoundError:
            continue
        if (stat.S_ISLNK(info.st_mode)
                or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
            raise AssetError("Refusing to follow a link. Check the output and archive folders.")
    return path


def matches(path: Path, item: dict) -> bool:
    if not path.is_file() or path.stat().st_size != item["bytes"]:
        return False
    digest = hashlib.sha256()
    with path.open("rb") as src:
        for block in iter(lambda: src.read(CHUNK), b""):
            digest.update(block)
    return digest.hexdigest() == item["sha256"]


def missing(root: Path, pack: dict) -> list[dict]:
    result = []
    for item in pack["files"]:
        path = local_path(root, item["path"])
        if not path.exists():
            result.append(item)
        elif not matches(path, item):
            raise AssetError(f"Local file differs at {label(item['path'])}. Keep your edits and use a new --out folder.")
    return result


def receive(url: str, partial: Path, total: int) -> None:
    offset = partial.stat().st_size if partial.exists() else 0
    headers = {"Accept-Encoding": "identity", "User-Agent": "MirrorLife-Unreal/1"}
    if offset:
        headers["Range"] = f"bytes={offset}-{total - 1}"
    with urlopen(Request(url, headers=headers), timeout=90) as response:
        if response.status == 206:
            # Some CDNs cap each response. Accept only contiguous, bounded spans.
            interval = response.headers.get("Content-Range", "")
            match = re.fullmatch(rf"bytes {offset}-(\d+)/{total}", interval)
            if not match or not offset <= int(match[1]) < total:
                raise TransferError("Server returned an unexpected byte range")
            end = int(match[1]) + 1
        elif response.status == 200:
            # A proxy may ignore Range. Never append a full response to a prefix.
            offset, end = 0, total
        else:
            raise TransferError("Unexpected HTTP status")
        size = response.headers.get("Content-Length")
        if size is not None and int(size) != end - offset:
            raise TransferError("Unexpected download length")
        last = time.monotonic()
        with partial.open("ab" if offset else "wb") as dest:
            while offset < end:
                block = response.read(min(CHUNK, end - offset))
                if not block:
                    raise TransferError(f"Interrupted at {offset:,} of {total:,} bytes")
                dest.write(block)
                offset += len(block)
                if time.monotonic() - last >= 5:
                    print(f"  {100 * offset / total:.1f}%  {offset / CHUNK:.1f} MiB", flush=True)
                    last = time.monotonic()
            if response.read(1):
                raise TransferError("Download exceeds indexed size")


def download(index: dict, pack: dict, partial: Path) -> Path:
    base = f"https://huggingface.co/datasets/{index['dataset']}/resolve/{index['revision']}"
    url = f"{base}/{pack['path']}?download=true"
    total = pack["bytes"]
    for attempt in range(5):
        if partial.exists():
            info = partial.stat()
            if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_size > total:
                raise AssetError(f"Unexpected partial download for {pack['path']}")
        try:
            while not partial.exists() or partial.stat().st_size < total:
                receive(url, partial, total)
            if matches(partial, pack):
                return partial
            partial.unlink()
            if attempt:
                raise AssetError(f"SHA-256 mismatch for {pack['path']}")
            raise TransferError("SHA-256 mismatch, restarting download")
        except (OSError, HTTPException) as error:
            reason = str(error) if isinstance(error, TransferError) else "Transfer failed"
            if isinstance(error, HTTPError) and type(error.code) is int:
                reason = f"HTTP {error.code}"
            if attempt == 4 or (isinstance(error, HTTPError) and error.code in {401, 404}):
                raise TransferError(f"Could not download {pack['path']}. {reason}.") from None
            print(f"  {reason}. Retrying...", file=sys.stderr)
            time.sleep(2 ** attempt)
            # Request a fresh redirect if the previous signed CDN URL expired.
            url = f"{base}/{pack['path']}?download=true&retry={time.time_ns()}"
    raise AssertionError("Unreachable")


def offline(directory: Path, pack: dict) -> Path:
    for name in (PurePosixPath(pack["path"]).name, pack["path"]):
        path = local_path(directory, name)
        if path.exists():
            if not matches(path, pack):
                raise AssetError(f"ZIP size or SHA-256 mismatch for {pack['path']}")
            return path
    raise FileNotFoundError(f"Missing {pack['path']}. Check --archives.")


def install(archive: Path, root: Path, pack: dict, needed: list[dict]) -> None:
    """Check every ZIP entry before extracting. Publish only fully verified files."""
    records = {f["path"]: f for f in pack["files"]}
    with zipfile.ZipFile(archive) as source:
        seen = set()
        for member in source.infolist():
            name = member.orig_filename
            if (name not in records or name in seen or name != member.filename
                    or member.file_size != records[name]["bytes"] or member.flag_bits & 1
                    or stat.S_IFMT(member.external_attr >> 16) not in {0, stat.S_IFREG}
                    or member.compress_type not in {zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED}):
                raise AssetError(f"Unexpected ZIP entry in {pack['path']}")
            seen.add(name)
        if seen != records.keys():
            raise AssetError(f"Missing ZIP entries in {pack['path']}")
        with tempfile.TemporaryDirectory(dir=root / ".mirrorlife") as scratch:
            for item in needed:
                name = item["path"]
                temp = Path(scratch) / name
                temp.parent.mkdir(parents=True, exist_ok=True)
                digest = hashlib.sha256()
                with source.open(name) as src, temp.open("xb") as dst:
                    for block in iter(lambda: src.read(CHUNK), b""):
                        digest.update(block)
                        dst.write(block)
                if temp.stat().st_size != item["bytes"] or digest.hexdigest() != item["sha256"]:
                    raise AssetError(f"Asset SHA-256 mismatch for {label(name)}")
            # Both operations fail if another process created the destination meanwhile.
            for item in needed:
                dest = local_path(root, item["path"])
                dest.parent.mkdir(parents=True, exist_ok=True)
                temp = Path(scratch) / item["path"]
                if os.name == "nt":
                    os.rename(temp, dest)
                else:
                    os.link(temp, dest)


def main(argv: list[str] | None = None) -> int:
    parser = Parser(prog="unreal.py", description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--index", type=Path, default=INDEX, help="Trusted project index from this release")
    source.add_argument("--authoring", action="store_true", help="Install the optional raw geometry archive only")
    parser.add_argument("--out", type=Path, help="Destination (default: Unreal, or source-assets for --authoring)")
    parser.add_argument("--pack", action="append", default=[], help="Pack ID, repeatable (default: all)")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true", help="Show IDs and sizes without downloading")
    mode.add_argument("--verify", action="store_true", help="Check installed files offline, without writing")
    mode.add_argument("--archives", type=Path, help="Use only local ZIP files from this folder")
    args = parser.parse_args(argv)
    try:
        manifest = AUTHOR_INDEX if args.authoring else args.index
        index = json.loads(manifest.read_text(encoding="utf-8-sig"))
        packs = select(index, args.pack, authoring=args.authoring)
        print(f"Unreal Engine {index['engine']}  {index['dataset']}@{index['revision']}")
        for pack in packs:
            size = sum(item["bytes"] for item in pack["files"])
            print(f"{pack['id']:<16} {len(pack['files']):>5} files  "
                  f"{pack['bytes'] / CHUNK:>8.1f} MiB ZIP  {size / CHUNK:>8.1f} MiB installed")
        if args.list:
            download_size = sum(pack["bytes"] for pack in packs)
            installed = sum(item["bytes"] for pack in packs for item in pack["files"])
            print(f"Total {download_size / CHUNK:,.1f} MiB ZIP, {installed / CHUNK:,.1f} MiB installed")
            return 0
        default_path = OUTPUT.parent / "source-assets" if args.authoring else OUTPUT
        root = (args.out or default_path).absolute()
        if any(p["id"] == "qixue-r23" for p in packs):
            previous = local_path(root, "Content/QilanData/QixuePianist.bin")
            if previous.exists():
                raise AssetError("Previous character found. Close Unreal Editor and run "
                                 "python tools/upgrade_unreal.py --dry-run on the old project, "
                                 "or install the new edition in a clean folder.")
        # Inspect every selected package for local edits ahead of any downloads.
        plan = [(p, missing(root, p)) for p in packs]
        for pack, needed in plan:
            if not needed:
                print(f"{pack['id']} verified")
                continue
            if args.verify:
                raise AssetError(f"{pack['id']} missing {len(needed)} files, including {label(needed[0]['path'])}")
            print(f"Installing {pack['id']} ({len(needed)} missing files)...", flush=True)
            cache = local_path(root, ".mirrorlife")
            cache.mkdir(parents=True, exist_ok=True)
            if args.archives:
                try:
                    archive = offline(args.archives.resolve(), pack)
                except FileNotFoundError:
                    raise AssetError(f"Missing {pack['path']}. Check --archives.") from None
            else:
                partial = local_path(root, f".mirrorlife/{pack['sha256']}.part")
                archive = download(index, pack, partial)
            install(archive, root, pack, needed)
            if not args.archives:
                archive.unlink()
            print(f"{pack['id']} installed")
        print(f"Verified {sum(len(p['files']) for p in packs):,} files.")
        return 0
    except (AssetError, TransferError) as exc:
        print(f"unreal.py: {exc}", file=sys.stderr)
    except FileExistsError:
        print("unreal.py: Destination already exists. Keep your edits and use a new --out folder.", file=sys.stderr)
    except (zipfile.BadZipFile, zlib.error, EOFError):
        print("unreal.py: Invalid archive. Check the ZIP against the asset index.", file=sys.stderr)
    except (OSError, HTTPException, RuntimeError):
        print("unreal.py: Cannot read or write files. Check paths, permissions and disk space.", file=sys.stderr)
    except (KeyError, TypeError, ValueError, AttributeError, OverflowError):
        print("unreal.py: Invalid asset index or server response.", file=sys.stderr)
    except KeyboardInterrupt:
        print("Interrupted. Run the same command to resume.", file=sys.stderr)
        return 130
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
