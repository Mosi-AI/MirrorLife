"""Fetch one MirrorLife asset pack or check it offline. Python 3.10+, standard library."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPException, IncompleteRead
from urllib.error import HTTPError
from urllib.parse import quote
from urllib.request import Request, urlopen

INDEX = Path(__file__).with_name("assets.json")
DATASET = "https://huggingface.co/datasets/umiskky/MirrorLife-Assets"
CHUNK = 1024 * 1024


class AssetError(ValueError):
    """Public diagnostics may include validated asset names, never local paths."""


class TransferError(OSError):
    """Transfer diagnostics without URLs, response text or OS errors."""


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.exit(2, "download_assets.py: Invalid arguments. Run with --help for usage.\n")


def label(name: str) -> str:
    return name if re.fullmatch(r"[A-Za-z0-9_./-]+", name) else "(asset)"


def select(index: dict, packs: list[str]) -> list[dict]:
    """The checked-in asset list never includes the game archive or executables."""
    if index.get("schema") != 1 or not re.fullmatch(r"v\d+\.\d+\.\d+", index["revision"]):
        raise AssetError("Unsupported asset index")
    known = {p["id"] for p in index["packs"]} | {"all"}
    if not set(packs) <= known:
        raise AssetError("Unknown pack. Use --list to see the available packs.")
    items = []
    seen = set()
    for item in index["files"]:
        name = item["path"]
        path = PurePosixPath(name)
        win = PureWindowsPath(name)
        if (
            not name or path.is_absolute() or win.drive or "\\" in name or ":" in name
            or ".." in path.parts or str(path) != name or not path.parts
            or any(PureWindowsPath(p).is_reserved() or p.endswith((" ", ".")) for p in path.parts)
            or path.parts[0].lower() == "playtest" or path.suffix.lower() not in {
                ".glb", ".usdc", ".png", ".jpeg", ".jpg", ".webp", ".csv", ".bin",
                ".md", ".txt", ".json", ".npz", ".npy", ".usd", ".usda",
            }
            or name.casefold() in seen or not isinstance(item["bytes"], int)
            or item["bytes"] < 0 or not re.fullmatch("[a-f0-9]{64}", item["sha256"])
        ):
            raise AssetError("Invalid asset entry")
        seen.add(name.casefold())
        if "all" in packs or set(packs).intersection(item["packs"]):
            items.append(item)
    if not items:
        raise AssetError("Empty selection")
    return items


def matching(path: Path, item: dict) -> bool:
    if not path.is_file() or path.stat().st_size != item["bytes"]:
        return False
    sha = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(CHUNK), b""):
            sha.update(block)
    return sha.hexdigest() == item["sha256"]


def receive(url: str, temp: Path, expected: int) -> str:
    """Resume short CDN responses in this temporary file. Only accept contiguous bytes."""
    digest = hashlib.sha256()
    total = 0
    with temp.open("wb") as output:
        for _ in range(5):
            headers = {"User-Agent": "MirrorLife-Assets/0.1", "Accept-Encoding": "identity"}
            if total:
                headers["Range"] = f"bytes={total}-{expected - 1}"
            request = Request(url, headers=headers)
            with urlopen(request, timeout=90) as source:
                status = getattr(source, "status", 200)
                if status == 206:
                    interval = source.headers.get("Content-Range", "")
                    if interval != f"bytes {total}-{expected - 1}/{expected}":
                        raise TransferError("Unexpected Content-Range")
                elif status != 200 or total:
                    raise TransferError("The server did not honor the resume request")
                before = total
                while total < expected:
                    try:
                        block = source.read(min(CHUNK, expected - total))
                    except (IncompleteRead, OSError):
                        if total == before:
                            raise
                        break
                    if not block:
                        break
                    digest.update(block)
                    output.write(block)
                    total += len(block)
                if total == expected:
                    if source.read(1):
                        raise TransferError("Response exceeds the expected size")
                    return digest.hexdigest()
                if total == before or not hasattr(source, "headers"):
                    break
    raise TransferError(f"Incomplete response ({total} of {expected} bytes)")


def fetch(url: str, path: Path, item: dict) -> None:
    """Write to a temporary file and validate the complete response before installation."""
    with tempfile.NamedTemporaryFile(dir=path.parent, suffix=".part", delete=False) as tmp:
        temp = Path(tmp.name)
    try:
        if receive(url, temp, item["bytes"]) != item["sha256"]:
            raise TransferError("SHA-256 mismatch")
        # Opening the destination exclusively avoids overwriting a concurrent local edit.
        with path.open("xb") as target:
            try:
                with temp.open("rb") as source:
                    for block in iter(lambda: source.read(CHUNK), b""):
                        target.write(block)
                target.flush()
            except BaseException:
                target.close()
                path.unlink(missing_ok=True)
                raise
    finally:
        temp.unlink(missing_ok=True)


def get(root: Path, item: dict, revision: str, verify: bool) -> str:
    name = item["path"]
    path = root / name
    if not path.resolve().is_relative_to(root) or path.is_symlink():
        raise AssetError(f"Refusing a link outside the asset folder: {label(name)}")
    if matching(path, item):
        return "checked"
    if path.exists():
        raise AssetError(f"Local file differs: {label(name)}. Keep your work and use a new --out folder.")
    if verify:
        raise AssetError(f"Missing file: {label(name)}")
    path.parent.mkdir(parents=True, exist_ok=True)
    url = f"{DATASET}/resolve/{revision}/{quote(name, safe='/')}?download=true"
    for attempt in range(3):
        try:
            fetch(url, path, item)
            return "downloaded"
        except FileExistsError:
            if matching(path, item):
                return "checked"
            raise
        except (OSError, IncompleteRead) as exc:
            if attempt == 2:
                reason = str(exc) if isinstance(exc, TransferError) else "Check the network and disk space."
                if isinstance(exc, HTTPError) and type(exc.code) is int:
                    reason = f"HTTP {exc.code}."
                raise TransferError(f"Could not download {label(name)}. {reason}") from None
            time.sleep(2 ** attempt)
    raise AssertionError("Unreachable")


def prepare_folders(root: Path, files: list[dict]) -> None:
    """Create the selected folders before Windows workers resolve paths through them."""
    root.mkdir(parents=True, exist_ok=True)
    parents = {p for item in files for p in PurePosixPath(item["path"]).parents if p.parts}
    for relative in sorted(parents, key=lambda p: (len(p.parts), str(p))):
        folder = root.joinpath(*relative.parts)
        if folder.is_symlink() or not folder.resolve().is_relative_to(root):
            raise AssetError(f"Unsafe asset folder: {label(str(relative))}")
        folder.mkdir(exist_ok=True)
        if not folder.resolve(strict=True).is_relative_to(root):
            raise AssetError(f"Unexpected asset folder: {label(str(relative))}")


def run(argv: list[str] | None) -> None:
    cli = Parser(prog="download_assets.py", description=__doc__)
    cli.add_argument("--out", type=Path, default=Path("assets"), help="Asset root, defaults to ./assets")
    cli.add_argument("--pack", action="append", help="Default table_tennis. Repeat to combine packs.")
    cli.add_argument("--list", action="store_true", help="List offline sizes and available packs")
    cli.add_argument("--verify", action="store_true", help="Check local files without network access")
    cli.add_argument("--jobs", type=int, choices=range(1, 9), default=4, help="Concurrent transfers (1-8)")
    args = cli.parse_args(argv)
    index = json.loads(INDEX.read_text(encoding="utf-8"))
    if args.list:
        for pack in index["packs"] + [{"id": "all", "description": "All development data"}]:
            files = select(index, [pack["id"]])
            size = sum(f["bytes"] for f in files) / 1024**2
            print(f"{pack['id']:16} {size:8.2f} MiB   {pack['description']}")
        return
    root = args.out.expanduser().resolve()
    files = select(index, args.pack or ["table_tennis"])
    if not args.verify:
        prepare_folders(root, files)
    total = sum(item["bytes"] for item in files)
    print(f"MirrorLife {index['revision']} | {len(files)} files | {total / 1024**2:.2f} MiB", flush=True)

    def process(item: dict) -> str:
        return get(root, item, index["revision"], args.verify)

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for i, result in enumerate(pool.map(process, files), start=1):
            print(f"[{i}/{len(files)}] {result}  {label(files[i - 1]['path'])}", flush=True)
    print(f"Verified {len(files)} files.")


def main(argv: list[str] | None = None) -> int:
    try:
        run(argv)
        return 0
    except (AssetError, TransferError) as error:
        print(error, file=sys.stderr)
    except FileExistsError:
        print("Destination already exists. Keep your work and use a new --out folder.", file=sys.stderr)
    except (OSError, HTTPException, RuntimeError):
        print("Cannot read or write assets. Check permissions, disk space and network.", file=sys.stderr)
    except (KeyError, TypeError, ValueError, AttributeError, OverflowError):
        print("Invalid asset index or server response.", file=sys.stderr)
    except KeyboardInterrupt:
        print("Interrupted.", file=sys.stderr)
        return 130
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
