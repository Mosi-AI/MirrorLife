# SPDX-License-Identifier: Apache-2.0
"""Move verified non-articulated contacts together with their world placements.

The companion index stores locations in the source file, never mesh payloads.
The exact input collision file and each selected original pose must match.
"""

from __future__ import annotations

from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path
import struct


INDEX_DIGEST = "a514974f91fddbfcf2061563cfc145a343d0b63baa3e2314c045e936412d5cab"
PLACEMENTS_DIGEST = "d5b9deb348b28bbfea966df4b1f04e1af1f27ac4ef6b2715878949dfb569e622"


class ContactError(ValueError):
    """A contact diagnostic safe to print, with fixed text and checked row numbers."""


def _fingerprint(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def _blocks(data, count):
    # File header: uint32 magic and chunk count. Each chunk has a header,
    # float32 XYZ vertices in centimetres, then uint32 triangle indices.
    if struct.unpack_from("<II", data) != (0x514D3531, count):
        raise ContactError("Incorrect rigid contact header")
    offset = 8
    result = []
    for _ in range(count):
        vertices, faces, seasons, family = struct.unpack_from("<4I", data, offset)
        offset += 16
        result.append((offset, vertices, faces, seasons))
        offset += 12 * (vertices + faces)
    if offset != len(data):
        raise ContactError("Incorrect rigid contact payload size")
    return result


def _verify_segments(data, block, records):
    start, nv, nf, seasons = block
    if seasons != 15:
        raise ContactError("A selected contact belongs to a seasonal layer")
    vertex_tags, face_tags = bytearray(nv), bytearray(nf)
    for tag, (_, (v, n, f, count)) in enumerate(records, start=1):
        if not (0 <= v < v+n <= nv and 0 <= f < f+count <= nf):
            raise ContactError("A collision segment is outside its source chunk")
        if any(vertex_tags[v:v+n]) or any(face_tags[f:f+count]):
            raise ContactError("Overlapping contact ranges")
        vertex_tags[v:v+n] = bytes([tag]) * n
        face_tags[f:f+count] = bytes([tag]) * count
    # Faces outside the segment must not share any of its vertices.
    faces = memoryview(data)[start+12*nv:start+12*(nv+nf)]
    for tag, (a, b, c) in zip(face_tags, struct.iter_unpack("<3I", faces)):
        if max(a, b, c) >= nv or not (vertex_tags[a] == vertex_tags[b] == vertex_tags[c] == tag):
            raise ContactError("The selected contact shares vertices with another object")


def prepare(world, patch):
    """Return a new world document and contact payload. Never edits the source."""
    updated = world.apply(patch)
    mapping = json.loads(Path(__file__).with_name("contact_map.json").read_bytes())
    if _fingerprint(mapping) != INDEX_DIGEST:
        raise ContactError("Unsupported contact index revision")
    # A previous preview may have changed a different row. Checking only the
    # selected rows would silently pair those earlier edits with stale contacts.
    if _fingerprint(world.objects) != PLACEMENTS_DIGEST:
        raise ContactError("Start from the original placements and export all changes together")
    spec = world.doc.get("staticFit", {})
    if (spec.get("path") != "rigid.bin" or spec.get("bytes") != mapping["bytes"]
            or spec.get("chunks") != mapping["chunks"] or spec.get("version") != 1):
        raise ContactError("This world uses a different collision layout")
    records = defaultdict(list)
    for op in patch["operations"]:
        i = op["row"]
        binding = mapping["placements"].get(str(i))
        if (not binding or binding["mesh"] != op["mesh"] or binding["pose"] != _fingerprint(world.row(i))):
            raise ContactError(f"Row {i} must start at its original pose. Export all changes from the base map.")
        for chunk, *segment in binding["segments"]:
            records[chunk].append((i, segment))
    source = world.path.with_name("rigid.bin")
    data = bytearray(mapping["bytes"])
    with source.open("rb") as stream:
        if stream.readinto(data) != len(data) or stream.read(1):
            raise ContactError("The contact file has a different length")
    if hashlib.sha256(data).hexdigest() != mapping["rigid_sha256"]:
        raise ContactError("The contact file differs from the indexed source")
    blocks = _blocks(data, mapping["chunks"])
    for chunk, ranges in records.items():
        block = blocks[chunk]
        _verify_segments(data, block, ranges)
        for i, (first, count, _, _) in ranges:
            _, (x, y, z), yaw, _, _ = world.row(i)
            _, (tx, ty, _), target, _, _ = updated["objects"][i]
            angle = math.radians(target - yaw)
            c, s = math.cos(angle), math.sin(angle)
            for v in range(first, first + count):
                offset = block[0] + 12 * v
                vx, vy, vz = struct.unpack_from("<3f", data, offset)
                dx, dy = vx - x * 100, vy - y * 100
                if not math.hypot(dx, dy, vz - z * 100) < 100:
                    raise ContactError(f"Contact lies outside the expected footprint of row {i}")
                struct.pack_into("<2f", data, offset, tx*100 + c*dx - s*dy, ty*100 + s*dx + c*dy)
    return updated, data


def write_pair(world, patch, folder):
    """Create only two files in a fresh directory. No other project data is copied."""
    dest = Path(folder)
    if dest.exists() or dest.is_symlink():
        raise FileExistsError("Choose a new directory for the paired export")
    updated, data = prepare(world, patch)
    document = json.dumps(updated, ensure_ascii=False, allow_nan=False, separators=(",", ":")).encode()
    dest.mkdir(parents=True, exist_ok=False)
    with (dest / "rigid.bin").open("xb") as stream:
        stream.write(data)
    with (dest / "world.json").open("xb") as stream:
        stream.write(document)
    return dest
