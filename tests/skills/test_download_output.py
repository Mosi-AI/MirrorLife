"""Check offline diagnostics for the downloaders and the scene quick start."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
from io import BytesIO, StringIO
import json
from pathlib import Path
import struct
import subprocess
import sys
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

    def test_argument_errors_hide_values_and_unknown_flags(self):
        common = [("--out",), ("--pack",), ("--verify=" + SIGNED,), ("--list=" + SIGNED,),
                  ("--" + MARKER,), ("--" + MARKER + "=" + SIGNED,), (SIGNED,), ("--out", "--" + MARKER)]
        jobs = [("--jobs", SIGNED), ("--jobs", "9"), ("--jobs",), ("--jobs=" + SIGNED,)]
        modes = [("--index",), ("--archives",), ("--verify", "--archives", SIGNED),
                 ("--authoring",), ("--a=" + SIGNED,), ("--list", "--verify")]
        for tool, cases in ((assets, jobs), (unreal, modes)):
            for i, flags in enumerate(common + cases):
                with self.subTest(tool=tool.__name__, case=i):
                    self.assertIn("--help", self.invoke(tool, *flags, expected=2))
            self.network[tool].assert_not_called()
        self.assertFalse(self.out.exists())

    def test_io_errors(self):
        for tool in (assets, unreal):
            with patch.object(Path, "read_text", side_effect=PermissionError(MARKER)):
                self.assertIn("permissions", self.invoke(tool, "--verify", expected=1))

    def test_invalid_index_names(self):
        self.light["path"] = f"../{MARKER}.glb"
        self.mesh["path"] = f"../{MARKER}.uasset"
        self.write_indexes()
        for tool in (assets, unreal):
            self.assertIn("Invalid", self.invoke(tool, "--list", expected=1))


def tiny_scene(mesh=0):
    """One triangle in the table frame used by the public example."""
    data = struct.pack("<9f3I", 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 2)
    info = {"id": "demo", "units": "metres", "frame": "world", "bounds_m": [[0, 0, 0], [1, 1, 0]],
            "world_translation_m": [0, 0, 0], "world_rotation_xyzw": [0, 0, 0, 1],
            "table": {"surface_center_m": [24.75, -6.27, 0.56]}}
    doc = {
        "asset": {"version": "2.0", "extras": info},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": mesh, "name": "RallyPlayingSurface"}],
        "materials": [{"pbrMetallicRoughness": {}}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "material": 0, "indices": 1}]}],
        "buffers": [{"byteLength": len(data)}],
        "bufferViews": [{"buffer": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 12}],
        "accessors": [{"bufferView": 0, "type": "VEC3", "componentType": 5126, "count": 3},
                      {"bufferView": 1, "type": "SCALAR", "componentType": 5125, "count": 3}],
    }
    head = json.dumps(doc).encode()
    head += b" " * (-len(head) % 4)
    return (struct.pack("<4sIII4s", b"glTF", 2, 28 + len(head) + len(data), len(head), b"JSON")
            + head + struct.pack("<I4s", len(data), b"BIN\0") + data)


class SceneOutput(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.file = Path(work.name) / f"{MARKER} 示例.glb"

    def invoke(self, *args, expected=2):
        script = Path(__file__).resolve().parents[2] / "examples/load_scene/load_scene.py"
        result = subprocess.run([sys.executable, "-I", "-B", str(script), str(self.file), *args],
                                capture_output=True, cwd=self.file.parent, timeout=15)
        self.assertEqual(result.returncode, expected)
        text = (result.stdout + result.stderr).decode("utf-8")
        self.assertFalse(any(s in text for s in (MARKER, str(self.file.parent), "Traceback")))
        return text

    def test_errors_hide_file_options_and_embedded_values(self):
        self.assertIn("not found", self.invoke())
        self.assertIn("--world requires --node", self.invoke("--world"))
        self.assertIn("--help", self.invoke("--" + MARKER))
        self.assertIn("--rally", self.invoke("--rally", SIGNED, "0", "0"))
        self.file.write_bytes(tiny_scene(mesh=SIGNED))
        self.assertIn("GLB", self.invoke())
        self.file.write_bytes(tiny_scene())
        self.assertIn("Unknown --node", self.invoke("--node", SIGNED))
        self.assertIn("--rally", self.invoke("--rally", "nan", "0", "0"))

    def test_metric_scene_success(self):
        self.file.write_bytes(tiny_scene())
        result = json.loads(self.invoke("--list", "--node", "RallyPlayingSurface",
                                        "--rally", "0.023", "-0.9508", "0.02", expected=0))
        self.assertEqual(result["node_ids"], ["RallyPlayingSurface"])
        self.assertEqual(result["measured"]["triangles"], 1)
        self.assertEqual(result["measured"]["size_m"], [1, 1, 0])
        for value, expected in zip(result["world_point_m"], (23.7992, -6.25, 0.537), strict=True):
            self.assertAlmostEqual(value, expected)


if __name__ == "__main__":
    unittest.main()
