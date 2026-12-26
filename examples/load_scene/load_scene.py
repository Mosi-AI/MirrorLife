#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Inspect MirrorLife .glb files, or measure one mesh using only the standard library."""

import argparse
import json
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "scene"))
from metric_glb import Scene


class SceneError(ValueError):
    """Only fixed messages without filenames or scene-provided values."""


class Parser(argparse.ArgumentParser):
    def error(self, message):
        # The original argparse diagnostic can quote a path or an option value.
        super().error("Invalid arguments. Run with --help for usage.")


def measure(scene, name, *, world=False):
    """Read actual index and vertex buffers, including the node's scale and rotation."""
    if name not in scene.nodes:
        raise SceneError("Unknown --node. Use --list to see available names.")
    lo, hi = [math.inf] * 3, [-math.inf] * 3
    count = 0
    for triangle in scene.triangles(name, world=world):
        count += 1
        for vertex in triangle:
            for i, value in enumerate(vertex):
                lo[i] = min(lo[i], value)
                hi[i] = max(hi[i], value)
    if not count:
        raise SceneError("The mesh selected by --node is empty.")
    return dict(name=name, frame="world" if world else scene.info["frame"], triangles=count, min_m=lo, max_m=hi,
                size_m=[b - a for a, b in zip(lo, hi)])


def rally_to_world(table, point):
    """Convert from the simulator's table-centred axes to glTF metre coordinates."""
    if not all(math.isfinite(v) for v in point):
        raise SceneError("--rally coordinates must be finite.")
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
            raise SceneError("--rally requires scenes/table_tennis.glb")
        result["world_point_m"] = rally_to_world(info["table"], point)
    return result


def main():
    parser = Parser(prog="load_scene.py", description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--list", action="store_true", help="List available node IDs")
    parser.add_argument("--node", help="Measure a named component from its triangles")
    parser.add_argument("--world", action="store_true",
                        help="Restore the authored placement when measuring a named node")
    parser.add_argument("--rally", nargs=3, type=float, metavar=("X", "Y", "Z"),
                        help="Transform a rally point to the room frame")
    args = parser.parse_args()
    try:
        if args.world and not args.node:
            raise SceneError("--world requires --node")
        scene = Scene(args.file)
        result = summary(scene, args.node, args.rally, world=args.world)
        if args.list:
            result["node_ids"] = list(scene.nodes)
        print(json.dumps(result, indent=2, allow_nan=False))
    except SceneError as exc:
        message = str(exc)
    except FileNotFoundError:
        message = "Scene file not found. Check the input path."
    except OSError:
        message = "Cannot read the scene. Check the file and permissions."
    except (AttributeError, TypeError, ValueError, KeyError, IndexError, OverflowError, RecursionError, struct.error):
        message = "Invalid or unsupported MirrorLife GLB data."
    else:
        return
    parser.exit(2, f"{parser.prog}: {message}\n")


if __name__ == "__main__":
    main()
