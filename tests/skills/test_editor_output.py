# SPDX-License-Identifier: Apache-2.0
"""Exercise both editor CLIs with one fork and one synthetic collision triangle."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
from io import StringIO
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

EDITOR = Path(__file__).resolve().parents[2] / "tools" / "editor"
with patch.object(sys, "path", [str(EDITOR), *sys.path]):
    import static_contacts
    import verify_contacts
    import world_edits

MARKER = "private_editor_fixture_73"


class EditorOutput(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent)
        self.addCleanup(work.cleanup)
        self.base = Path(work.name) / MARKER
        self.world = self.base / "QilanData" / "world.json"
        self.change = self.base / "change.json"
        self.paired = self.base / "paired"
        self.preview = self.base / "preview.json"
        self.row = ["EmberFork", [15.31, 9.92, 8.1847], -3.4, [1, 1, 1], ""]
        self.triangle = struct.pack("<6I9f3I", 0x514D3531, 1, 3, 1, 15, 0,
                                    1531, 992, 818, 1532, 992, 818, 1531, 993, 818, 0, 1, 2)
        self.doc = {
            "format": 1, "unit": "metre", "objects": [self.row],
            "materials": {"EmberNickel": {"style": "surface"}},
            "meshes": [{"name": "EmberFork", "parts": ["EmberNickel"], "layer": "",
                        "season": "", "nanite": False}],
            "views": [{"key": "Garden", "pos": [2, 3, 1], "aim": [1, 3, 1], "fov": 60}],
            "staticFit": {"path": "rigid.bin", "version": 1, "chunks": 1, "bytes": len(self.triangle)},
        }
        world_edits.write_new(self.world, self.doc)
        source = world_edits.World(self.world)
        op = source.operation(0, [1532, 992, 818.47], [0, -0.4, 0], [1, 1, 1])
        world_edits.write_new(self.change, source.patch([op]))
        mesh = self.base / "Qilan" / "Meshes" / "SM_EmberFork.uasset"
        mesh.parent.mkdir(parents=True)
        mesh.write_bytes(b"stand-in")

    def invoke(self, tool, *args, expected=0):
        output = StringIO()
        code = 0
        with redirect_stdout(output), redirect_stderr(output):
            try:
                tool.main(list(map(str, args)))
            except SystemExit as exc:
                code = exc.code
        self.assertEqual(code, expected)
        text = output.getvalue()
        self.assertFalse(any(x in text for x in (MARKER, str(self.base.parent), "Traceback")))
        return text

    def test_isolated_cli(self):
        for tool, start in (("world_edits.py", ["plan"]), ("verify_contacts.py", [])):
            cmd = [sys.executable, "-I", "-B", str(EDITOR / tool)]
            result = subprocess.run([*cmd, *start, "--world", str(self.base / "missing")],
                                    cwd=self.base, capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 2)
            self.assertIn(b"--world: file or directory not found", result.stderr)
            self.assertNotIn(MARKER.encode(), result.stdout + result.stderr)
            self.assertNotIn(b"Traceback", result.stderr)

    def test_plan_and_preview(self):
        plan = ["plan", "--world", self.world, "--rows"]
        self.assertIn("EDIT EmberFork", self.invoke(world_edits, *plan))
        preview = ["apply", "--world", self.world, "--patch", self.change, "--out", self.preview]
        self.assertIn("--out", self.invoke(world_edits, *preview))
        self.assertEqual(json.loads(self.preview.read_bytes())["objects"][0][1][0], 15.32)
        self.assertIn("already exists", self.invoke(world_edits, *preview, expected=2))

    def test_paired_export_and_verify(self):
        # Pin both validators to this fixture, without editing the published index.
        digest = static_contacts._fingerprint
        index = {"bytes": len(self.triangle), "chunks": 1,
                 "rigid_sha256": hashlib.sha256(self.triangle).hexdigest(),
                 "placements": {"0": {"mesh": "EmberFork", "pose": digest(self.row),
                                       "segments": [[0, 0, 3, 0, 1]]}}}
        world_edits.write_new(self.base / "contact_map.json", index)
        for module in (static_contacts, verify_contacts):
            mock = patch.object(module, "__file__", str(self.base / "fixture.py"))
            mock.start()
            self.addCleanup(mock.stop)
        args = ["--world", self.world, "--patch", self.change, "--paired", self.paired]
        with patch.object(static_contacts, "INDEX_DIGEST", digest(index)), \
                patch.object(static_contacts, "PLACEMENTS_DIGEST", digest([self.row])):
            self.assertIn("rigid.bin beside --world", self.invoke(verify_contacts, *args, expected=2))
            self.world.with_name("rigid.bin").write_bytes(self.triangle)
            self.assertIn("--paired", self.invoke(world_edits, "apply", *args))
            self.assertIn("3 vertices", self.invoke(verify_contacts, *args))
            self.assertIn("already exists", self.invoke(world_edits, "apply", *args, expected=2))
            (self.paired / "rigid.bin").write_bytes(b"changed")
            self.assertIn("does not match", self.invoke(verify_contacts, *args, expected=2))

    def test_arguments_and_io(self):
        for tool, start in ((world_edits, ["plan"]), (verify_contacts, [])):
            args = [*start, "--world", self.world]
            self.assertIn("--help", self.invoke(tool, *args, "--" + MARKER, self.base, expected=2))
            missing = self.invoke(tool, *start, "--world", self.base / "missing", expected=2)
            self.assertIn("--world: file or directory not found", missing)
            with patch.object(Path, "read_bytes", side_effect=PermissionError(MARKER)):
                self.assertIn("permission denied", self.invoke(tool, *args, expected=2))
            with patch.object(Path, "read_bytes", side_effect=ValueError(MARKER)):
                self.assertIn("ValueError", self.invoke(tool, *args, expected=2))
        self.assertIn("--limit", self.invoke(world_edits, "plan", "--world", self.world,
                                             "--limit", self.base, expected=2))

    def test_validation_retains_reason_without_repeating_input(self):
        plan = ["plan", "--world", self.world]
        for option in ("--match", "--view"):
            self.assertIn(option, self.invoke(world_edits, *plan, option, self.world, expected=2))
        self.assertIn("Supply --patch and --paired together", self.invoke(
            verify_contacts, "--world", self.world, "--patch", self.change, expected=2))
        change = json.loads(self.change.read_bytes())
        change["operations"][0]["x_m"] = 15.6
        self.change.write_text(json.dumps(change), encoding="utf-8")
        args = ["--world", self.world, "--patch", self.change, "--paired", self.paired]
        for tool, start in ((world_edits, ["apply"]), (verify_contacts, [])):
            self.assertIn("maximum move is 3 cm", self.invoke(tool, *start, *args, expected=2))
        self.world.write_text('{"' + MARKER + '":0,"' + MARKER + '":1}', encoding="utf-8")
        self.assertIn("Duplicate JSON field", self.invoke(world_edits, *plan, expected=2))

    def test_local_names_and_contact_errors(self):
        plan = ["plan", "--world", self.world]
        self.doc["views"][0]["key"] = str(self.base)
        self.world.write_text(json.dumps(self.doc), encoding="utf-8")
        self.assertIn("(custom)", self.invoke(world_edits, *plan, "--view", self.base))
        self.doc["meshes"][0]["name"] = self.row[0] = MARKER
        self.world.write_text(json.dumps(self.doc), encoding="utf-8")
        missing = self.invoke(world_edits, *plan, "--match", MARKER, expected=2)
        self.assertIn("Missing editor mesh. Check --content", missing)
        for reason in ("Unsupported contact index revision",
                       "Row 7 must start at its original pose. Export all changes from the base map.",
                       "Contact lies outside the expected footprint of row 7"):
            with patch.object(verify_contacts, "verify", side_effect=static_contacts.ContactError(reason)):
                self.assertIn(reason, self.invoke(verify_contacts, "--world", self.world, expected=2))


if __name__ == "__main__":
    unittest.main()
