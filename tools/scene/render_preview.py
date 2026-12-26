# SPDX-License-Identifier: Apache-2.0
"""Render one MirrorLife preview in a fresh Blender background session."""

import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from metric_glb import Scene


def blender_xyz(point):
    """The glTF importer maps east, up, south to Blender's east, north, up."""
    x, y, z = point
    return Vector((x, -z, y))


def place(scene, data, pose):
    eye, aim = blender_xyz(pose["eye_m"]), blender_xyz(pose["aim_m"])
    obj = bpy.data.objects.new(data.name, data)
    obj.location = eye
    obj.rotation_euler = (aim - eye).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(obj)
    return obj


def light_scene(scene, setup):
    scene.world = bpy.data.worlds.new("Sky")
    scene.world.use_nodes = True
    sky = scene.world.node_tree.nodes.get("Background")
    sky.inputs["Color"].default_value = (*setup["sky"]["color"], 1)
    sky.inputs["Strength"].default_value = setup["sky"]["strength"]
    for item in setup["lights"]:
        light = bpy.data.lights.new("Key", item["type"])
        light.color = item["color"]
        light.energy = item["energy"]
        if light.type == "SUN":
            light.angle = math.radians(item["angle_deg"])
        else:
            light.shape = "RECTANGLE"
            light.size = item["width_m"]
            light.size_y = item["height_m"]
        place(scene, light, item)
    if "ground" in setup:
        ground = setup["ground"]
        bpy.ops.mesh.primitive_plane_add(size=ground["width_m"], location=blender_xyz(ground["center_m"]))
        mat = bpy.data.materials.new("Backdrop")
        mat.diffuse_color = (*ground["color"], 1)
        mat.roughness = ground["roughness"]
        bpy.context.object.data.materials.append(mat)


def configure(scene, view, setup, width, samples):
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples or view["samples"]
    scene.cycles.max_bounces = 5
    scene.cycles.transmission_bounces = 3
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 3
    scene.cycles.transparent_max_bounces = 9
    scene.cycles.use_denoising = True
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = .025
    scene.cycles.sample_clamp_indirect = 4.5
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = setup["exposure_ev"]
    w, h = view["resolution"]
    scene.render.resolution_x = width or w
    scene.render.resolution_y = round((width or w) * h / w)
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 24
    camera = bpy.data.cameras.new("Capture")
    camera.sensor_fit = "HORIZONTAL"
    camera.sensor_width = 36
    camera.lens = 18 / math.tan(math.radians(view["horizontal_fov_deg"] / 2))
    camera.clip_start, camera.clip_end = .003, 350
    scene.camera = place(scene, camera, view)
    light_scene(scene, setup)


def render(assets, key, target, width=None, samples=None):
    if not bpy.app.background or bpy.data.filepath:
        raise RuntimeError("Use a fresh Blender --background --factory-startup session")
    if target.suffix.lower() != ".png" or target.exists() or target.is_symlink():
        raise ValueError("Choose a new output path ending in .png")
    assets = assets.resolve()
    manifest = json.loads((assets / "previews/scene/manifest.json").read_bytes())
    views = {item["id"]: item for item in manifest["previews"]}
    if key not in views:
        raise ValueError(f"Unknown preview. Choose from {', '.join(views)}")
    view = views[key]
    source = (assets / view["asset"]).resolve()
    if not source.is_relative_to(assets) or source.suffix != ".glb":
        raise ValueError("Expected a GLB inside the selected asset directory")
    with source.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != view["asset_sha256"]:
            raise ValueError(f"Preview and GLB refer to different versions of {source.name}")
    expected = Scene(source).info["counts"]["placed_triangles"]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(source), merge_vertices=False, import_pack_images=False)
    count = sum(len(o.data.polygons) for o in bpy.data.objects if o.type == "MESH")
    if count != expected:
        raise ValueError(f"Expected {expected} triangles, imported {count}")
    scene = bpy.context.scene
    configure(scene, view, manifest["setups"][view["setup"]], width, samples)
    target.parent.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(target.resolve())
    bpy.ops.render.render(write_still=True)
    if not target.is_file():
        raise OSError(f"Render did not produce {target}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Local asset repository root")
    parser.add_argument("view", help="Preview ID, for example table_tennis or kettle")
    parser.add_argument("target", type=Path, help="New output PNG")
    parser.add_argument("--width", type=int, help="Override the reference width")
    parser.add_argument("--samples", type=int, help="Override the Cycles sample budget")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    if (args.width is not None and args.width < 64) or (args.samples is not None and args.samples < 1):
        parser.error("Use width >= 64 and samples >= 1")
    render(args.assets, args.view, args.target, args.width, args.samples)


if __name__ == "__main__":
    main()
