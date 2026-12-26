# SPDX-License-Identifier: Apache-2.0
"""Check static contact alignment in memory without creating or replacing project files."""

import math
from pathlib import Path
import struct
import sys

if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from static_contacts import prepare, _blocks
from world_edits import EditorError, EditorParser, World, load_json


def local(x, y, row):
    """Undo the rigid part of a planar UE world transform in centimetres."""
    yaw = math.radians(row[2])
    dx, dy = x - row[1][0] * 100, y - row[1][1] * 100
    return (dx * math.cos(yaw) + dy * math.sin(yaw),
            -dx * math.sin(yaw) + dy * math.cos(yaw))


def check_export(folder, expected, data):
    """Compare the actual export with the patch, including non-placement fields."""
    if load_json((folder / "world.json").read_bytes()) != expected:
        raise EditorError("Exported world.json does not match the patch")
    contact = folder / "rigid.bin"
    if contact.stat().st_size != len(data) or contact.read_bytes() != data:
        raise EditorError("Exported rigid.bin does not match the patch")


def verify(source, patch_file=None, paired=None):
    world = World(source)
    if (patch_file is None) != (paired is None):
        raise EditorError("Supply --patch and --paired together")
    if paired is None:
        operations = []
        for i in range(len(world.objects)):
            if world.editable(i):
                (x, y, z), (_, yaw, _), scale = world.pose(i)
                operations.append(world.operation(i, (x + 1, y, z), (0, yaw + 3, 0), scale))
        patch = world.patch(operations)
    else:
        patch = load_json(patch_file.read_bytes())
    updated, after = prepare(world, patch)
    operations = patch["operations"]
    if paired is not None:
        check_export(paired, updated, after)
    original = world.path.with_name("rigid.bin").read_bytes()
    index = load_json(Path(__file__).with_name("contact_map.json").read_bytes())
    selected = {str(op["row"]) for op in operations}
    if paired is None and selected != set(index["placements"]):
        raise EditorError("This revision does not contain the complete set of mapped placements")
    chunks = _blocks(original, index["chunks"])
    ranges, vertices, triangles = [], 0, 0
    worst = 0.0
    for key in sorted(selected):
        binding = index["placements"][key]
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
                    raise EditorError(f"Z changed for row {i}")
                worst = max(worst, math.dist(local(x, y, world.row(i)), local(u, v, updated["objects"][i])))
    previous = 0
    left, right = memoryview(original), memoryview(after)
    for start, end in sorted(ranges):
        if start < previous or left[previous:start] != right[previous:start]:
            raise EditorError("Unexpected change outside a selected vertex range")
        previous = end
    if left[previous:] != right[previous:] or worst > 0.00025:
        raise EditorError(f"Collision verification failed at a maximum discrepancy of {worst:g} cm")
    print(f"{len(operations)} placements, {vertices} vertices, {triangles} faces, "
          f"max local error {worst * 10:.6f} mm. All other bytes match.")


def main(argv=None):
    parser = EditorParser(prog="verify_contacts.py", description=__doc__)
    parser.add_argument("--world", type=Path, required=True)
    parser.add_argument("--patch", type=Path, help="Patch that produced the paired export")
    parser.add_argument("--paired", type=Path, help="Check an exported world.json and rigid.bin together")
    args = parser.parse_args(argv)
    try:
        verify(args.world, args.patch, args.paired)
    except Exception as exc:
        parser.failure(exc, args)


if __name__ == "__main__":
    main()
