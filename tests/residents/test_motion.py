# SPDX-License-Identifier: Apache-2.0
"""Self-contained reader, interpolation and GLB export regression tests."""

from __future__ import annotations

import json
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "src"))
from residents import Clip, Pose, animate
from residents.glb import read_glb, write_glb

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "examples/residents"))
from stage import add_actor, add_camera

START = Pose(100, 200, 300, 0, 0, 0, 1)
END = Pose(300, 600, 900, 0, 0, 1, 0)


def triangle(path: Path) -> None:
    """A small static, single-node model with the same convention as the release."""
    buf = struct.pack("<9f", 0, 0, 0, 1, 0, 0, 0, 1, 0)
    doc = {
        "asset": {"version": "2.0"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "body", "mesh": 0}],
        "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
        "buffers": [{"byteLength": len(buf)}],
        "bufferViews": [{"buffer": 0, "byteLength": len(buf)}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "type": "VEC3", "count": 3,
             "min": [0, 0, 0], "max": [1, 1, 0]}
        ],
    }
    data = json.dumps(doc).encode("utf-8")
    data += b" " * (-len(data) % 4)
    path.write_bytes(
        struct.pack("<4sIII4s", b"glTF", 2, 28 + len(data) + len(buf), len(data), b"JSON")
        + data + struct.pack("<I4s", len(buf), b"BIN\0") + buf
    )


