# SPDX-License-Identifier: Apache-2.0
"""Read the static, indexed triangle profile used by MirrorLife scenes and objects.

The file stays local. Every buffer and image must be embedded in the GLB.
For general glTF features such as skinning and animation, use a full importer.
"""
from __future__ import annotations

import json
import math
from numbers import Real
import struct
from pathlib import Path


def _index(items, index):
    if type(index) is not int or not 0 <= index < len(items):
        raise ValueError(f"Invalid glTF reference {index!r}")
    return items[index]


def _chunk(stream, expected, remaining, limit):
    header = stream.read(8)
    if len(header) != 8:
        raise ValueError("Missing GLB chunk header")
    size, kind = struct.unpack("<I4s", header)
    if kind != expected or size % 4 or not 0 < size <= min(remaining - 8, limit):
        raise ValueError(f"Invalid {expected!r} chunk")
    payload = stream.read(size)
    if len(payload) != size:
        raise ValueError("Truncated GLB")
    return payload


def _vector(values, count):
    if (len(values) != count
            or not all(isinstance(v, Real) and not isinstance(v, bool) and math.isfinite(v) for v in values)):
        raise ValueError("Invalid transform or coordinate")
    return values


def _natural(number):
    return type(number) is int and number >= 0


def transform(node, point):
    """Apply glTF scale, quaternion (xyzw), then translation in metres."""
    scale = _vector(node.get("scale", (1, 1, 1)), 3)
    x, y, z, w = _vector(node.get("rotation", (0, 0, 0, 1)), 4)
    tx, ty, tz = _vector(node.get("translation", (0, 0, 0)), 3)
    if abs(x*x + y*y + z*z + w*w - 1) > 1e-5:
        raise ValueError("Expected a unit quaternion")
    a, b, c = (p * s for p, s in zip(_vector(point, 3), scale))
    u, v, t = 2 * (y*c - z*b), 2 * (z*a - x*c), 2 * (x*b - y*a)
    return (a + w*u + y*t - z*v + tx,
            b + w*v + z*u - x*t + ty,
            c + w*t + x*v - y*u + tz)


