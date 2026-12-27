"""Offline, tiny fixtures for tools/unreal.py. No Unreal installation is needed."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import stat
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools import unreal


def record(name, data):
    return {"path": name, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def bundle(files):
    data = BytesIO()
    with zipfile.ZipFile(data, "w", compression=zipfile.ZIP_DEFLATED) as output:
        for name, value in files:
            output.writestr(name, value)
    return data.getvalue()


def response(body, status=200, **headers):
    source = BytesIO(body)
    source.status, source.headers = status, headers
    return source


class TestUnrealAssets(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.root = self.base / "新建 Project"
        self.index = self.base / "assets.json"
        self.contents = [("Content/House/a.uasset", b"example mesh"),
                         ("ThirdParty/meshes/LICENSE.txt", b"example license")]
        self.zip = self.base / "meshes.zip"
        self.pack = {"id": "meshes", "files": [record(*entry) for entry in self.contents]}
        self.set_zip(self.contents)
        self.manifest = {"schema": 1, "engine": "5.9", "dataset": "example/project",
                         "revision": "1" * 40, "packages": [self.pack]}
        self.network = patch.object(unreal, "urlopen", side_effect=AssertionError("unexpected download"))
        self.open = self.network.start()
        self.addCleanup(self.network.stop)

    def set_zip(self, entries):
        self.data = bundle(entries)
        self.zip.write_bytes(self.data)
        self.pack.update(record("unreal/v0.2.0/meshes.zip", self.data))

    def run_tool(self, *args, expected=0):
        self.index.write_text(json.dumps(self.manifest), encoding="utf8")
        log = StringIO()
        with redirect_stderr(log), redirect_stdout(log):
            status = unreal.main(["--index", str(self.index), "--out", str(self.root), *map(str, args)])
        self.assertEqual(status, expected, log.getvalue())
        return log.getvalue()

    def test_list_and_verify_are_read_only(self):
        self.assertIn("meshes", self.run_tool("--list"))
        self.assertIn("missing", self.run_tool("--verify", expected=1))
        self.assertIn("Unknown pack", self.run_tool("--pack", "typo", expected=1))
        self.assertFalse(self.root.exists())

    def test_character_install_refuses_a_mixed_release(self):
        previous = self.root / "Content/QilanData/QixuePianist.bin"
        previous.parent.mkdir(parents=True)
        previous.write_bytes(b"user edits")
        self.pack["id"] = "qixue-r23"
        self.pack["files"] = [record("Content/QilanData/QixueR23.bin", b"test")]
        self.pack["path"] = "unreal/v0.2.1/qixue-r23.zip"
        for opts in (["--pack", "qixue-r23"], ["--verify"], ["--archives", self.base]):
            self.assertIn("upgrade_unreal.py", self.run_tool(*opts, expected=1))
        self.assertEqual(previous.read_bytes(), b"user edits")
        self.assertFalse((self.root / ".mirrorlife").exists())
        self.open.assert_not_called()

    def test_offline_install_repair_and_skip(self):
        self.run_tool("--archives", self.base, "--pack", "meshes")
        self.run_tool("--verify")
        for name, data in self.contents:
            self.assertEqual((self.root / name).read_bytes(), data)
        mirror = self.base / self.pack["path"]
        mirror.parent.mkdir(parents=True)
        self.zip.rename(mirror)
        (self.root / self.contents[0][0]).unlink()
        self.run_tool("--archives", self.base)
        self.run_tool()
        self.assertEqual(mirror.read_bytes(), self.data)
        self.open.assert_not_called()

    def test_selected_packs_and_cross_pack_conflicts(self):
        item = ("Content/World/world.json", b"{}")
        data = bundle([item])
        world = dict(record("unreal/v0.2.0/world.zip", data), id="world", files=[record(*item)])
        self.manifest["packages"].append(world)
        (self.base / "world.zip").write_bytes(data)
        self.run_tool("--archives", self.base, "--pack", "world")
        self.assertFalse((self.root / self.contents[0][0]).exists())
        self.run_tool("--archives", self.base, "--pack", "world", "--pack", "meshes")
        self.run_tool("--verify")
        world["files"] = [self.pack["files"][0]]
        self.assertIn("duplicate asset path", self.run_tool("--list", expected=1))

    def test_protect_edits_before_downloading(self):
        dest = self.root / self.contents[1][0]
        dest.parent.mkdir(parents=True)
        dest.write_bytes(b"local changes")
        self.assertIn("Local file differs", self.run_tool(expected=1))
        self.assertIn("Local file differs", self.run_tool("--verify", expected=1))
        self.assertEqual(dest.read_bytes(), b"local changes")
        self.assertFalse((self.root / "Content").exists())

    def test_authoring_is_explicit_and_pinned(self):
        index = json.loads(unreal.AUTHOR_INDEX.read_text(encoding="utf-8"))
        with self.assertRaises(ValueError):
            unreal.select(index, [])
        self.assertEqual(["authoring"], [p["id"] for p in unreal.select(index, [], authoring=True)])
        reader = next(i for i in index["packages"][0]["files"] if i["path"] == "Authoring/read_mesh.py")
        reader["sha256"] = "0" * 64
        with self.assertRaises(ValueError):
            unreal.select(index, [], authoring=True)
        reader["sha256"] = unreal.READER_SHA256
        reader["path"] = "Authoring/other.py"
        with self.assertRaises(ValueError):
            unreal.select(index, [], authoring=True)
        with self.assertRaises(ValueError):
            unreal.select(self.manifest, [], authoring=True)

    def test_invalid_index_paths_and_revision(self):
        for name in ("../a.bin", "Content//a.bin", "Content/../a.bin", "Content/CON.bin",
                     "C:" + "/a.bin", "/a.bin", "Content/a.bin:alias", "Content/a\\b.bin",
                     "Content/dir. /a.bin", "Content/tool.exe", "ThirdParty/other/LICENSE.txt",
                     "Content/House/A.uasset"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.pack["files"][1]["path"] = name
                unreal.select(self.manifest, [])
        self.pack["files"][1] = record(*self.contents[1])
        self.manifest["revision"] = "main"
        self.run_tool("--list", expected=1)

    def test_tampered_archive_and_entries_never_install(self):
        self.zip.write_bytes(b"?" + self.data[1:])
        self.assertIn("ZIP size or SHA-256", self.run_tool("--archives", self.base, expected=1))
        link = zipfile.ZipInfo(self.contents[0][0])
        link.external_attr = (stat.S_IFLNK | 0o777) << 16
        for entries in (self.contents + [("../escaped", b"x")], self.contents[:1],
                        [(link, self.contents[0][1]), self.contents[1]],
                        [self.contents[0], (self.contents[1][0], b"x" * len(self.contents[1][1]))]):
            self.set_zip(entries)
            self.run_tool("--archives", self.base, expected=1)
            self.assertFalse((self.root / "Content").exists())
            self.assertFalse((self.base / "escaped").exists())

    def test_interrupted_then_resumed(self):
        total = len(self.data)
        self.open.side_effect = [response(self.data[:17]), KeyboardInterrupt,
                                 response(self.data[17:], 206, **{"Content-Range": f"bytes 17-{total-1}/{total}"})]
        with patch.object(unreal.time, "sleep"):
            self.run_tool(expected=130)
            self.run_tool()
        resumed = self.open.call_args.args[0]
        self.assertEqual(resumed.get_header("Range"), f"bytes=17-{total-1}")
        self.assertIn(f"/resolve/{self.manifest['revision']}/", resumed.full_url)
        self.assertFalse(list((self.root / ".mirrorlife").glob("*.part")))
        self.run_tool("--verify")

    def test_invalid_range_then_full_restart(self):
        self.open.side_effect = [response(self.data[:9]), response(b"bad", 206, **{"Content-Range": "bytes 0-2/3"}),
                                 response(self.data)]
        with patch.object(unreal.time, "sleep"):
            log = self.run_tool()
        self.assertIn("unexpected byte range", log)
        self.assertTrue(self.open.call_args.args[0].get_header("Range").startswith("bytes=9-"))
        self.run_tool("--verify")

    def test_bad_download_does_not_extract(self):
        self.open.side_effect = [response(b"?" + self.data[1:]) for _ in range(2)]
        with patch.object(unreal.time, "sleep"):
            self.assertIn("SHA-256 mismatch", self.run_tool(expected=1))
        self.assertFalse((self.root / "Content").exists())

    def test_more_than_five_bounded_ranges(self):
        total = len(self.data)
        self.open.side_effect = [
            response(self.data[start:start+30], 206,
                     **{"Content-Range": f"bytes {start}-{min(total, start + 30)-1}/{total}"})
            for start in range(0, total, 30)
        ]
        self.run_tool()
        self.assertGreater(self.open.call_count, 5)
        self.run_tool("--verify")

    def test_no_write_through_link(self):
        self.root.mkdir()
        other = self.base / "other"
        other.mkdir()
        if os.name == "nt":
            # A junction exercises Windows reparse points without developer mode.
            import _winapi
            _winapi.CreateJunction(str(other), str(self.root / "Content"))
        else:
            (self.root / "Content").symlink_to(other, target_is_directory=True)
        self.assertIn("link", self.run_tool("--archives", self.base, expected=1))
        self.assertEqual(list(other.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
