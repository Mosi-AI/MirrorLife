#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check a local MirrorLife scene pack. NumPy is required. Add usd-core for --usd."""

import argparse
from hashlib import sha256
import json
from pathlib import Path

import numpy as np

if __package__:
    from .metric_glb import Scene, transform
else:
    from metric_glb import Scene, transform


def require(test, message):
    if not test:
        raise ValueError(message)


def close(a, b, message, tolerance=1e-5):
    require(np.shape(a) == np.shape(b) and np.allclose(a, b, rtol=0, atol=tolerance), message)


def checked(root, record):
    """Resolve a repository-relative asset and check its size and contents."""
    path = (root / record["path"]).resolve()
    require(path.is_relative_to(root), f"Path outside pack: {path}")
    require(path.stat().st_size == record["bytes"], f"Incorrect byte length: {path}")
    digest = sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(block)
    require(digest.hexdigest() == record["sha256"], f"SHA-256 mismatch: {path}")
    return path


def read_array(scene, index, kind):
    data, desc = scene.attribute(index, kind)
    fmt = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[desc["componentType"]]
    a = np.frombuffer(data, dtype=fmt).reshape(desc["count"], -1)
    require(np.isfinite(a).all(), f"Non-finite values in accessor {index}")
    return a


def check_shapes(scene, record):
    components = {c["id"]: c for c in record.get("components", [])}
    if components:
        require(set(components) == set(scene.nodes), "Scene component list mismatch")
    else:
        require(record["nodes"] == list(scene.nodes), "Object node list mismatch")
    low, high = np.full(3, np.inf), np.full(3, -np.inf)
    hinges, triangles = [], 0
    for name, node in scene.nodes.items():
        translation = np.array(transform(node, (0, 0, 0)))
        matrix = np.array([transform(node, v) for v in np.eye(3).tolist()]) - translation
        lo, hi = np.full(3, np.inf), np.full(3, -np.inf)
        faces = 0
        for part in scene.parts(name):
            attrs = part["attributes"]
            pos = read_array(scene, attrs["POSITION"], "VEC3")
            normal = read_array(scene, attrs["NORMAL"], "VEC3")
            require((abs(np.linalg.norm(normal, axis=1) - 1) < 1e-4).all(), f"Normals on {name}")
            if "TEXCOORD_0" in attrs:
                read_array(scene, attrs["TEXCOORD_0"], "VEC2")
                read_array(scene, attrs["TANGENT"], "VEC4")
            indices = read_array(scene, part["indices"], "SCALAR")
            require(indices.max() < len(pos), f"Out-of-range index on {name}")
            points = pos @ matrix + translation
            lo, hi = np.minimum(lo, points.min(0)), np.maximum(hi, points.max(0))
            faces += indices.size // 3
        if components:
            require(components[name]["triangles"] == faces, f"Triangle count on {name}")
            close([lo, hi], components[name]["bounds_m"], f"Component bounds on {name}")
        if name == "RallyPlayingSurface" and "table" in scene.info:
            table = scene.info["table"]
            close([hi[0]-lo[0], hi[2]-lo[2]], [table["length_m"], table["width_m"]], "Table size")
            center = (lo + hi) / 2
            center[1] = hi[1]
            close(center, table["surface_center_m"], "Table surface center")
        if "hinge" in node.get("extras", {}):
            hinges.append(node["extras"]["hinge"]["slot"])
        low, high = np.minimum(low, lo), np.maximum(high, hi)
        triangles += faces
    if record["id"] in ("piano", "recital"):
        require(sorted(hinges) == list(range(91)), "Expected 88 keys and 3 pedals")
    require(triangles == record["counts"]["placed_triangles"], "Triangle count mismatch")
    close([low, high], record["bounds_m"], "Asset bounds")
    close(high - low, record["bounds_size_m"], "Asset size")


def check_physics(root, scene, record):
    body = scene.info.get("physics")
    if not body:
        require("physics" not in record, "Missing embedded physics")
        return
    sidecar = json.loads(checked(root, record["physics"]).read_bytes())
    require(sidecar == body, "Physics JSON differs from the embedded data")
    require(body["mass_kg"] > 0 and body["frame"] == "object_local", "Invalid rigid body")
    if body["model"] == "sphere":
        require(body["radius_m"] > 0, "Invalid radius")
        return
    require(body["model"] == "convex_cells", "Unsupported collision model")
    cells, faces = body["convex_cells_m"], body["convex_triangles"]
    require(len(cells) == len(faces) > 0, "Missing convex hulls")
    for points, indices in zip(cells, faces):
        v, f = np.asarray(points), np.asarray(indices)
        require(v.shape[1] == f.shape[1] == 3 and len(v) >= 4, "Invalid collision geometry")
        require(f.min() >= 0 and f.max() < len(v), "Invalid collision indices")
        a, b, c = v[f].transpose(1, 0, 2)
        signed = (np.cross(b-a, c-a) * (a-v.mean(0))).sum(axis=1)
        require((signed > 0).all(), "A convex face is collapsed or points inward")
    for joint in body.get("hinges", []):
        require(joint["node"] in scene.nodes, "Missing hinge node")
        close(np.linalg.norm(joint["axis"]), 1, "Hinge axis")
        lo, hi = np.asarray(record["bounds_m"])
        point = np.asarray(joint["pivot_m"])
        require((point >= lo).all() and (point <= hi).all(), "Hinge pivot outside object")