class Scene:
    """A MirrorLife GLB file. Accessor bytes are read-only views over the BIN chunk."""

    def __init__(self, filename):
        self.path = Path(filename)
        total = self.path.stat().st_size
        with self.path.open("rb") as stream:
            if total < 28 or struct.unpack("<4sII", stream.read(12)) != (b"glTF", 2, total):
                raise ValueError("Expected a complete binary glTF 2.0 file")
            head = _chunk(stream, b"JSON", total - 12, 32 * 1024**2)
            self.doc = json.loads(head)
            rest = total - stream.tell()
            self._data = memoryview(_chunk(stream, b"BIN\x00", rest, 1024**3))
            if stream.tell() != total:
                raise ValueError("Unexpected trailing data")

        d = self.doc
        if (d["asset"]["version"] != "2.0" or d.get("extensionsRequired")
                or d.get("animations") or d.get("skins")):
            raise ValueError("Only standard glTF 2.0 materials and geometry are supported")
        if len(d["buffers"]) != 1 or "uri" in d["buffers"][0]:
            raise ValueError("Expected one embedded buffer")
        self._size = d["buffers"][0]["byteLength"]
        if not _natural(self._size) or not 0 <= len(self._data) - self._size <= 3:
            raise ValueError("Buffer size mismatch")
        self.info = d["asset"]["extras"]
        if self.info.get("units") != "metres" or self.info.get("frame") not in ("world", "object_local"):
            raise ValueError("Expected a MirrorLife scene or object with a metric frame")
        self.world_from_file((0, 0, 0))
        for image in d.get("images", []):
            if "uri" in image or image["mimeType"] not in ("image/jpeg", "image/png"):
                raise ValueError("Expected embedded JPEG or PNG images")
            self.view(image["bufferView"])
        textures = d.get("textures", [])
        for texture in textures:
            _index(d["images"], texture["source"])
        for material in d["materials"]:
            pbr = material["pbrMetallicRoughness"]
            for group, channel in ((pbr, "baseColorTexture"), (pbr, "metallicRoughnessTexture"),
                                   (material, "normalTexture"), (material, "occlusionTexture")):
                if channel in group:
                    _index(textures, group[channel]["index"])
        self.nodes = {}
        for index in _index(d["scenes"], d["scene"])["nodes"]:
            node = _index(d["nodes"], index)
            if node.get("children") or "matrix" in node or "skin" in node:
                raise ValueError("Expected flat, unskinned TRS nodes")
            if not node["name"] or node["name"] in self.nodes:
                raise ValueError("Missing or duplicate node name")
            transform(node, (0, 0, 0))
            self.nodes[node["name"]] = node
            _index(d["meshes"], node["mesh"])
        if not self.nodes:
            raise ValueError("Empty scene")
        for mesh in d["meshes"]:
            if not mesh["primitives"]:
                raise ValueError("Empty mesh")
            for part in mesh["primitives"]:
                if part.get("mode", 4) != 4 or part.get("targets"):
                    raise ValueError("Expected indexed triangles")
                _index(d["materials"], part["material"])
                attrs = part["attributes"]
                _, pos = self.attribute(attrs["POSITION"], "VEC3")
                for key, kind in (("NORMAL", "VEC3"), ("TANGENT", "VEC4"), ("TEXCOORD_0", "VEC2")):
                    if key in attrs and self.attribute(attrs[key], kind)[1]["count"] != pos["count"]:
                        raise ValueError(f"Inconsistent {key} count")
                _, indices = self.attribute(part["indices"], "SCALAR")
                if indices["count"] % 3:
                    raise ValueError("Incomplete triangle")

    def world_from_file(self, point):
        """Restore an object's authored placement. Scene coordinates are already world-space."""
        return transform({"translation": self.info["world_translation_m"],
                          "rotation": self.info["world_rotation_xyzw"]}, point)

    def view(self, index):
        row = _index(self.doc["bufferViews"], index)
        start, size = row.get("byteOffset", 0), row["byteLength"]
        if (not _natural(start) or not _natural(size) or not size or row["buffer"] != 0
                or "byteStride" in row or start % 4 or start + size > self._size):
            raise ValueError("Invalid or interleaved buffer view")
        return self._data[start:start + size]

    def attribute(self, index, kind):
        row = _index(self.doc["accessors"], index)
        if row["type"] != kind or row.get("byteOffset", 0) or "sparse" in row:
            raise ValueError(f"Expected a packed {kind} accessor")
        widths = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
        sizes = {5123: 2, 5125: 4} if kind == "SCALAR" else {5126: 4}
        data = self.view(row["bufferView"])
        width = sizes.get(row["componentType"], 0) * widths[kind]
        if not width or not _natural(row["count"]) or len(data) != row["count"] * width:
            raise ValueError("Accessor length or component type mismatch")
        return data, row

    def parts(self, name):
        return self.doc["meshes"][self.nodes[name]["mesh"]]["primitives"]

    def triangles(self, name, *, world=False):
        """Yield XYZ triangles after the node transform, optionally restoring world placement."""
        node = self.nodes[name]
        for part in self.parts(name):
            pos, vertices = self.attribute(part["attributes"]["POSITION"], "VEC3")
            data, indices = self.attribute(part["indices"], "SCALAR")
            fmt = "<3H" if indices["componentType"] == 5123 else "<3I"
            for tri in struct.iter_unpack(fmt, data):
                if max(tri) >= vertices["count"]:
                    raise ValueError(f"Out-of-range index on {name}")
                points = tuple(transform(node, struct.unpack_from("<3f", pos, i * 12)) for i in tri)
                yield tuple(self.world_from_file(p) for p in points) if world else points
