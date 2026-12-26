#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check reconstructed ball centres against the original MirrorLife table-tennis GLB."""

import argparse
import csv
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "load_scene"))
from load_scene import Scene, measure, rally_to_world


def covers(triangle, point):
    """Test the XZ projection of a point against a horizontal tabletop triangle."""
    def side(a, b, p):
        return (b[0] - a[0]) * (p[2] - a[2]) - (b[2] - a[2]) * (p[0] - a[0])

    a, b, c = triangle
    if abs(side(a, b, c)) < 1e-12:
        return False
    edges = side(a, b, point), side(b, c, point), side(c, a, point)
    return min(edges) >= -1e-10 or max(edges) <= 1e-10


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        yield from csv.DictReader(stream)


def check_scene(scene, frames, shots):
    if scene.info["id"] != "table_tennis" or scene.info["frame"] != "world":
        raise ValueError("Use the world-positioned scenes/table_tennis.glb")
    table = scene.info["table"]
    centre = table["surface_center_m"]
    radius = table["ball_radius_m"]
    if math.dist(centre, (24.75, -6.27, .56)) > 1e-5 or not math.isclose(radius, .020):
        raise ValueError("Unexpected table frame or ball radius")

    # Use the transformed mesh vertices, including the line markings.
    top = [tri for tri in scene.triangles("RallyPlayingSurface")
           if all(abs(p[1] - centre[1]) < 1e-6 for p in tri)]
    if not top:
        raise ValueError("No triangles at playing height")
    net = [measure(scene, node) for node in ("RallyNet", "RallyWeave")]
    high = max(part["max_m"][1] for part in net)
    if abs(high - centre[1] - table["net_height_m"]) > .001:
        raise ValueError("Net height differs from the solver by more than 1 mm")

    references = {int(row["id"]): row for row in read_csv(shots)}
    results, world = {}, []
    for row in read_csv(frames):
        event, frame = int(row["id"]), int(row["frame"])
        ref = references[event]
        seconds = float(row["t_s"])
        if not 0 <= frame <= 128 or not math.isclose(
                seconds, float(ref["duration_s"]) * frame / 128, abs_tol=1e-9):
            raise ValueError(f"Event {event} has an unexpected frame time")
        position = [float(row[field]) for field in ("x_m", "y_m", "z_m")]
        p = rally_to_world(table, position)
        path = results.setdefault(event, [])
        if len(path) != frame or row["stroke"] != ref["stroke"]:
            raise ValueError(f"Unexpected frame or stroke for event {event}")
        if path and p[0] >= path[-1][0]:
            raise ValueError(f"Expected motion toward the far side for event {event}")
        path.append(p)
        world.append((event, frame, seconds, *p))

    if not results:
        raise ValueError("No replay frames found")
    reports = []
    for event, path in results.items():
        if len(path) != 129 or not path[-1][0] < centre[0] < path[0][0]:
            raise ValueError(f"Incomplete return for event {event}")
        ref = references[event]
        target = rally_to_world(table, (float(ref["landing_x_m"]), float(ref["landing_y_m"]), 0.))
        x, y, z = path[-1]
        foot = (x, y - radius, z)
        if not all(any(covers(tri, p) for tri in top) for p in (target, foot)):
            raise ValueError(f"Event {event} misses the tabletop mesh")
        residual = math.dist(foot, target)
        if not residual < .002:
            raise ValueError(f"Event {event} ends too far from the recorded contact")

        # Interpolate at the net centre plane. The mesh maximum includes posts,
        # so this clearance can be slightly lower than the nominal solver value.
        a, b = next((a, b) for a, b in zip(path, path[1:]) if b[0] <= centre[0] < a[0])
        t = (centre[0] - a[0]) / (b[0] - a[0])
        clearance = a[1] + t * (b[1] - a[1]) - radius - high
        if not clearance > .001:
            raise ValueError(f"Event {event} fails the mesh net-height check")
        reports.append((event, x, y, z, residual, clearance))
    return reports, world


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scene", type=Path, help="scenes/table_tennis.glb")
    parser.add_argument("frames", type=Path, help="replay.csv or replay_rally --csv output")
    parser.add_argument("--shots", type=Path, default=HERE / "data" / "shots.csv")
    parser.add_argument("--world-csv", action="store_true", help="Print glTF world centres in metres")
    args = parser.parse_args()
    try:
        reports, world = check_scene(Scene(args.scene), args.frames, args.shots)
    except (OSError, ValueError, TypeError, KeyError, IndexError, csv.Error) as error:
        parser.error(str(error))
    if args.world_csv:
        writer = csv.writer(sys.stdout, lineterminator="\n")
        writer.writerow(("id", "frame", "t_s", "world_x_m", "world_y_m", "world_z_m"))
        writer.writerows(world)
    else:
        print(" ID    centre at final frame (world m)     endpoint(mm)  net(mm)")
        for event, x, y, z, residual, clearance in reports:
            print(f"{event:3d} {x:11.6f} {y:11.6f} {z:11.6f} {residual*1000:13.3f} {clearance*1000:8.3f}")
        print(f"Checked {len(reports)} return(s), {len(world)} world positions.")


if __name__ == "__main__":
    main()
