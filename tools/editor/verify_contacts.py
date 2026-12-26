# SPDX-License-Identifier: Apache-2.0
"""Check static contact alignment in memory without creating or replacing project files."""

import argparse
import math
from pathlib import Path
import struct

from static_contacts import prepare, _blocks
from world_edits import World, load_json


def local(x, y, row):
    """Undo the rigid part of a planar UE world transform in centimetres."""
    yaw = math.radians(row[2])
    dx, dy = x - row[1][0] * 100, y - row[1][1] * 100
    return (dx * math.cos(yaw) + dy * math.sin(yaw),
            -dx * math.sin(yaw) + dy * math.cos(yaw))


def test_all(source):
    world = World(source)
    operations = []
    for i in range(len(world.objects)):
        if world.editable(i):
            (x, y, z), (_, yaw, _), scale = world.pose(i)
            operations.append(world.operation(i, (x + 1, y, z), (0, yaw + 3, 0), scale))
    updated, after = prepare(world, world.patch(operations))
    original = world.path.with_name("rigid.bin").read_bytes()
    index = load_json(Path(__file__).with_name("contact_map.json").read_bytes())
    if {str(op["row"]) for op in operations} != set(index["placements"]):
        raise ValueError("This revision does not contain the complete set of mapped placements")
    chunks = _blocks(original, index["chunks"])
    ranges, vertices, triangles = [], 0, 0
    worst = 0.0
    for key, binding in index["placements"].items():
        i = int(key)
        for chunk, vertex, count, _, faces in binding["segments"]:
            start = chunks[chunk][0] + vertex * 12
            end = start + count * 12
            ranges.append((start, end))
            vertices += count
            triangles += faces
            for offset in range(start, end, 12):
                x, y, z = struct.unpack_from("<3f", original, offset)
                u, v, w = struct.unpack_from("<3f", after, offset)
                if z != w:
                    raise ValueError(f"Z changed for row {i}")
                worst = max(worst, math.dist(local(x, y, world.row(i)), local(u, v, updated["objects"][i])))
    previous = 0
    left, right = memoryview(original), memoryview(after)
    for start, end in sorted(ranges):
        if start < previous or left[previous:start] != right[previous:start]:
            raise ValueError("Unexpected change outside a selected vertex range")
        previous = end
    if left[previous:] != right[previous:] or worst > 0.00025:
        raise ValueError(f"Collision verification failed at a maximum discrepancy of {worst:g} cm")
    print(f"{len(operations)} placements, {vertices} vertices, {triangles} faces, "
          f"max local error {worst * 10:.6f} mm. All other bytes match.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--world", type=Path, required=True)
    test_all(parser.parse_args().world)
