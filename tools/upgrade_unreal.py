"""Upgrade an unmodified MirrorLife Unreal 0.2.0 asset tree to 0.2.1. Close UE first."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import zipfile
import zlib

if __package__:
    from . import unreal as assets
else:
    sys.dont_write_bytecode = True
    import unreal as assets

Error = assets.AssetError
BACKUP = ".mirrorlife/restore-0.2.0"
# The package digest excludes only the outer release metadata, including the dataset revision.
PACKAGES = "4ed87cae6a7e74d110b594953610c7cafa72c47b288faa7fbb6846d3db3d8894"
OLD_FILES = "79f175bc74c007c3a25561e8b5640a5bf98bcfdd779e172cb7690f4de368e406"


def digest(data):
    return hashlib.sha256(json.dumps(data, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def catalogs(index):
    packs = assets.select(index, [])
    if (index["dataset"] != "umiskky/MirrorLife-Assets" or index["engine"] != "5.9"
            or digest(packs) != PACKAGES):
        raise Error("Use the official 0.2.1 Unreal asset index.")
    current = {f["path"]: f for p in packs for f in p["files"]}
    # The old catalog shares 8,197 unchanged records. Reconstruct it and pin its full digest.
    old = {f["path"]: f for p in packs if p["id"] != "qixue-r23" for f in p["files"]}

    def previous(name, size, sha):
        old[name] = {"path": name, "bytes": size, "sha256": sha}

    previous("Content/QilanData/FrontDoor/Journal.png", 1068338, "07e4ed1ed4ec1a5a264a4a1cf3a4598bf75fd3457a99fa07b613b22929b1373f")
    previous("Content/QilanData/FrontDoor/Photos/Recital.png", 535042, "07d276f751f6bf63fade54507fb8f7eaed42435a4ebd075a028c412b536d3607")
    previous("Content/QilanData/QixuePianist.bin", 13982036, "38e63c342ff7a1b86046ba05896a2a56dd6088694c1b72686eebd75e5f48d320")
    license_hash = "221d0c6e2f513a9352a3781a9ec14825f030f951c840bc9d70071e93cb28811a"
    previous("Content/QilanData/QixuePianist-LICENSE.txt", 21276, license_hash)
    for key in ("cinema", "meshes", "residents", "surfaces", "world"):
        root = f"ThirdParty/{key}/"
        previous(root + "Licenses/QixuePianist-LICENSE.txt", 21276, license_hash)
        previous(root + "CREDITS.txt", 24517, "295e6da4ac6e1bcdb0757153cea2f52de8c1eab2f1a672a5caed508c82f08467")
        previous(root + "LICENSE.md", 2497, "cdbf18d9c1670900f8106bd093659d17a549d9437c59e8c4fe1497020a831b8d")
        previous(root + "README.md", 1885, "56db33efb4263c33178bc6791f12fbe9a923d8007a46b0e43c3570f4415861d6")
    if digest(old) != OLD_FILES:
        raise Error("The 0.2.0 asset catalog does not match.")
    return old, current


def directory(path):
    p = path.absolute()
    assets.local_path(Path(p.anchor), p.relative_to(p.anchor).as_posix())
    if not p.is_dir():
        raise Error("Choose an existing installation or archive directory.")
    return p


def checked(root, item):
    name = item["path"]
    p = assets.local_path(root, name)
    info = p.lstat()
    if (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_dev != root.stat().st_dev
            or not assets.matches(p, item)):
        raise Error(f"Changed or linked file at {assets.label(name)}. Keep your edits and use a fresh installation.")
    return p


def inspect(root, old, current):
    """Reject partial trees, unexpected files in installed packs, and all redirected paths."""
    folders = {"/".join(name.split("/")[:i]) for name in old.keys() | current.keys() for i in (1, 2)}
    managed = {folder.casefold() for folder in folders}
    found = set()
    volume = root.stat().st_dev

    def visit(p, depth=0):
        for child in p.iterdir():
            name = child.relative_to(root).as_posix()
            if depth < 2 and name.casefold() not in managed:
                continue  # Leave Saved, user maps and other unrelated directories alone.
            path = assets.local_path(root, name)
            if path.is_dir() and (depth >= 2 or name in folders) and path.stat().st_dev == volume:
                visit(path, depth + 1)
            elif name in old or name in current:
                found.add(name)
            else:
                raise Error("Unexpected path in a managed folder. Keep this project and install to a new one.")

    visit(root)
    records = old if found == old.keys() else current if found == current.keys() else None
    if records is None:
        raise Error("Expected a complete, unmodified 0.2.0 or 0.2.1 installation. Use a fresh folder.")
    for item in records.values():
        checked(root, item)
    return records


def prepare(stage, index, needed, archives):
    (stage / ".mirrorlife").mkdir()
    for pack in index["packages"]:
        if pack["id"] not in {"world", "qixue-r23"}:
            continue
        rows = [f for f in pack["files"] if f["path"] in needed]
        print(f"Checking {pack['id']}...", flush=True)
        if archives:
            try:
                archive = assets.offline(archives, pack)
                if archive.lstat().st_nlink != 1:
                    raise Error("Choose an ordinary archive file.")
            except FileNotFoundError:
                raise Error(f"Missing {pack['path']}. Check --archives.") from None
        else:
            partial = assets.local_path(stage, pack["sha256"] + ".part")
            archive = assets.download(index, pack, partial)
        assets.install(archive, stage, pack, rows)
        if not archives:
            archive.unlink()
    for name, item in needed.items():
        # The five original packs have identical new credit, licence and README files.
        if name.startswith("ThirdParty/") and name.split("/")[1] not in {"world", "qixue-r23"}:
            source = checked(stage, dict(item, path="ThirdParty/world/" + Path(name).name))
            target = assets.local_path(stage, name)
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as dst:
                dst.write(source.read_bytes())
        checked(stage, item)


def move(source, target):
    """Publish without replacing a concurrently created destination."""
    if os.name == "nt":
        os.rename(source, target)
    else:
        os.link(source, target, follow_symlinks=False)
        source.unlink()


def commit(root, stage, old, current, retiring, arriving):
    saved = assets.local_path(root, BACKUP)
    saved.mkdir()
    moved, created = [], []

    def transfer(src, dst, item):
        source = checked(src, item)
        target = assets.local_path(dst, item["path"])
        for parent in reversed(target.relative_to(dst).parents):
            folder = dst / parent
            if not folder.exists():
                folder.mkdir()
                created.append(folder)
        # Record identity before moving, even for an interrupt inside move().
        moved.append((src, dst, item, source.stat()))
        move(source, target)

    try:
        for item in retiring.values():
            transfer(root, saved, item)
            checked(saved, item)
        for item in arriving.values():
            transfer(stage, root, item)
        if inspect(root, old, current) is not current:
            raise Error("Upgrade verification failed.")
    except BaseException:
        conflicts = False
        for src, dst, item, original in reversed(moved):
            try:
                temp = assets.local_path(dst, item["path"])
                original_path = assets.local_path(src, item["path"])
                if original_path.exists() and os.path.samestat(original_path.lstat(), original):
                    if os.name != "nt" and temp.exists() and os.path.samestat(temp.lstat(), original):
                        temp.unlink()  # Interrupted between link and unlink on POSIX.
                    continue
                if not os.path.samestat(checked(dst, item).lstat(), original):
                    raise Error("Destination changed.")
                move(temp, original_path)
            except (OSError, Error):
                conflicts = True
        if conflicts:
            raise Error(f"Rollback conflict. Preserve your files and recover remaining originals from {BACKUP}.") from None
        raise
    else:
        try:
            for item in retiring.values():
                checked(saved, item).unlink()
        except (Error, OSError):
            raise Error(f"0.2.1 is verified. Inspect remaining original files in {BACKUP}.") from None
    finally:
        for path in [*reversed(created), saved]:
            try:
                path.rmdir()
            except OSError:
                pass  # Never remove a non-empty directory.


def upgrade(root, index, old, current, archives=None, dry_run=False):
    root = directory(root)
    if assets.local_path(root, BACKUP).exists():
        raise Error(f"Previous operation detected. Check {BACKUP} before proceeding.")
    if inspect(root, old, current) is current:
        print("Verified 0.2.1. Nothing to change.")
        return
    retiring = {k: v for k, v in old.items() if current.get(k) != v}
    arriving = {k: v for k, v in current.items() if old.get(k) != v}
    print(f"Verified 0.2.0. Replace {len(old.keys() & arriving.keys())}, retire {len(old.keys() - current.keys())}, "
          f"add {len(current.keys() - old.keys())}. Required archives: world.zip, qixue-r23.zip.")
    if dry_run:
        return
    if archives:
        archives = directory(archives)
    cache = assets.local_path(root, ".mirrorlife")
    cache.mkdir(exist_ok=True)
    if cache.stat().st_dev != root.stat().st_dev:
        raise Error("Choose a local project with a cache on the same file system.")
    with tempfile.TemporaryDirectory(dir=cache, prefix="upgrade-") as scratch:
        stage = Path(scratch)
        prepare(stage, index, arriving, archives)
        if inspect(root, old, current) is not old:
            raise Error("Installation changed while staging.")
        commit(root, stage, old, current, retiring, arriving)
    print("Verified 0.2.1. Rebuild the project before opening it.")


class Parser(argparse.ArgumentParser):
    def error(self, message):
        self.exit(2, "upgrade_unreal.py: Invalid arguments. Run with --help for usage.\n")


def main(argv=None):
    parser = Parser(description=__doc__)
    parser.add_argument("--out", type=Path, default=assets.OUTPUT, help="Existing Unreal directory")
    parser.add_argument("--archives", type=Path, help="Use only local 0.2.1 archives")
    parser.add_argument("--dry-run", action="store_true", help="Verify installed assets only. No downloads or writes")
    args = parser.parse_args(argv)
    try:
        index = json.loads(assets.INDEX.read_text(encoding="utf-8-sig"))
        upgrade(args.out, index, *catalogs(index), args.archives, args.dry_run)
        return 0
    except (Error, assets.TransferError) as exc:
        print(f"upgrade_unreal.py: {exc}", file=sys.stderr)
    except KeyboardInterrupt:
        print("Interrupted. Check the project before retrying.", file=sys.stderr)
        return 130
    except (OSError, ValueError, KeyError, TypeError, RuntimeError, zipfile.BadZipFile, EOFError, zlib.error):
        print("Upgrade failed. Check the index, ZIPs, permissions, disk space and recovery folder.", file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
