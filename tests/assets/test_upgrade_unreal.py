"""Offline tests. All changes are scoped to small temporary fixtures."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
from io import StringIO
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools import upgrade_unreal as up


def record(name, data):
    return {"path": name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def table(files):
    return {k: record(k, v) for k, v in files.items()}


MESH = "Content/Qilan/scene.uasset"
PIANO = "Content/QilanData/QixuePianist.bin"
MENU = "Content/QilanData/FrontDoor/Journal.png"
PHOTO = "Content/QilanData/FrontDoor/Photos/Recital.png"
HEAD = "Content/Qixue/Actor/head.uasset"


class TestUpgrade(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.root = self.base / "现代 住宅"
        self.previous = {MESH: b"mesh", PIANO: b"old", MENU: b"menu", PHOTO: b"face",
                         "ThirdParty/meshes/CREDITS.txt": b"old", "ThirdParty/world/CREDITS.txt": b"old",
                         "ThirdParty/meshes/Licenses/QixuePianist-LICENSE.txt": b"license"}
        groups = {"meshes": {MESH: b"mesh", "ThirdParty/meshes/CREDITS.txt": b"credits"},
                  "world": {MENU: b"menu2", PHOTO: b"face2", "ThirdParty/world/CREDITS.txt": b"credits"},
                  "qixue-r23": {HEAD: b"head", "Content/Midnight/Surfaces/hair.uasset": b"hair",
                                "Content/QilanData/QixueR23.bin": b"track", "ThirdParty/qixue-r23/NOTICE.md": b"text"}}
        self.current = {k: v for parts in groups.values() for k, v in parts.items()}
        self.packs = []
        for key, files in groups.items():
            filename = self.base / (key + ".zip")
            with zipfile.ZipFile(filename, "x", zipfile.ZIP_DEFLATED) as archive:
                for k, v in files.items():
                    archive.writestr(k, v)
            self.packs.append(dict(record("unreal/v0.2.1/" + filename.name, filename.read_bytes()),
                                   id=key, files=list(table(files).values())))
        (self.base / "meshes.zip").unlink()  # Credits are also in the verified world ZIP.
        self.index = dict(schema=1, engine="5.9", dataset="example/game", revision="a" * 40, packages=self.packs)
        self.manifest = self.base / "index.json"
        self.manifest.write_text(json.dumps(self.index), encoding="utf8")
        for k, data in {**self.previous, "Saved/my-work.txt": b"draft"}.items():
            path = self.root / k
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        self.stream = StringIO()
        self.enter(redirect_stdout(self.stream))
        self.enter(redirect_stderr(self.stream))
        self.enter(patch.object(up.assets, "urlopen", side_effect=AssertionError("No network")))

    def enter(self, context):
        context.__enter__()
        self.addCleanup(context.__exit__, None, None, None)

    def run_upgrade(self, **kwargs):
        up.upgrade(self.root, self.index, table(self.previous), table(self.current), self.base, **kwargs)

    def files(self):
        return {p.relative_to(self.root).as_posix(): p.read_bytes() for p in self.root.rglob("*") if p.is_file()}

    def assert_tree(self, expected):
        self.assertEqual(self.files(), dict(expected, **{"Saved/my-work.txt": b"draft"}))
        self.assertFalse((self.root / up.BACKUP).exists())

    def test_release_catalog(self):
        index = json.loads(up.assets.INDEX.read_bytes())
        old, now = up.catalogs(index)
        self.assertEqual((len(old), len(now), len(old.keys() - now.keys()), len(now.keys() - old.keys())),
                         (8221, 8362, 7, 148))
        self.assertEqual(len([k for k in old.keys() & now.keys() if old[k] != now[k]]), 17)
        self.assertIn(PIANO, old)
        self.assertNotIn(PIANO, now)
        for key in ("cinema", "meshes", "residents", "surfaces"):
            for name in ("CREDITS.txt", "LICENSE.md", "README.md"):
                item = f"ThirdParty/{key}/{name}"
                self.assertEqual(now[item], dict(now["ThirdParty/world/" + name], path=item))
        index["packages"][0]["files"][0]["bytes"] += 1
        self.assertRaises(up.Error, up.catalogs, index)

    def test_cli_and_unchanged_default_verifier(self):
        args = ["--out", str(self.root), "--archives", str(self.base)]
        verify = ["--index", str(self.manifest), "--out", str(self.root), "--verify"]
        self.assertEqual(up.assets.main(verify), 1)
        self.assert_tree(self.previous)
        with patch.object(up.assets, "INDEX", self.manifest), patch.object(
                up, "catalogs", return_value=(table(self.previous), table(self.current))):
            self.assertEqual(up.main([*args, "--dry-run"]), 0)
            self.assertFalse((self.root / ".mirrorlife").exists())
            self.assertEqual(up.main(args), 0)
        self.assertEqual(up.assets.main(verify), 0)
        self.assert_tree(self.current)

    def test_offline_upgrade_and_idempotence(self):
        self.run_upgrade(dry_run=True)
        self.assertFalse((self.root / ".mirrorlife").exists())
        self.assert_tree(self.previous)
        self.run_upgrade()
        self.assert_tree(self.current)
        (self.base / "world.zip").unlink()
        self.run_upgrade()
        self.assert_tree(self.current)
        self.assertEqual(up.assets.main(["--index", str(self.manifest), "--out", str(self.root), "--verify"]), 0)

    def test_refuses_user_changes_before_any_writes(self):
        for key in (MESH, PIANO, PHOTO, MENU, "ThirdParty/world/CREDITS.txt", HEAD, "Content/QilanData/custom.bin"):
            path = self.root / key
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"u" * len(self.previous.get(key, b"?")))
            before = self.files()
            self.assertRaises(up.Error, self.run_upgrade)
            self.assertEqual(self.files(), before)
            if key in self.previous:
                path.write_bytes(self.previous[key])
            else:
                path.unlink()
        (self.root / MESH).unlink()
        self.assertRaises(up.Error, self.run_upgrade)
        self.assertFalse((self.root / ".mirrorlife").exists())

    def test_links_and_prior_backups(self):
        path = self.root / MENU
        link = self.base / "link"
        os.link(path, link)
        self.assertRaises(up.Error, self.run_upgrade)
        link.unlink()
        (self.root / up.BACKUP).mkdir(parents=True)
        self.assertRaises(up.Error, self.run_upgrade)
        self.assertEqual(path.read_bytes(), self.previous[MENU])

    def test_reparse_point_rejected(self):
        target = self.root / "Content/QilanData"
        original = Path.lstat

        def attributes(path):
            if path == target:
                return type("Redirect", (), {"st_mode": 0, "st_file_attributes": 0x400})()
            return original(path)

        with patch.object(Path, "lstat", attributes):
            self.assertRaises(up.Error, self.run_upgrade)
        self.assertFalse((self.root / ".mirrorlife").exists())

    def test_bad_or_missing_zip_leaves_project_intact(self):
        bad = self.base / "qixue-r23.zip"
        bad.write_bytes(b"corrupt")
        self.assertRaises(up.Error, self.run_upgrade)
        self.assert_tree(self.previous)
        bad.unlink()
        self.assertRaises(up.Error, self.run_upgrade)
        self.assert_tree(self.previous)

    def test_rollback_at_each_move(self):
        original = up.move
        changes = sum(self.current.get(k) != v for k, v in self.previous.items())
        changes += sum(self.previous.get(k) != v for k, v in self.current.items())
        for stop in range(1, changes + 1):
            calls = 0

            def interrupt(source, dest):
                nonlocal calls
                calls += 1
                original(source, dest)
                if calls == stop:
                    raise KeyboardInterrupt

            with patch.object(up, "move", interrupt):
                self.assertRaises(KeyboardInterrupt, self.run_upgrade)
            self.assert_tree(self.previous)

    def test_interrupt_between_link_and_unlink(self):
        def partial(source, dest, *, follow_symlinks):
            self.assertFalse(follow_symlinks)
            os.link(source, dest)
            raise KeyboardInterrupt

        # Exercise the POSIX path even on the Windows packaging machine.
        with patch.object(up, "os", name="posix") as system:
            system.name, system.path, system.link = "posix", os.path, partial
            self.assertRaises(KeyboardInterrupt, self.run_upgrade)
        self.assert_tree(self.previous)

    def test_edit_during_staging(self):
        original = up.prepare

        def edit(*args):
            original(*args)
            (self.root / MESH).write_bytes(b"edit")

        with patch.object(up, "prepare", edit):
            self.assertRaises(up.Error, self.run_upgrade)
        self.assert_tree({**self.previous, MESH: b"edit"})

    def test_last_verification_restores_everything(self):
        inspect = up.inspect

        def fail(*args):
            if (self.root / HEAD).is_file():
                raise up.Error("failed final check")
            return inspect(*args)

        with patch.object(up, "inspect", fail):
            self.assertRaisesRegex(up.Error, "failed final check", self.run_upgrade)
        self.assert_tree(self.previous)

    def test_first_writer_keeps_their_new_file(self):
        original = up.move

        def race(source, dest):
            if dest == self.root / HEAD:
                dest.write_bytes(b"user-created")
            original(source, dest)

        with patch.object(up, "move", race):
            self.assertRaises(OSError, self.run_upgrade)
        self.assert_tree({**self.previous, HEAD: b"user-created"})

    def test_rollback_never_overwrites_new_edit(self):
        original = up.move

        def conflict(source, dest):
            original(source, dest)
            if source == self.root / PHOTO:
                source.write_bytes(b"user")
                raise OSError("external edit")

        with patch.object(up, "move", conflict):
            self.assertRaisesRegex(up.Error, "Rollback conflict", self.run_upgrade)
        self.assertEqual((self.root / PHOTO).read_bytes(), b"user")
        self.assertEqual((self.root / up.BACKUP / PHOTO).read_bytes(), self.previous[PHOTO])


if __name__ == "__main__":
    unittest.main()
