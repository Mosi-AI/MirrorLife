import hashlib
from io import BytesIO
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from tools import download_assets as assets


class TestAssets(unittest.TestCase):
    def setUp(self):
        self.data = b"one object"
        self.item = {
            "path": "objects/one.glb", "bytes": len(self.data),
            "sha256": hashlib.sha256(self.data).hexdigest(), "packs": ["objects"],
        }
        self.index = {"schema": 1, "revision": "v0.1.0", "packs": [{"id": "objects"}],
                      "files": [self.item]}

    def test_selection(self):
        self.assertEqual(assets.select(self.index, ["all"]), [self.item])
        self.assertEqual(assets.select(self.index, ["objects", "all"]), [self.item])
        with self.assertRaises(ValueError):
            assets.select(self.index, ["typo"])

    def test_limits(self):
        for path in ("../other.glb", "C:/bad.glb", "NUL.bin", "a\\b.bin", "/outside.glb",
                     "one.glb:alt.glb", "playtest/game.zip", "playtest/one.glb", "x.exe"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.item["path"] = path
                assets.select(self.index, ["all"])

    def test_verify_and_reuse(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(assets, "urlopen") as open_url:
            root = Path(tmp).resolve()
            with self.assertRaises(ValueError):
                assets.get(root, self.item, "v0.1.0", True)
            open_url.assert_not_called()
            open_url.return_value = BytesIO(self.data)
            self.assertEqual(assets.get(root, self.item, "v0.1.0", False), "downloaded")
            self.assertEqual(assets.get(root, self.item, "v0.1.0", True), "checked")
            self.assertEqual(assets.get(root, self.item, "v0.1.0", False), "checked")
            output = root / self.item["path"]
            output.write_bytes(b"local edit")
            with self.assertRaises(ValueError):
                assets.get(root, self.item, "v0.1.0", False)
            self.assertEqual(output.read_bytes(), b"local edit")
            self.assertEqual(open_url.call_count, 1)

    def test_nested_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve() / "新建 assets"
            files = [{"path": f"materials/maps/{i}.jpg"} for i in range(3)] + [self.item]
            assets.prepare_folders(root, files)
            assets.prepare_folders(root, files)
            self.assertTrue((root / "materials/maps").is_dir())
            self.assertTrue((root / "objects").is_dir())
            self.assertFalse((root / self.item["path"]).exists())

    def test_resume_short_response(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(assets, "urlopen") as open_url:
            dest = Path(tmp) / "one.glb"
            first = BytesIO(self.data[:4])
            first.headers = {"Content-Length": "10"}
            tail = BytesIO(self.data[4:])
            tail.status = 206
            tail.headers = {"Content-Range": "bytes 4-9/10"}
            open_url.side_effect = [first, tail]
            assets.fetch("https://huggingface.co/no-network", dest, self.item)
            self.assertEqual(dest.read_bytes(), self.data)
            self.assertEqual(open_url.call_args.args[0].get_header("Range"), "bytes=4-9")

    def test_reject_misplaced_resume(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(assets, "urlopen") as open_url:
            root = Path(tmp)
            for status in (200, 206):
                first = BytesIO(self.data[:4])
                first.headers = {}
                tail = BytesIO(self.data[4:])
                tail.status = status
                tail.headers = {"Content-Range": "bytes 2-7/10"}
                open_url.side_effect = [first, tail]
                with self.assertRaises(OSError):
                    assets.fetch("https://huggingface.co/no-network", root / "one.glb", self.item)
                self.assertEqual(list(root.iterdir()), [])

    def test_bad_download(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(assets, "urlopen") as open_url:
            root = Path(tmp).resolve()
            for data in (b"short", b"bad object", self.data * 2):
                open_url.return_value = BytesIO(data)
                with self.assertRaises(OSError):
                    assets.fetch("https://huggingface.co/no-network", root / "one.glb", self.item)
                self.assertEqual(list(root.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