def check_maps(root, scene, record, stocks):
    expected = {}
    for key in record["stocks"]:
        for item in stocks[key]["maps"].values():
            path = checked(root, item)
            expected[path.stem] = item["sha256"]
    embedded = {image["name"]: sha256(scene.view(image["bufferView"])).hexdigest()
                for image in scene.doc.get("images", [])}
    require(expected == embedded, "Embedded maps differ from shared maps")
    return set(expected)


def check_usd(root, scene, record, maps):
    from pxr import Tf, Usd, UsdGeom, UsdPhysics, UsdShade, UsdUtils

    usd = checked(root, record["usd"])
    stage = Usd.Stage.Open(str(usd))
    prim = stage.GetDefaultPrim()
    require(str(prim.GetPath()) == "/MirrorLife", "Missing default prim")
    require(UsdGeom.GetStageUpAxis(stage) == "Y" and UsdGeom.GetStageMetersPerUnit(stage) == 1,
            "Unexpected USD frame")
    require(json.loads(prim.GetCustomDataByKey("mirrorLife:asset")) == scene.info,
            "Inconsistent USD metadata")
    _, assets, missing = UsdUtils.ComputeAllDependencies(str(usd))
    require(not missing and {Path(a).stem for a in assets} == maps, "USD image dependencies")
    require(all(Path(a).resolve().parent == root / "materials" / "maps" for a in assets),
            "Unexpected USD dependency location")
    for name, node in scene.nodes.items():
        path = "/MirrorLife/Visuals/" + Tf.MakeValidIdentifier(name)
        group = UsdGeom.Xform.Get(stage, path)
        world = np.asarray(group.ComputeLocalToWorldTransform(Usd.TimeCode.Default()))
        for p in ((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1)):
            close((np.array([*p, 1]) @ world)[:3], transform(node, p), f"USD pose of {name}")
        for i, part in enumerate(scene.parts(name)):
            mesh = UsdGeom.Mesh.Get(stage, path + f"/Shape/Part_{i:03}")
            require(mesh and UsdShade.MaterialBindingAPI(mesh.GetPrim()).ComputeBoundMaterial()[0],
                    f"Missing surface on {name}")
            points = read_array(scene, part["attributes"]["POSITION"], "VEC3")
            faces = read_array(scene, part["indices"], "SCALAR").ravel()
            require(np.array_equal(np.asarray(mesh.GetPointsAttr().Get()), points), f"USD vertices on {name}")
            require(np.array_equal(np.asarray(mesh.GetFaceVertexIndicesAttr().Get()), faces),
                    f"USD topology on {name}")
    if "physics" in scene.info:
        body = scene.info["physics"]
        require(prim.HasAPI(UsdPhysics.RigidBodyAPI), "Missing rigid body")
        close(UsdPhysics.MassAPI(prim).GetMassAttr().Get(), body["mass_kg"], "USD mass")
        parts = stage.GetPrimAtPath("/MirrorLife/Collision").GetChildren()
        require(len(parts) == len(body.get("convex_cells_m", [None]))
                and all(p.HasAPI(UsdPhysics.CollisionAPI) for p in parts), "USD colliders")


def run(root, asset_id=None, usd=False):
    root = root.resolve()
    stocks = json.loads((root / "materials" / "manifest.json").read_bytes())["stocks"]
    total = 0
    for folder in ("scenes", "objects"):
        index = json.loads((root / folder / "manifest.json").read_bytes())
        for record in index["assets"]:
            if asset_id and record["id"] != asset_id:
                continue
            scene = Scene(checked(root, record))
            for key, value in scene.info.items():
                if key != "physics":
                    require(record[key] == value, f"Metadata mismatch in {record['path']} for {key}")
            check_shapes(scene, record)
            check_physics(root, scene, record)
            maps = check_maps(root, scene, record, stocks)
            if usd:
                check_usd(root, scene, record, maps)
            print("OK", record["path"], flush=True)
            total += 1
            del scene
    require(total > 0, f"Unknown asset {asset_id!r}")
    return total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Root of the downloaded asset repository")
    parser.add_argument("--id", help="Only check the specified ID, e.g. table_tennis")
    parser.add_argument("--usd", action="store_true", help="Also open the matching USD layers")
    args = parser.parse_args()
    try:
        print(f"Checked {run(args.assets, args.id, args.usd)} models.")
    except (OSError, ValueError, ImportError, RuntimeError, KeyError, TypeError, IndexError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
