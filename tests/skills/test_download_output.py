"""Verify that both quick-start downloaders produce shareable CLI diagnostics offline."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
from io import BytesIO, StringIO
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
import zipfile

from tools import download_assets as assets
from tools import unreal

MARKER = "synthetic_private_31"
SIGNED = f"/redirect/{MARKER}?signature={MARKER}"


def record(name, data):
    return {"path": name, "sha256": hashlib.sha256(data).hexdigest(), "bytes": len(data)}


class DownloadOutput(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.base = Path(work.name) / MARKER
        self.base.mkdir()
        self.out = self.base / "示例"
        self.small = self.base / "assets.json"
        self.project = self.base / "project.json"
        self.body = b"demo"
        self.light = dict(record("objects/demo.glb", self.body), packs=["objects"])
        self.mesh = record("Content/House/demo.uasset", self.body)
        self.network = {}
        for tool in (assets, unreal):
            self.network[tool] = self.start(patch.object(tool, "urlopen", side_effect=AssertionError("offline only")))
        self.start(patch.object(assets, "INDEX", self.small))
        self.start(patch("time.sleep"))
        self.write_indexes()

    def start(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def write_indexes(self, member=None):
        self.small.write_text(json.dumps({"schema": 1, "revision": "v0.1.0", "files": [self.light],
                                          "packs": [{"id": "objects", "description": "Example"}]}), encoding="utf8")
        archive = self.base / "meshes.zip"
        with zipfile.ZipFile(archive, "w") as z:
            z.writestr(member or self.mesh["path"], self.body)
        pack = dict(record("unreal/v0.2.0/meshes.zip", archive.read_bytes()), id="meshes", files=[self.mesh])
        self.project.write_text(json.dumps({"schema": 1, "engine": "5.9", "dataset": "example/project",
                                            "revision": "0" * 40, "packages": [pack]}), encoding="utf8")

    def invoke(self, tool, *extra, expected=0):
        argv = ["--out", str(self.out)]
        argv += ["--index", str(self.project)] if tool is unreal else ["--pack", "objects"]
        log = StringIO()
        with redirect_stdout(log), redirect_stderr(log):
            try:
                result = tool.main(argv + list(map(str, extra)))
            except SystemExit as exc:
                result = exc.code
        self.assertEqual(result, expected)
        output = log.getvalue()
        self.assertFalse(any(x in output for x in (MARKER, str(self.base.parent), "Traceback")))
        return output

    def test_success_missing_and_conflict(self):
        self.network[assets].side_effect = [BytesIO(self.body)]
        for tool, name, install in ((assets, self.light["path"], []),
                                    (unreal, self.mesh["path"], ["--archives", self.base])):
            with self.subTest(tool=tool.__name__):
                self.assertIn(name, self.invoke(tool, "--verify", expected=1))
                self.assertIn("Verified", self.invoke(tool, *install))
                self.assertIn("Verified", self.invoke(tool, "--verify"))
                path = self.out / name
                path.write_bytes(b"local edit")
                self.assertIn(name, self.invoke(tool, expected=1))
                self.assertEqual(path.read_bytes(), b"local edit")

    def test_transfer_failures_and_retries(self):
        for tool, tries in ((assets, 3), (unreal, 5)):
            self.network[tool].side_effect = OSError(SIGNED)
            log = self.invoke(tool, expected=1)
            self.assertIn("Could not download", log)
            self.assertEqual(self.network[tool].call_count, tries)
            self.network[tool].side_effect = HTTPError(SIGNED, 401, MARKER, {}, None)
            self.assertIn("HTTP 401", self.invoke(tool, expected=1))

    def test_archive_errors(self):
        self.assertIn("Missing", self.invoke(unreal, "--archives", self.base / MARKER, expected=1))
        self.write_indexes(member=f"Content/{MARKER}.uasset")
        self.assertIn("Unexpected ZIP entry", self.invoke(unreal, "--archives", self.base, expected=1))
        self.assertFalse((self.out / "Content").exists())

    def test_argument_and_io_errors(self):
        for tool in (assets, unreal):
            self.invoke(tool, "--" + MARKER, expected=2)
            with patch.object(Path, "read_text", side_effect=PermissionError(MARKER)):
                self.assertIn("permissions", self.invoke(tool, "--verify", expected=1))

    def test_invalid_index_names(self):
        self.light["path"] = f"../{MARKER}.glb"
        self.mesh["path"] = f"../{MARKER}.uasset"
        self.write_indexes()
        for tool in (assets, unreal):
            self.assertIn("Invalid", self.invoke(tool, "--list", expected=1))


if __name__ == "__main__":
    unittest.main()
