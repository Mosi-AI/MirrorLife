#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Rebuild an OpenUSD layer from a MirrorLife scene or object GLB.

Requires numpy and usd-core. The GLB is self-contained. The resulting USD layer
uses relative paths to JPEG/PNG maps, which can be shared by multiple assets.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
from pathlib import Path

import numpy as np
from pxr import Gf, Sdf, Tf, Usd, UsdGeom, UsdPhysics, UsdShade, Vt

if __package__:
    from .metric_glb import Scene
else:
    from metric_glb import Scene

T = Sdf.ValueTypeNames
ROOT = "/MirrorLife"


def _array(scene, index, kind):
    data, row = scene.attribute(index, kind)
    dtype = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[row["componentType"]]
    values = np.frombuffer(data, dtype=dtype)
    if not np.isfinite(values).all():
        raise ValueError("Non-finite geometry")
    return values.reshape(row["count"], -1)


def _extract_maps(scene, target, directory):
    names = []
    for image in scene.doc.get("images", []):
        name = image["name"]
        if not re.fullmatch(r"[A-Za-z0-9_]+", name):
            raise ValueError("Invalid map name")
        ext = ".png" if image["mimeType"] == "image/png" else ".jpg"
        path = directory / (name + ext)
        data = scene.view(image["bufferView"])
        if path.exists():
            if path.is_symlink() or path.read_bytes() != data:
                raise FileExistsError(f"Conflicting texture {path}")
        else:
            directory.mkdir(exist_ok=True, parents=True)
            with path.open("xb") as stream:
                stream.write(data)
        names.append(Path(os.path.relpath(path, target.parent)).as_posix())
    return names


def _shader(stage, path, kind):
    s = UsdShade.Shader.Define(stage, path)
    s.CreateIdAttr(kind)
    return s


def _material(stage, path, name, mat, textures):
    look = UsdShade.Material.Define(stage, path)
    look.GetPrim().SetDisplayName(name)
    surface = _shader(stage, path + "/Surface", "UsdPreviewSurface")
    color = surface.CreateInput("diffuseColor", T.Color3f)
    rough = surface.CreateInput("roughness", T.Float)
    metal = surface.CreateInput("metallic", T.Float)
    opacity = surface.CreateInput("opacity", T.Float)
    pbr = mat["pbrMetallicRoughness"]
    base = pbr["baseColorFactor"]
    color.Set(Gf.Vec3f(*base[:3]))
    rough.Set(pbr["roughnessFactor"])
    metal.Set(pbr["metallicFactor"])
    opacity.Set(base[3])
    if "emissiveFactor" in mat:
        surface.CreateInput("emissiveColor", T.Color3f).Set(Gf.Vec3f(*mat["emissiveFactor"]))
    if "baseColorTexture" in pbr:
        st = _shader(stage, path + "/ReadUV", "UsdPrimvarReader_float2")
        st.CreateInput("varname", T.String).Set("st")
        uv = st.CreateOutput("result", T.Float2)

        def texture(key, ref, scale, bias=(0, 0, 0, 0), srgb=False):
            reader = _shader(stage, path + "/" + key, "UsdUVTexture")
            reader.CreateInput("file", T.Asset).Set(Sdf.AssetPath(textures[ref["index"]]))
            reader.CreateInput("sourceColorSpace", T.Token).Set("sRGB" if srgb else "raw")
            reader.CreateInput("st", T.Float2).ConnectToSource(uv)
            reader.CreateInput("scale", T.Float4).Set(Gf.Vec4f(*scale))
            reader.CreateInput("bias", T.Float4).Set(Gf.Vec4f(*bias))
            for axis in "ST":
                reader.CreateInput("wrap" + axis, T.Token).Set("repeat")
            return reader

        rgb = texture("Base", pbr["baseColorTexture"], base, srgb=True)
        color.ConnectToSource(rgb.CreateOutput("rgb", T.Float3))
        if mat.get("alphaMode") == "MASK":
            opacity.ConnectToSource(rgb.CreateOutput("a", T.Float))
            surface.CreateInput("opacityThreshold", T.Float).Set(mat["alphaCutoff"])
        # UsdUVTexture decodes unsigned normals into the full signed range.
        normal = mat["normalTexture"]
        n = texture("Normal", normal, (2, 2, 2, 1), (-1, -1, -1, 0))
        n.GetPrim().SetCustomDataByKey("mirrorLife:gltfNormalScale", normal.get("scale", 1.))
        surface.CreateInput("normal", T.Normal3f).ConnectToSource(n.CreateOutput("rgb", T.Float3))
        strength = mat.get("occlusionTexture", {}).get("strength", 1)
        orm = texture("ORM", pbr["metallicRoughnessTexture"],
                      (strength, pbr["roughnessFactor"], pbr["metallicFactor"], 1),
                      (1-strength, 0, 0, 0))
        rough.ConnectToSource(orm.CreateOutput("g", T.Float))
        metal.ConnectToSource(orm.CreateOutput("b", T.Float))
        surface.CreateInput("occlusion", T.Float).ConnectToSource(orm.CreateOutput("r", T.Float))
    look.CreateSurfaceOutput().ConnectToSource(surface.CreateOutput("surface", T.Token))
    return look


