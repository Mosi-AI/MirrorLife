# SPDX-License-Identifier: Apache-2.0
"""Check a local release of the HF resident dataset against the portable SDK.

    python tests/residents/check_assets.py ../MirrorLife-Assets
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "src"))
from residents import Clip
from residents.glb import read_glb


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify_hash(path, expected):
    require(hashlib.sha256(path.read_bytes()).hexdigest() == expected, f"hash mismatch for {path.name}")


def tracks(path):
    doc, data = read_glb(path)
    anim, = doc["animations"]

    def read(index, frame, size):
        accessor = doc["accessors"][index]
        view = doc["bufferViews"][accessor["bufferView"]]
        require(0 <= frame < accessor["count"], f"{path.name} has a short channel")
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        return struct.unpack_from(f"<{size}f", data, start + frame * view.get("byteStride", 4 * size))

    channels = {}
    for channel in anim["channels"]:
        target = channel["target"]
        name = doc["nodes"][target["node"]]["name"]
        channels[name, target["path"]] = anim["samplers"][channel["sampler"]]

    def sample(name, prop, frame, hz):
        sampler = channels[name, prop]
        timestamp, = read(sampler["input"], frame, 1)
        require(abs(timestamp - frame / hz) < 5e-6, f"{name} timestamp drift")
        return read(sampler["output"], frame, 4 if prop == "rotation" else 3)

    return sample


def check_preview(key, path, slots, clip, metadata):
    sample = tracks(path)
    prefix = {"court_a": "away_", "court_b": "home_"}.get(key, "")
    frames = {0, clip.frames // 2, clip.frames - 1}
    frames.update(m["frame"] for m in metadata.get("markers", []))
    if metadata["loop"]:
        frames.add(clip.frames)
    for frame in sorted(frames):
        for i, name in enumerate(slots):
            xyz, quat = clip.at(frame % clip.frames, i).gltf()
            pos = sample(prefix + name, "translation", frame, clip.hz)
            rot = sample(prefix + name, "rotation", frame, clip.hz)
            require(math.dist(pos, xyz) < 6e-6, f"{key} position mismatch at {frame}/{name}")
            dot = sum(a * b for a, b in zip(rot, quat))
            require(abs(abs(dot) - 1) < 1e-6, f"{key} rotation mismatch at {frame}/{name}")


def check_tables(root, clips):
    files = root / "motions"
    with (files / "sweep_drive.csv").open(encoding="utf-8", newline="") as f:
        cleaner = clips["sweep"]
        rows = list(csv.DictReader(f))
        require(len(rows) == cleaner.frames, "cleaner timestamps are incomplete")
        for i, row in enumerate(rows):
            pos = (float(row["x_cm"]), float(row["y_cm"]))
            require(int(row["frame"]) == i and math.dist(pos, cleaner.at(i, 0)[:2]) < 0.001,
                    f"cleaner deviates from the route at frame {i}")

    with (files / "court_objects.csv").open(encoding="utf-8", newline="") as f:
        sample = tracks(root / "previews/residents/court.glb")
        a, b = clips["court_a"], clips["court_b"]
        require((a.frames, a.hz) == (b.frames, b.hz), "court clocks differ")
        count = 0
        for i, row in enumerate(csv.DictReader(f)):
            require(int(row["frame"]) == i, "discontinuous court clock")
            for key, node in (("ball", "Ball"), ("a_center", "away_paddle"), ("b_center", "home_paddle")):
                xyz = tuple(float(row[f"{key}_{axis}_m"]) for axis in "xzy")
                got = sample(node, "translation", i, a.hz)
                require(math.dist(xyz, got) < 5e-6, f"{node} does not match frame {i}")
            count += 1
        require(count == a.frames, "incomplete court object table")


def check_assets(root):
    def load(path):
        return json.loads((root / path).read_bytes())

    roles = load("characters/index.json")["roles"]
    models = load("robots/index.json")["models"]
    catalog = load("motions/index.json")["clips"]
    require(len(roles) == 6 and len(models) == 5 and len(catalog) == 6, "incomplete collection")
    require({key for role in roles for key in role["clips"]} == set(catalog), "unassigned clip")
    for key, model in models.items():
        path = root / "robots" / f"{key}.glb"
        verify_hash(path, model["sha256"])
        doc, _ = read_glb(path)
        require([n["name"] for n in doc["nodes"]] == model["slots"], f"{key} binding mismatch")
        require((root / "previews/residents" / f"{key}.png").is_file(), f"missing {key} preview")

    clips = {}
    for key, entry in catalog.items():
        path = root / "motions" / f"{key}.bin"
        verify_hash(path, entry["sha256"])
        clip = clips[key] = Clip.read(path)
        model = models[entry["model"]]
        require(clip.parts == len(model["slots"]) == entry["parts"], f"{key} slot mismatch")
        require((clip.frames, clip.hz) == (entry["frames"], entry["hz"]), f"{key} time mismatch")
        preview = root / "previews/residents" / (entry["model"] + ".glb")
        check_preview(key, preview, model["slots"], clip, entry)
        print(f"{key:10} {clip.frames:5} frames, {clip.parts:2} slots, {clip.hz} Hz")

    check_tables(root, clips)
    print("Role records, meshes, transform streams, animation samples and controller tables agree.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    check_assets(parser.parse_args().assets)
