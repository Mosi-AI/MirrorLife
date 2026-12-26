# SPDX-License-Identifier: Apache-2.0
"""Assemble an animated resident, its room and the original camera as one GLB.

    python examples/residents/stage.py --assets ../MirrorLife-Assets --role tea --output kitchen.glb
    python examples/residents/stage.py --assets ../MirrorLife-Assets --role court --output match.glb

Use --actor with a world-space animation exported by replay.py. A custom court
clip displays one side. The recital example contains the room and its camera.
The residence is a large model with a building shell, garden and roof.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "src"))
from residents.glb import read_glb, write_glb
from residents.motion import ResidentError

ROOMS = {
    "tea": "kitchen",
    "court": "table_tennis",
    "recital": "recital",
    "meadow": "residence",
    "flight": "residence",
    "sweep": "residence",
}


def _unit(vector):
    length = math.hypot(*vector)
    if length < 1e-8:
        raise ResidentError("invalid camera direction")
    return [v / length for v in vector]


def add_camera(doc, anchor):
    # Source world (X east, Y south, Z up) to glTF (X east, Y up, Z south).
    x, y, z = anchor["camera_m"]
    tx, ty, tz = anchor["target_m"]
    back = _unit([x - tx, z - tz, y - ty])
    right = _unit([back[2], 0, -back[0]])
    up = [back[1] * right[2], back[2] * right[0] - back[0] * right[2], -back[1] * right[0]]
    matrix = [*right, 0, *up, 0, *back, 0, x, z, y, 1]
    aspect = 16 / 9
    yfov = 2 * math.atan(math.tan(math.radians(anchor["fov_deg"]) / 2) / aspect)
    perspective = {"aspectRatio": aspect, "yfov": yfov, "znear": 0.01, "zfar": 250.0}
    cameras = doc.setdefault("cameras", [])
    doc["nodes"].append({"name": anchor["view"], "matrix": matrix, "camera": len(cameras)})
    cameras.append({"name": anchor["view"], "type": "perspective", "perspective": perspective})
    doc["scenes"][doc["scene"]]["nodes"].append(len(doc["nodes"]) - 1)


def add_actor(doc, data, path, role):
    """Copy only the actor's referenced buffers, skipping the preview table."""
    actor, buf = read_glb(path)
    metadata = actor.get("extras", {})
    if metadata.get("model", role) != role:
        raise ResidentError("actor and role do not match")
    if any(metadata.get("subtracted_origin_cm", [])):
        raise ResidentError("export your actor without --local to use the original room coordinates")
    if actor.get("textures") or actor.get("skins") or len(actor.get("animations", [])) != 1:
        raise ResidentError("expected a rigid MirrorLife animation with solid materials")
    indices = {}
    materials = {}
    nodes = {}

    def copy_accessor(i):
        if i not in indices:
            accessor = actor["accessors"][i].copy()
            view = actor["bufferViews"][accessor["bufferView"]].copy()
            start = view.get("byteOffset", 0)
            size = view["byteLength"]
            if start < 0 or size < 1 or start + size > len(buf):
                raise ResidentError("invalid actor buffer view")
            data.extend(b"\0" * (-len(data) % 4))
            view["byteOffset"] = len(data)
            data.extend(buf[start:start + size])
            accessor["bufferView"] = len(doc["bufferViews"])
            doc["bufferViews"].append(view)
            indices[i] = len(doc["accessors"])
            doc["accessors"].append(accessor)
        return indices[i]

    for i, node in enumerate(actor["nodes"]):
        if node["name"] == "Exhibition_table":
            continue
        if "children" in node or "mesh" not in node:
            raise ResidentError("actor must have one mesh per top-level node")
        primitives = []
        for p in actor["meshes"][node["mesh"]]["primitives"]:
            material = p["material"]
            if material not in materials:
                materials[material] = len(doc["materials"])
                doc["materials"].append(actor["materials"][material])
            attributes = {name: copy_accessor(a) for name, a in p["attributes"].items()}
            primitives.append({"attributes": attributes, "indices": copy_accessor(p["indices"]),
                               "material": materials[material]})
        nodes[i] = len(doc["nodes"])
        doc["nodes"].append({**node, "mesh": len(doc["meshes"])})
        doc["meshes"].append({"name": node["name"], "primitives": primitives})
        doc["scenes"][doc["scene"]]["nodes"].append(nodes[i])

    animation = actor["animations"][0]
    for sampler in animation["samplers"]:
        for key in ("input", "output"):
            sampler[key] = copy_accessor(sampler[key])
    for channel in animation["channels"]:
        target = channel["target"]
        target["node"] = nodes[target["node"]]
    doc.setdefault("animations", []).append(animation)
    doc.setdefault("extras", {})["resident"] = actor.get("extras", {})


