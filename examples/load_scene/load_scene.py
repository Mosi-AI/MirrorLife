#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Inspect MirrorLife .glb files, or measure one mesh using only the standard library."""

import argparse
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "scene"))
from metric_glb import Scene


def measure(scene, name, *, world=False):
    """Read actual index and vertex buffers, including the node's scale and rotation."""
    if name not in scene.nodes:
        raise ValueError(f"Unknown node {name!r}. Use --list to see available names.")
    lo, hi = [math.inf] * 3, [-math.inf] * 3
    count = 0
    for triangle in scene.triangles(name, world=world):
        count += 1
        for vertex in triangle:
            for i, value in enumerate(vertex):
                lo[i] = min(lo[i], value)
                hi[i] = max(hi[i], value)
    if not count:
        raise ValueError(f"Empty mesh {name}")
    return dict(name=name, frame="world" if world else scene.info["frame"], triangles=count, min_m=lo, max_m=hi,
                size_m=[b - a for a, b in zip(lo, hi)])


def rally_to_world(table, point):
    """Convert from the simulator's table-centred axes to glTF metre coordinates."""
    if not all(math.isfinite(v) for v in point):
        raise ValueError("Rally coordinates must be finite")
    x, y, z = point
    east, up, south = table["surface_center_m"]
    return [east + y, up + z, south - x]


def summary(scene, node=None, point=None, *, world=False):
    info = scene.info
    result = {key: info[key] for key in ("id", "frame", "units", "bounds_m")}
    result.update(nodes=len(scene.nodes), materials=len(scene.doc["materials"]))
    if "cameras" in info:
        result["views"] = [c["id"] for c in info["cameras"]]
    if info["frame"] == "object_local":
        result.update(world_translation_m=info["world_translation_m"],
                      world_rotation_xyzw=info["world_rotation_xyzw"])
    if "physics" in info:
        p = info["physics"]
        result.update(mass_kg=p["mass_kg"], collision=p["model"])
    if node:
        result["measured"] = measure(scene, node, world=world)
    if point is not None:
        if "table" not in info:
            raise ValueError("--rally requires scenes/table_tennis.glb")
        result["world_point_m"] = rally_to_world(info["table"], point)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--list", action="store_true", help="List available node IDs")
    parser.add_argument("--node", help="Measure a named component from its triangles")
    parser.add_argument("--world", action="store_true",
                        help="Restore the authored placement when measuring a named node")
    parser.add_argument("--rally", nargs=3, type=float, metavar=("X", "Y", "Z"),
                        help="Transform a rally point to the room frame")
    args = parser.parse_args()
    if args.world and not args.node:
        parser.error("--world requires --node")
    try:
        scene = Scene(args.file)
        result = summary(scene, args.node, args.rally, world=args.world)
        if args.list:
            result["node_ids"] = list(scene.nodes)
        print(json.dumps(result, indent=2, allow_nan=False))
    except (OSError, TypeError, ValueError, KeyError, IndexError) as exc:
        parser.error(f"{args.file}: {exc}")


if __name__ == "__main__":
    main()
