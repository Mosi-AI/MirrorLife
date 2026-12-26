# SPDX-License-Identifier: Apache-2.0
"""Small, dependency-free tests. No download or project source data required."""

import json
from pathlib import Path
import struct
import tempfile
import unittest

if __package__:
    from .metric_glb import Scene, transform
else:
    from metric_glb import Scene, transform


class SceneTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "triangle.glb"
        self.payload = struct.pack("<9f3H", 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 2)
        self.doc = {
            "asset": {"version": "2.0", "extras": {
                "units": "metres", "frame": "object_local",
                "world_translation_m": [3, 0, 0], "world_rotation_xyzw": [0, 1, 0, 0]}},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"mesh": 0, "name": "sample", "translation": [0, 0, 2], "scale": [2, 3, 1]}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1, "material": 0}]}],
            "materials": [{"pbrMetallicRoughness": {}}],
            "buffers": [{"byteLength": 42}],
            "bufferViews": [{"buffer": 0, "byteLength": 36},
                            {"buffer": 0, "byteOffset": 36, "byteLength": 6}],
            "accessors": [{"bufferView": 0, "componentType": 5126, "type": "VEC3", "count": 3},
                          {"bufferView": 1, "componentType": 5123, "type": "SCALAR", "count": 3}],
        }

    def write(self):
        head = json.dumps(self.doc).encode()
        head += b" " * (-len(head) % 4)
        data = self.payload + b"\x00" * (-len(self.payload) % 4)
        self.path.write_bytes(
            struct.pack("<4sIII4s", b"glTF", 2, 28 + len(head) + len(data), len(head), b"JSON")
            + head + struct.pack("<I4s", len(data), b"BIN\x00") + data)
        return self.path

    def test_local_and_world(self):
        scene = Scene(self.write())
        self.assertEqual(list(scene.triangles("sample")), [((0, 0, 2), (2, 0, 2), (0, 3, 2))])
        self.assertEqual(list(scene.triangles("sample", world=True)), [((3, 0, -2), (1, 0, -2), (3, 3, -2))])

    def test_rotate_after_scale(self):
        q = 2 ** -.5
        p = transform({"rotation": [0, q, 0, q], "scale": [2, 1, 1]}, [1, 0, 0])
        self.assertAlmostEqual(p[0], 0)
        self.assertAlmostEqual(p[2], -2)

    def test_truncated_chunk(self):
        original = self.write().read_bytes()
        self.path.write_bytes(original[:-1])
        with self.assertRaises(ValueError):
            Scene(self.path)

    def test_invalid_triangle_index(self):
        self.payload = self.payload[:-2] + struct.pack("<H", 3)
        with self.assertRaisesRegex(ValueError, "Out-of-range"):
            list(Scene(self.write()).triangles("sample"))

    def test_negative_reference(self):
        self.doc["nodes"][0]["mesh"] = -1
        with self.assertRaisesRegex(ValueError, "reference"):
            Scene(self.write())

    def test_oversized_view(self):
        self.doc["bufferViews"][1]["byteLength"] += 2
        with self.assertRaisesRegex(ValueError, "buffer view"):
            Scene(self.write())

    def test_external_image(self):
        self.doc["images"] = [{"uri": "missing.png"}]
        with self.assertRaisesRegex(ValueError, "embedded"):
            Scene(self.write())

    def test_bad_quaternion(self):
        self.doc["nodes"][0]["rotation"] = [0, 0, 0, 0]
        with self.assertRaisesRegex(ValueError, "unit quaternion"):
            Scene(self.write())

    def test_missing_texture(self):
        self.doc["materials"][0]["normalTexture"] = {"index": 0}
        with self.assertRaisesRegex(ValueError, "reference"):
            Scene(self.write())


if __name__ == "__main__":
    unittest.main()