def assemble(assets: Path, role: str, output: Path, actor: Path | None = None) -> None:
    if output.exists():
        raise ResidentError("--output already exists, choose another name")
    if role == "recital" and actor is not None:
        raise ResidentError("the recital sample provides a camera and room only")
    roles = json.loads((assets / "characters/index.json").read_bytes())["roles"]
    lookup = {r["model"] or "recital": r for r in roles}
    room = assets / "scenes" / f"{ROOMS[role]}.glb"
    doc, data = read_glb(room, limit=384 * 1024 * 1024)
    if role == "court":
        # Keep the room's parked paddle and ball in a separate reference scene.
        # Only the moving pair of paddles and the live ball enter the active scene.
        scene = doc["scenes"][doc["scene"]]
        doc["scenes"].append({"name": "Parked equipment", "nodes": scene["nodes"]})
        scene["nodes"] = [i for i in scene["nodes"] if doc["nodes"][i]["name"] not in {"RallyHand", "RallyLive"}]
    if role != "recital":
        add_actor(doc, data, actor or assets / "previews/residents" / f"{role}.glb", role)
    add_camera(doc, lookup[role]["anchor"])
    doc["asset"]["generator"] = "MirrorLife · staged resident example"
    room_metadata = doc["asset"].get("extras", {})
    if "counts" in room_metadata:
        room_metadata["source_room_counts"] = room_metadata.pop("counts")
    doc.setdefault("extras", {})["role"] = role
    write_glb(output, doc, data)


class Parser(argparse.ArgumentParser):
    hint = "missing or ambiguous arguments. Use --assets, --role and --output. See --help."

    def error(self, message):
        # Some Python versions include raw arguments here even with exit_on_error=False.
        super().error(self.hint)

    def report(self, message):
        """Show a diagnostic supplied by the application, never argparse's raw message."""
        super().error(message)


def main():
    parser = Parser(prog="stage.py", description=__doc__, exit_on_error=False,
                    formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--assets", type=Path, required=True, help="root of the MirrorLife-Assets dataset")
    parser.add_argument("--role", required=True, choices=ROOMS)
    parser.add_argument("--output", type=Path, required=True, help="new GLB file")
    parser.add_argument("--actor", type=Path, help="custom world-space GLB from replay.py")
    try:
        args, extras = parser.parse_known_args()
    except argparse.ArgumentError as exc:
        if exc.argument_name == "--role":
            parser.report("--role expects one of " + ", ".join(ROOMS))
        if exc.argument_name:
            parser.report(f"invalid or missing value for {exc.argument_name}. See --help.")
        parser.report(parser.hint)
    if extras:
        parser.report("unknown option or extra argument. See --help.")
    try:
        assemble(args.assets, args.role, args.output, args.actor)
    except OSError as exc:
        options = {args.actor: "--actor", args.output: "--output"}
        source = options.get(Path(exc.filename), "--assets") if exc.filename else "file I/O"
        reason = os.strerror(exc.errno) if exc.errno else "operation failed"
        parser.report(f"{source}: {reason}")
    except ResidentError as exc:
        parser.report(str(exc))
    except (ValueError, TypeError, LookupError, AttributeError, ArithmeticError, RuntimeError, struct.error):
        parser.report("invalid scene or animation data. Check --assets and any custom --actor.")
    print("wrote staged GLB (--output)")


if __name__ == "__main__":
    main()