def _geometry(stage, path, points, indices):
    if (points.ndim != 2 or points.shape[1] != 3 or not len(points)
            or not np.isfinite(points).all() or not indices.size or indices.size % 3
            or indices.min() < 0 or indices.max() >= len(points)):
        raise ValueError(f"Invalid topology at {path}")
    mesh = UsdGeom.Mesh.Define(stage, path)
    mesh.CreateSubdivisionSchemeAttr(UsdGeom.Tokens.none)
    mesh.CreatePointsAttr(Vt.Vec3fArray.FromNumpy(np.ascontiguousarray(points, dtype="f4")))
    mesh.CreateFaceVertexIndicesAttr(Vt.IntArray.FromNumpy(np.asarray(indices, dtype="i4").ravel()))
    mesh.CreateFaceVertexCountsAttr(Vt.IntArray.FromNumpy(np.full(indices.size // 3, 3, dtype="i4")))
    mesh.CreateExtentAttr(Vt.Vec3fArray.FromNumpy(np.array([points.min(0), points.max(0)], dtype="f4")))
    return mesh


def _render_mesh(scene, stage, path, part, looks):
    attrs = part["attributes"]
    points = _array(scene, attrs["POSITION"], "VEC3")
    normals = _array(scene, attrs["NORMAL"], "VEC3")
    indices = _array(scene, part["indices"], "SCALAR")
    if len(points) != len(normals):
        raise ValueError(f"Normal count mismatch at {path}")
    mesh = _geometry(stage, path, points, indices)
    mesh.CreateDoubleSidedAttr(True)
    mesh.CreateNormalsAttr(Vt.Vec3fArray.FromNumpy(normals))
    mesh.SetNormalsInterpolation(UsdGeom.Tokens.vertex)
    if "TEXCOORD_0" in attrs:
        uv = _array(scene, attrs["TEXCOORD_0"], "VEC2").copy()
        if len(uv) != len(points):
            raise ValueError(f"UV count mismatch at {path}")
        # glTF counts rows from the top of the image. USD counts from the bottom.
        uv[:, 1] = 1 - uv[:, 1]
        primvar = UsdGeom.PrimvarsAPI(mesh).CreatePrimvar("st", T.TexCoord2fArray, UsdGeom.Tokens.vertex)
        primvar.Set(Vt.Vec2fArray.FromNumpy(uv))
    UsdShade.MaterialBindingAPI.Apply(mesh.GetPrim()).Bind(looks[part["material"]])


def _physics(stage, root, body):
    prim = root.GetPrim()
    UsdPhysics.RigidBodyAPI.Apply(prim).CreateRigidBodyEnabledAttr(True)
    mass = UsdPhysics.MassAPI.Apply(prim)
    mass.CreateMassAttr(body["mass_kg"])
    mass.CreateCenterOfMassAttr(Gf.Vec3f(*body["center_of_mass_m"]))
    scope = UsdGeom.Scope.Define(stage, ROOT + "/Collision")
    scope.CreatePurposeAttr(UsdGeom.Tokens.guide)
    if body["model"] == "sphere":
        sphere = UsdGeom.Sphere.Define(stage, ROOT + "/Collision/Ball")
        sphere.CreateRadiusAttr(body["radius_m"])
        UsdPhysics.CollisionAPI.Apply(sphere.GetPrim())
    elif body["model"] == "convex_cells":
        cells = body["convex_cells_m"]
        faces = body["convex_triangles"]
        if not cells or len(cells) != len(faces):
            raise ValueError("Incomplete collision data")
        for i, (vertices, triangles) in enumerate(zip(cells, faces)):
            mesh = _geometry(stage, ROOT + f"/Collision/Hull_{i:03}",
                             np.array(vertices, dtype="f4"), np.array(triangles, dtype="i4"))
            UsdPhysics.CollisionAPI.Apply(mesh.GetPrim())
            UsdPhysics.MeshCollisionAPI.Apply(mesh.GetPrim()).CreateApproximationAttr("convexHull")
    else:
        raise ValueError(f"Unknown collision model {body['model']}")


def _camera(stage, view):
    cam = UsdGeom.Camera.Define(stage, ROOT + "/Views/" + Tf.MakeValidIdentifier(view["id"]))
    cam.CreateHorizontalApertureAttr(36.)
    cam.CreateVerticalApertureAttr(36. * 9 / 16)
    cam.CreateFocalLengthAttr(18 / math.tan(math.radians(view["horizontal_fov_deg"]) / 2))
    cam.CreateClippingRangeAttr(Gf.Vec2f(0.003, 350))
    eye, aim = Gf.Vec3d(*view["eye_m"]), Gf.Vec3d(*view["aim_m"])
    pose = Gf.Matrix4d().SetLookAt(eye, aim, Gf.Vec3d(0, 1, 0)).GetInverse()
    cam.AddTransformOp().Set(pose)


def convert(filename, target, maps=None):
    """Create a new .usdc layer. Only byte-identical existing maps may be reused."""
    target = Path(target)
    if target.is_symlink():
        raise FileExistsError(f"Output path is a symbolic link: {target}")
    target = target.resolve()
    if target.suffix != ".usdc":
        raise ValueError("Use a .usdc target")
    if target.exists():
        raise FileExistsError(f"Output already exists: {target}")
    scene = Scene(filename)
    directory = Path(maps).resolve() if maps else target.with_suffix(".maps")
    images = _extract_maps(scene, target, directory)
    textures = [images[texture["source"]] for texture in scene.doc.get("textures", [])]
    stage = Usd.Stage.CreateInMemory()
    root = UsdGeom.Xform.Define(stage, ROOT)
    stage.SetDefaultPrim(root.GetPrim())
    UsdGeom.SetStageMetersPerUnit(stage, 1.0)
    UsdGeom.SetStageUpAxis(stage, UsdGeom.Tokens.y)
    UsdPhysics.SetStageKilogramsPerUnit(stage, 1.0)
    root.GetPrim().SetDisplayName(scene.info["id"])
    root.GetPrim().SetCustomDataByKey("mirrorLife:asset", json.dumps(scene.info, separators=(",", ":")))
    stage.GetRootLayer().comment = scene.doc["asset"].get("copyright", "")
    UsdGeom.Scope.Define(stage, ROOT + "/Looks")
    looks = [_material(stage, ROOT + f"/Looks/M_{i:03}", mat["name"], mat, textures)
             for i, mat in enumerate(scene.doc["materials"])]
    UsdGeom.Scope.Define(stage, ROOT + "/Visuals")
    # Multiple placements of the same mesh share one definition in the layer.
    prototypes = {}
    for name, node in scene.nodes.items():
        path = ROOT + "/Visuals/" + Tf.MakeValidIdentifier(name)
        if stage.GetPrimAtPath(path):
            raise ValueError(f"Duplicate USD prim path {path}")
        group = UsdGeom.Xform.Define(stage, path)
        group.GetPrim().SetDisplayName(name)
        group.AddTranslateOp().Set(Gf.Vec3d(*node["translation"]))
        x, y, z, w = node["rotation"]
        # Normalizing at double precision keeps tiny yaw angles stable in USD readers.
        orient = group.AddOrientOp(precision=UsdGeom.XformOp.PrecisionDouble)
        orient.Set(Gf.Quatd(w, x, y, z).GetNormalized())
        group.AddScaleOp().Set(Gf.Vec3f(*node["scale"]))
        if "hinge" in node.get("extras", {}):
            group.GetPrim().SetCustomDataByKey("mirrorLife:hinge", json.dumps(node["extras"]["hinge"]))
        geom_path = path + "/Shape"
        shape = UsdGeom.Scope.Define(stage, geom_path).GetPrim()
        if node["mesh"] in prototypes:
            shape.GetReferences().AddInternalReference(prototypes[node["mesh"]])
            shape.SetInstanceable(True)
        else:
            prototypes[node["mesh"]] = geom_path
            for j, part in enumerate(scene.parts(name)):
                _render_mesh(scene, stage, geom_path + f"/Part_{j:03}", part, looks)
    if scene.info.get("cameras"):
        UsdGeom.Scope.Define(stage, ROOT + "/Views")
        for view in scene.info["cameras"]:
            _camera(stage, view)
    if scene.info.get("physics"):
        _physics(stage, root, scene.info["physics"])
    target.parent.mkdir(exist_ok=True, parents=True)
    if not stage.GetRootLayer().Export(str(target)):
        raise OSError(f"Failed to write {target}")
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("--maps", type=Path, help="Shared image folder, default <target stem>.maps")
    args = parser.parse_args()
    try:
        print(convert(args.file, args.target, args.maps))
    except (OSError, ValueError, TypeError, IndexError, KeyError, Tf.ErrorException) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
