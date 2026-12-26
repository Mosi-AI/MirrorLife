# SPDX-License-Identifier: Apache-2.0
"""Bind a MirrorLife motion to the flat nodes of a static resident GLB."""

from __future__ import annotations

import json
import math
import struct
from pathlib import Path
from typing import Sequence

from .motion import Clip, ResidentError


def read_glb(path: Path, *, limit: int = 128 * 1024 * 1024) -> tuple[dict, bytearray]:
    """Load one JSON chunk and one embedded binary buffer from a MirrorLife GLB."""
    with path.open("rb") as source:
        header = source.read(20)
        if len(header) != 20:
            raise ResidentError("truncated GLB")
        magic, version, size, json_size, label = struct.unpack("<4sIII4s", header)
        if (magic, version, label) != (b"glTF", 2, b"JSON") or json_size % 4:
            raise ResidentError("expected a glTF 2.0 binary model")
        if size != path.stat().st_size or size > limit or json_size + 28 > size:
            raise ResidentError("invalid model length")
        doc = json.loads(source.read(json_size))
        binary_size, kind = struct.unpack("<I4s", source.read(8))
        if kind != b"BIN\0" or binary_size % 4 or json_size + 28 + binary_size != size:
            raise ResidentError("expected a single embedded buffer")
        data = bytearray(binary_size)
        if source.readinto(data) != binary_size:
            raise ResidentError("truncated GLB buffer")
    if doc.get("buffers") != [{"byteLength": len(data)}]:
        raise ResidentError("expected one aligned internal buffer")
    return doc, data


def _read_model(path: Path, slots: Sequence[str]) -> tuple[dict, bytearray]:
    doc, data = read_glb(path)
    if doc.get("animations"):
        raise ResidentError("expected an unanimated MirrorLife resident")
    nodes = doc.get("nodes", [])
    if [node.get("name") for node in nodes] != list(slots):
        raise ResidentError("model slot names or order do not match this motion")
    if any("matrix" in node or "children" in node or "skin" in node for node in nodes):
        raise ResidentError("expected independent rigid nodes")
    return doc, data


def write_glb(path: Path, doc: dict, data: bytearray) -> None:
    """Write a self-contained GLB with one binary buffer."""
    data.extend(b"\0" * (-len(data) % 4))
    doc["buffers"][0]["byteLength"] = len(data)
    encoded = json.dumps(doc, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()
    encoded += b" " * (-len(encoded) % 4)
    total = 28 + len(encoded) + len(data)
    with path.open("wb") as out:
        out.write(struct.pack("<4sIII4s", b"glTF", 2, total, len(encoded), b"JSON"))
        out.write(encoded)
        out.write(struct.pack("<I4s", len(data), b"BIN\0"))
        out.write(data)


def animate(
    model: Path | str,
    clip: Clip,
    slots: Sequence[str],
    output: Path | str,
    *,
    origin_cm: Sequence[float] = (0.0, 0.0, 0.0),
    close_loop: bool = False,
) -> None:
    """Embed one rigid animation, optionally appending frame zero at the loop seam.

    Keep the default origin for the complete house. For a standalone preview,
    subtract the first frame's root position, expressed in source centimetres.
    """
    if len(slots) != clip.parts or len(set(slots)) != clip.parts:
        raise ResidentError("motion requires one unique slot name per part")
    if Path(model).resolve() == Path(output).resolve():
        raise ResidentError("choose a new file for the animation")
    doc, buf = _read_model(Path(model), slots)
    animation = {"name": Path(model).stem, "channels": [], "samplers": []}
    frames = clip.frames + int(close_loop)

    def add(block: bytearray, kind: str) -> int:
        view = {"buffer": 0, "byteOffset": len(buf), "byteLength": len(block)}
        buf.extend(block)
        accessor = {
            "bufferView": len(doc["bufferViews"]),
            "componentType": 5126,
            "count": frames,
            "type": kind,
        }
        doc["bufferViews"].append(view)
        doc["accessors"].append(accessor)
        return len(doc["accessors"]) - 1

    times = bytearray()
    for frame in range(frames):
        times.extend(struct.pack("<f", frame / clip.hz))
    time_id = add(times, "SCALAR")
    doc["accessors"][time_id].update(min=[0.0], max=[struct.unpack_from("<f", times, -4)[0]])
    x, y, z = origin_cm
    if not all(math.isfinite(v) for v in origin_cm):
        raise ResidentError("expected a finite animation origin")
    doc.setdefault("extras", {})["subtracted_origin_cm"] = [x, y, z]
    offset = (x / 100, z / 100, y / 100)
    for slot, node in enumerate(doc["nodes"]):
        translations, rotations = bytearray(), bytearray()
        previous = None
        for frame in range(frames):
            p, q = clip.at(frame % clip.frames, slot).gltf()
            p = tuple(a - b for a, b in zip(p, offset))
            # q and -q specify the same rotation. Choose a continuous sequence.
            if previous and sum(a * b for a, b in zip(previous, q)) < 0:
                q = tuple(-v for v in q)
            previous = q
            if frame == 0:
                node.update(translation=p, rotation=q)
            translations.extend(struct.pack("<3f", *p))
            rotations.extend(struct.pack("<4f", *q))
        for prop, block, kind in (("translation", translations, "VEC3"), ("rotation", rotations, "VEC4")):
            target = {"node": slot, "path": prop}
            sampler = {"input": time_id, "output": add(block, kind), "interpolation": "LINEAR"}
            animation["channels"].append({"sampler": len(animation["samplers"]), "target": target})
            animation["samplers"].append(sampler)

    doc["animations"] = [animation]
    write_glb(Path(output), doc, buf)
