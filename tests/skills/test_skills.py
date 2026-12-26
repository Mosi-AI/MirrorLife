"""Exercise the public skills from an unrelated working directory."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile


SKILLS = Path(__file__).resolve().parents[2] / ".agents" / "skills"
CHARACTER = SKILLS / "mirrorlife-character" / "scripts" / "character.py"
MARKER = "unlisted_example_27"


class CharacterTools(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve() / MARKER
        self.root.mkdir()

    def invoke(self, *args, code=0):
        result = subprocess.run(
            [sys.executable, "-I", "-B", str(CHARACTER), *map(str, args)],
            cwd=self.root, capture_output=True, text=True, encoding="utf-8", timeout=15,
        )
        self.assertEqual(result.returncode, code)
        self.assertNotIn(MARKER, result.stdout + result.stderr)
        self.assertNotIn(str(self.root), result.stdout + result.stderr)
        return json.loads(result.stderr if code else result.stdout)

    def test_summary_depends_on_bytes_and_not_names(self):
        folder = self.root / "models"
        folder.mkdir()
        part = folder / (MARKER + ".obj")
        part.write_bytes(b"v 0 0 0\n")
        first = self.invoke("scan", "models", "--deep")
        self.assertEqual(first["files"], 1)
        renamed = part.rename(folder / "example.obj")
        self.assertEqual(first, self.invoke("scan", folder, "--deep"))
        renamed.write_bytes(b"v 0 1 0\n")
        self.assertNotEqual(first, self.invoke("scan", folder, "--deep"))

    def test_native_and_diff_hide_fields(self):
        def project(filename, weight):
            with zipfile.ZipFile(self.root / filename, "x") as archive:
                archive.writestr("project.json", json.dumps({MARKER: [weight, MARKER]}))
        project("one.humanoit", 0)
        project("two.humanoit", 1)
        self.assertEqual(self.invoke("native", "one.humanoit")["leaves"], 2)
        self.assertTrue(self.invoke("diff", "one.humanoit", "one.humanoit")["equal"])
        self.assertFalse(self.invoke("diff", "one.humanoit", "two.humanoit")["equal"])

    def test_reject_invalid_packages_without_printing_paths(self):
        bad = self.root / (MARKER + ".humanoit")
        with zipfile.ZipFile(bad, "x") as archive:
            archive.writestr("project.json", "{}")
            archive.writestr("../" + MARKER, "unrelated")
        self.assertIn("error", self.invoke("native", bad, code=2))
        self.assertIn("error", self.invoke("scan", self.root / "absent", code=2))
        self.assertEqual(list(self.root.iterdir()), [bad])


class LightingTools(unittest.TestCase):
    def test_shared_report_only_publishes_numbered_views(self):
        try:
            from PIL import Image, PngImagePlugin
        except ImportError:
            self.skipTest("Install Pillow to check the optional lighting tool")
        tool = SKILLS / "mirrorlife-lighting/scripts/compare_views.py"
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            for sub in ("before", "after"):
                location = root / sub
                location.mkdir()
                meta = PngImagePlugin.PngInfo()
                meta.add_text("Comment", MARKER)
                Image.new("RGB", (8, 8), "white").save(location / (MARKER + ".png"), pnginfo=meta)
            args = [sys.executable, "-I", "-B", str(tool), "before", "after",
                    "--roi", MARKER, "0", "0", "4", "4", "--share", "review"]
            result = subprocess.run(args, cwd=root, capture_output=True, timeout=15)
            self.assertEqual(result.returncode, 0)
            review = root / "review"
            self.assertNotIn(MARKER.encode(), result.stdout + result.stderr)
            self.assertEqual(json.loads(result.stdout), json.loads((review / "metrics.json").read_bytes()))
            self.assertTrue((review / "index.html").is_file())
            images = sorted(review.rglob("*.png"))
            self.assertEqual(len(images), 2)
            for p in review.rglob("*"):
                self.assertNotIn(MARKER, p.name)
                if p.is_file():
                    self.assertNotIn(MARKER.encode(), p.read_bytes())
            for p in images:
                with Image.open(p) as im:
                    self.assertEqual(im.getpixel((1, 1)), (255, 255, 255))
                    self.assertNotIn("Comment", im.info)
            retry = subprocess.run(args, cwd=root, capture_output=True, timeout=15)
            self.assertEqual(retry.returncode, 2)


if __name__ == "__main__":
    unittest.main()