class MotionTest(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.clip = Clip.from_frames([[START], [END]], hz=2)

    def test_frame_order_and_roundtrip(self) -> None:
        raw = self.folder / "motion.bin"
        editable = self.folder / "motion.csv"
        output = self.folder / "edited.bin"
        clip = Clip.from_frames([[START, END], [END, START]], hz=60)
        clip.write(raw)
        self.assertEqual(raw.read_bytes()[:16], struct.pack("<4sIII", b"RLC1", 2, 2, 60))
        loaded = Clip.read(raw)
        self.assertEqual(loaded.at(1, 0), END)
        self.assertEqual(loaded.frame(0), (START, END))
        loaded.to_csv(editable)
        Clip.from_csv(editable, parts=2, hz=60).write(output)
        self.assertEqual(raw.read_bytes(), output.read_bytes())
        editable.write_text(editable.read_text().replace("0,1,300", "0,0,300"))
        with self.assertRaisesRegex(ValueError, "frame or slot"):
            Clip.from_csv(editable, parts=2, hz=60)

    def test_edit_csv(self) -> None:
        path = self.folder / "motion.csv"
        self.clip.to_csv(path)
        path.write_text(path.read_text().replace("100,200,300", "150.25,200,300"))
        edited = Clip.from_csv(path, parts=1, hz=2)
        self.assertEqual(edited.at(0, 0).x, 150.25)
        self.assertEqual(self.clip.at(0, 0).x, 100)

    def test_interpolation_and_loop_wrap(self) -> None:
        self.assertEqual(self.clip.last_time, 0.5)
        self.assertEqual(self.clip.period, 1.0)
        self.assertEqual(self.clip.sample(-1), (START,))
        self.assertEqual(self.clip.sample(1), (END,))
        self.assertEqual(self.clip.sample(1, loop=True), (START,))
        mid = self.clip.sample(0.25)[0]
        self.assertEqual(mid[:3], (200, 400, 600))
        self.assertAlmostEqual(mid.qz, math.sqrt(0.5))
        self.assertAlmostEqual(mid.qw, math.sqrt(0.5))
        self.assertEqual(self.clip.sample(-0.25, loop=True)[0], mid)

    def test_shortest_arc(self) -> None:
        opposite = START._replace(qw=-1)
        clip = Clip.from_frames([[START], [opposite]], hz=1)
        self.assertEqual(clip.sample(0.5)[0], START)
        a = Pose(0, 0, 0, 0, 0, 0.5, math.sqrt(0.75))
        b = Pose(0, 0, 0, 0, 0, -math.sqrt(0.75), -0.5)
        self.assertAlmostEqual(Clip.from_frames([[a], [b]], 1).sample(0.5)[0].qz, math.sqrt(0.5))

    def test_bad_binary_and_transform(self) -> None:
        path = self.folder / "bad.bin"
        self.clip.write(path)
        valid = path.read_bytes()
        for payload in (valid[:5], b"FAKE" + valid[4:], valid[:-1], valid + b"X",
                        struct.pack("<4sIII", b"RLC1", 20, 2**32 - 1, 60)):
            with self.subTest(length=len(payload)):
                path.write_bytes(payload)
                with self.assertRaises(ValueError):
                    Clip.read(path)
        for pose in (START._replace(qw=0), START._replace(y=math.nan), START._replace(qx=math.inf)):
            with self.assertRaises(ValueError):
                Clip.from_frames([[pose]], 60)
        with self.assertRaises(ValueError):
            Clip.from_frames([[START], [START, END]], 60)
        with self.assertRaises(IndexError):
            self.clip.at(0, -1)
        with self.assertRaises(ValueError):
            self.clip.sample(math.nan)

    def test_glb_origin_basis_and_seam(self) -> None:
        self.assertEqual(START.gltf(), ((1, 3, 2), (0, 0, 0, 1)))
        self.assertEqual(END.gltf(), ((3, 9, 6), (0, -1, 0, 0)))
        model = self.folder / "body.glb"
        out = self.folder / "animated.glb"
        triangle(model)
        animate(model, self.clip, ["body"], out, origin_cm=START[:3], close_loop=True)
        raw = out.read_bytes()
        magic, version, size, n = struct.unpack_from("<4sIII", raw)
        self.assertEqual((magic, version, size), (b"glTF", 2, len(raw)))
        doc = json.loads(raw[20:20 + n])
        self.assertEqual(doc["nodes"][0]["translation"], [0, 0, 0])
        self.assertEqual(doc["buffers"][0]["byteLength"], len(raw) - 28 - n)
        anim = doc["animations"][0]
        self.assertEqual(len(anim["channels"]), 2)
        view = doc["bufferViews"][doc["accessors"][anim["samplers"][0]["output"]]["bufferView"]]
        self.assertEqual(struct.unpack_from("<9f", raw, 28 + n + view["byteOffset"]),
                         (0, 0, 0, 2, 6, 4, 0, 0, 0))

    def test_reject_wrong_glb_binding(self) -> None:
        model = self.folder / "body.glb"
        out = self.folder / "animated.glb"
        triangle(model)
        with self.assertRaises(ValueError):
            animate(model, self.clip, ["different"], out)
        with self.assertRaises(ValueError):
            animate(model, self.clip, ["body"], model)
        self.assertFalse(out.exists())

    def test_staged_camera_basis(self) -> None:
        doc = {"scene": 0, "scenes": [{"nodes": []}], "nodes": []}
        anchor = {
            "camera_m": [0, 0, 3],
            "target_m": [2, 1, 1],
            "view": "kitchen",
            "fov_deg": 60,
        }
        add_camera(doc, anchor)
        matrix = doc["nodes"][0]["matrix"]
        self.assertEqual(matrix[12:16], [0, 3, 0, 1])
        self.assertEqual(doc["scenes"][0]["nodes"], [0])
        axes = [matrix[i:i + 3] for i in (0, 4, 8)]
        for i, a in enumerate(axes):
            for j, b in enumerate(axes):
                self.assertAlmostEqual(sum(x * y for x, y in zip(a, b)), float(i == j))
        self.assertEqual(axes[2], [-2 / 3, 2 / 3, -1 / 3])
        self.assertGreater(axes[1][1], 0)  # camera is upright

    def test_staged_actor_uses_remapped_buffers(self) -> None:
        model = self.folder / "body.glb"
        actor = self.folder / "actor.glb"
        local = self.folder / "local.glb"
        triangle(model)
        doc, data = read_glb(model)
        doc["materials"] = [{"name": "paint"}]
        doc["meshes"][0]["primitives"][0].update(indices=1, material=0)
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": 6})
        doc["accessors"].append({"bufferView": 1, "componentType": 5123, "count": 3, "type": "SCALAR"})
        data.extend(struct.pack("<3H", 0, 1, 2))
        doc["extras"] = {"model": "tea"}
        write_glb(model, doc, data)
        animate(model, self.clip, ["body"], actor)
        animate(model, self.clip, ["body"], local, origin_cm=START[:3])
        with self.assertRaisesRegex(ValueError, "without --local"):
            add_actor(doc, data, local, "tea")
        with self.assertRaisesRegex(ValueError, "do not match"):
            add_actor(doc, data, actor, "flight")
        add_actor(doc, data, actor, "tea")
        self.assertEqual(doc["scenes"][0]["nodes"], [0, 1])
        target = doc["animations"][0]["channels"][0]["target"]
        self.assertEqual(target, {"node": 1, "path": "translation"})
        self.assertEqual(doc["meshes"][1]["primitives"][0]["material"], 1)
        source = doc["animations"][0]["samplers"][0]["output"]
        view = doc["bufferViews"][doc["accessors"][source]["bufferView"]]
        self.assertEqual(struct.unpack_from("<3f", data, view["byteOffset"]), (1, 3, 2))


if __name__ == "__main__":
    unittest.main()
