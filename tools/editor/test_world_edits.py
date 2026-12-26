# SPDX-License-Identifier: Apache-2.0
"""Standard-library tests. Fixtures describe placements, not Unreal asset payloads."""

import argparse
import copy
from pathlib import Path
import struct
import tempfile
import unittest

from static_contacts import _verify_segments, prepare
from verify_contacts import check_export, verify
from world_edits import World, add_filters, describe_row, load_json, mesh_path, write_new


class Edits(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent)
        self.addCleanup(temp.cleanup)
        self.content = Path(temp.name)
        self.src = self.content / "QilanData" / "world.json"
        self.data = {
            "format": 1,
            "unit": "metre",
            "materials": {"EmberNickel": {"style": "surface"}},
            "meshes": [
                {"name": key, "parts": ["EmberNickel"], "layer": "", "season": "", "nanite": False}
                for key in ("EmberFork", "SupperFork", "RackTumbler", "Gate")
            ],
            "objects": [
                ["EmberFork", [15.31, 9.92, 8.1847], -3.4, [1, 1, 1], ""],
                ["SupperFork", [15.65, 9.95, 8.1847], -3.4, [1, 1, 1], ""],
                ["EmberFork", [14.90, 10.62, 8.1847], 178, [1, 1, 1], ""],
                ["RackTumbler", [2, 3, 1], 10, [1, -1, -1], ""],
                ["Gate", [0, 0, 0], 0, [1, 1, 1], ""],
            ],
            "views": [{"key": "Garden", "pos": [2, 3, 1], "aim": [1, 3, 1], "fov": 60}],
            "solids": [[[15, 9, 8], [1, 1, 1], 90]],
        }
        self.data["meshes"][1]["body"] = ["SupperFork"]
        write_new(self.src, self.data)
        self.world = World(self.src)
        self.op = self.world.operation(0, [1532, 992, 818.47], [0, -0.4, 0], [1, 1, 1])

    def test_exact_pair_and_mismatches(self):
        path = self.src.with_name("rigid.bin")
        body = b"synthetic geometry"
        path.write_bytes(body)
        check_export(self.src.parent, self.data, body)
        with self.assertRaisesRegex(ValueError, "world.json"):
            check_export(self.src.parent, {}, body)
        with self.assertRaisesRegex(ValueError, "rigid.bin"):
            check_export(self.src.parent, self.data, body[:-1] + b"!")
        with self.assertRaisesRegex(ValueError, "rigid.bin"):
            check_export(self.src.parent, self.data, body + b"!")
        with self.assertRaisesRegex(ValueError, "--paired"):
            verify(self.src, self.src)

    def test_roundtrip_and_exclusive_output(self):
        original = self.src.read_bytes()
        patch = self.world.patch([self.op])
        change = self.content / "changes.json"
        write_new(change, patch, pretty=True)
        doc = self.world.apply(load_json(change.read_bytes()))
        output = self.content / "preview" / "world.json"
        write_new(output, doc)
        self.assertEqual(World(output).row(0), ["EmberFork", [15.32, 9.92, 8.1847], -0.4, [1, 1, 1], ""])
        self.assertEqual(doc["objects"][1:], self.data["objects"][1:])
        self.assertEqual(doc["solids"], self.data["solids"])
        self.assertEqual(self.world.doc, self.data)
        for path in (self.src, output, change):
            with self.assertRaises(FileExistsError):
                write_new(path, doc)
        self.assertEqual(original, self.src.read_bytes())

    def test_stale_wrong_world_and_duplicate(self):
        patch = self.world.patch([self.op])
        with self.assertRaises(ValueError):
            self.world.apply({**patch, "world_sha256": "0" * 64})
        with self.assertRaises(ValueError):
            self.world.apply({**patch, "operations": [self.op, self.op]})
        with self.assertRaises(ValueError):
            self.world.apply({**patch, "unknown": 42})
        self.src.write_bytes(self.src.read_bytes() + b"\n")
        with self.assertRaises(ValueError):
            World(self.src).apply(patch)

    def test_no_other_fields_or_untrusted_numbers(self):
        for changes in ({"row": False}, {"row": 99}, {"row": 1, "mesh": "SupperFork"},
                        {"mesh": "SupperFork"}, {"yaw_deg": 55}, {"z_m": 8.17},
                        {"x_m": 15.35}, {"x_m": True}, {"x_m": float("nan")}, {"y_m": float("inf")}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.world.patch([{**self.op, **changes}])
        for raw in (b'{"row":1,"row":2}', b'{"x_m":NaN}'):
            with self.assertRaises(ValueError):
                load_json(raw)

    def test_horizontal_and_yaw_only(self):
        for p, r, scale in (([1532, 992, 819], [0, 0, 0], [1, 1, 1]),
                            ([1532, 992, 818.47], [1, 0, 0], [1, 1, 1]),
                            ([1532, 992, 818.47], [0, 0, 0], [1, 1, -1]),
                            self.world.pose(0)):
            with self.assertRaises(ValueError):
                self.world.operation(0, p, r, scale)
        op = self.world.operation(2, [1490, 1062, 818.47], [0, -179, 0], [1, 1, 1])
        self.assertEqual(op["yaw_deg"], 181)

    def test_only_static_decor(self):
        self.assertTrue(self.world.editable(0))
        for index in (1, 3, 4):
            self.assertFalse(self.world.editable(index))
        for i, extra in enumerate(({"body": []}, {"joint": True}, {"season": "winter"},
                                   {"layer": "glass"}, {"utilityPart": "later-version"})):
            other = copy.deepcopy(self.data)
            other["meshes"][0].update(extra)
            path = self.content / f"changed{i}.json"
            write_new(path, other)
            self.assertFalse(World(path).editable(0))
        for i, other in enumerate(({**self.data, "materials": {"EmberNickel": {"style": "lamp"}}},
                                   {**self.data, "new_system": {"reference": "EmberFork"}})):
            path = self.content / f"reference{i}.json"
            write_new(path, other)
            self.assertFalse(World(path).editable(0))

    def test_aliases_and_rotation_correction(self):
        self.assertEqual(mesh_path("Gate"), "/Game/Qilan/Meshes/SM_RL_Gate.SM_RL_Gate")
        self.assertIn("SM_RL_Board", mesh_path("Board"))
        self.assertEqual(self.world.pose(3), ((200, 300, 100), (0, 10, 180), (1, 1, 1)))
        with self.assertRaises(ValueError):
            mesh_path("../Other")

    def test_row_positions_in_metres_and_yaw_in_degrees(self):
        self.world.row(0)[1][0] = 15.31409
        self.assertEqual(describe_row(self.world, 0),
                         "00000 EDIT EmberFork x_m=15.31409 y_m=9.92 z_m=8.1847 yaw_deg=-3.4")
        self.assertEqual(describe_row(self.world, 3),
                         "00003 REF  RackTumbler x_m=2 y_m=3 z_m=1 yaw_deg=10")

    def test_filters_and_budgets(self):
        parser = argparse.ArgumentParser()
        add_filters(parser)
        args = parser.parse_args(["--match", "Ember*"])
        with self.assertRaises(ValueError):
            self.world.select(args, self.content)
        fake = self.content / "Qilan" / "Meshes" / "SM_EmberFork.uasset"
        fake.parent.mkdir(parents=True)
        fake.write_bytes(b"package size stand-in")
        plan = self.world.select(args, self.content)
        self.assertEqual(plan.rows, [0, 2])
        self.assertEqual(plan.size, fake.stat().st_size)
        args.limit = 1
        with self.assertRaises(ValueError):
            self.world.select(args, self.content)
        args.box = [15, 9, 8, 16, 10, 9]
        self.assertEqual(self.world.select(args, self.content).rows, [0])
        args.mesh_mib = 0
        with self.assertRaises(ValueError):
            self.world.select(args, self.content)

    def test_contact_isolation(self):
        # Two non-intersecting triangle groups. A single shared vertex must
        # prevent an update even when every other referenced index is valid.
        block = (0, 6, 2, 15)
        groups = [(0, [0, 3, 0, 1])]
        mesh = bytes(72) + struct.pack("<6I", 0, 1, 2, 3, 4, 5)
        _verify_segments(mesh, block, groups)
        for indices in ((0, 1, 2, 2, 4, 5), (0, 1, 4, 3, 4, 5), (0, 1, 2, 3, 4, 6)):
            with self.assertRaises(ValueError):
                _verify_segments(bytes(72) + struct.pack("<6I", *indices), block, groups)
        with self.assertRaises(ValueError):
            _verify_segments(mesh, block, groups * 2)

    def test_pair_rejects_an_unindexed_world_before_reading_contacts(self):
        with self.assertRaisesRegex(ValueError, "original placements"):
            prepare(self.world, self.world.patch([self.op]))

    def test_season_and_group_partition(self):
        doc = copy.deepcopy(self.data)
        for key in ("BackSlopeTree", "RallySled"):
            doc["meshes"].append({"name": key, "layer": "", "parts": ["Test"],
                                  "season": "winter" if key == "BackSlopeTree" else ""})
            for x in (1, 2):
                doc["objects"].append([key, [x, 0, 0], 0, [1, 1, 1], ""])
        for m in doc["meshes"]:
            name = mesh_path(m["name"]).split(".")[-1]
            f = self.content / "Qilan" / "Meshes" / f"{name}.uasset"
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b"package size stand-in")
        path = self.content / "group.json"
        write_new(path, doc)
        world = World(path)
        parser = argparse.ArgumentParser()
        add_filters(parser)
        def subset(*flags):
            args = parser.parse_args(["--preset", "complete", *flags])
            return world.select(args, self.content)
        self.assertEqual(subset().omissions, {"season": 2, "replaced": 2})
        placed = subset("--season", "all", "--with-hidden")
        self.assertEqual(placed.instances, {"BackSlopeTree": [5, 6]})
        self.assertEqual(placed.actors, 8)
        self.assertEqual(subset("--season", "winter", "--group", "backdrop").rows, [5, 6])
        self.assertEqual(subset("--instances", "all").instances, {})

    def test_group_without_preset_gets_large_selection_budget(self):
        doc = copy.deepcopy(self.data)
        doc["meshes"] = doc["meshes"][:1]
        doc["objects"] = [doc["objects"][0]] * 257
        path = self.content / "many.json"
        write_new(path, doc)
        f = self.content / "Qilan" / "Meshes" / "SM_EmberFork.uasset"
        f.parent.mkdir(parents=True)
        f.write_bytes(b"package size stand-in")
        parser = argparse.ArgumentParser()
        add_filters(parser)
        world = World(path)
        selection = world.select(parser.parse_args(["--group", "rooms"]), self.content)
        self.assertEqual(selection.actors, 257)
        with self.assertRaisesRegex(ValueError, "--limit 256"):
            world.select(parser.parse_args(["--group", "rooms", "--limit", "256"]), self.content)


if __name__ == "__main__":
    unittest.main()
