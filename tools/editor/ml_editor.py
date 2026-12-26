# SPDX-License-Identifier: Apache-2.0
"""MirrorLife edit maps for the Unreal Engine 5.9 Python environment."""

from __future__ import annotations

from collections import Counter
from datetime import datetime
import argparse
import math
from pathlib import Path
import re

import unreal as ue

from world_edits import World, add_filters, category, describe, mesh_path, omission, write_new


ROOT = "/Game/MirrorLifeDev"
FOLDER = "MirrorLife"
ROW = "ML_Row_"
SOURCE = "ML_SHA_"


def project_dir():
    return Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))


def source_world(source=None):
    return World(project_dir() / (source or "Content/QilanData/world.json"))


def checked_name(name):
    if (not re.fullmatch(r"[a-zA-Z][a-zA-Z0-9_]{0,62}", name)
            or re.fullmatch(r"CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9]", name, re.IGNORECASE)):
        raise ValueError("Use a short asset name with letters, numbers and underscores")
    return name


def runtime_folder(name):
    if len(checked_name(name)) > 48:
        raise ValueError("Local play requires a name of at most 48 characters")
    root = project_dir().resolve() / "Saved" / "MirrorLife" / "Worlds"
    if root.resolve() != root:
        raise ValueError("The local play folder must be inside the project")
    return root / name


def require_editor():
    level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    if not level or level.is_in_play_in_editor():
        raise RuntimeError("Stop Play or Simulate before using the map tools")
    return level, ue.get_editor_subsystem(ue.EditorActorSubsystem)


def destination(name):
    name = checked_name(name)
    asset = f"{ROOT}/{name}"
    content = (project_dir() / "Content").resolve()
    folder = content / "MirrorLifeDev"
    if folder.is_symlink() or folder.resolve() != folder:
        raise ValueError("The development map folder must be local to Content")
    if (ue.EditorAssetLibrary.does_asset_exist(asset)
            or (folder.exists() and any(p.stem.casefold() == name.casefold() for p in folder.iterdir()))):
        raise FileExistsError(f"{asset} already exists. Choose a different map name.")
    return asset


def _actor(actors, cls, pos, rot, folder, label, tags=()):
    item = actors.spawn_actor_from_class(cls, pos, rot)
    if not item:
        raise RuntimeError(f"Could not create {label}")
    item.set_actor_label(label)
    item.set_folder_path(f"{FOLDER}/{folder}")
    item.set_editor_property("tags", list(tags))
    item.set_editor_property("is_editor_only_actor", True)
    return item


def _group(meta, key):
    if meta["layer"]:
        return meta["layer"]
    if any(k in meta for k in ("body", "joint", "chairPart", "musicPart", "rallyPart", "portal", "slide")):
        return "Interactive"
    for prefix in ("Ember", "Salon", "Kitchen", "Galley", "Rally", "Recital", "Spa", "Garden"):
        if key.startswith(prefix):
            return prefix
    return "Structure and props"


def _floor(item):
    """Use component bounds, because many room pivots are the world origin."""
    center, half = item.get_actor_bounds(False)
    if half.z > 198.0:
        return "Across levels"
    if center.z < -350.0:
        return "B2"
    if center.z < -15.0:
        return "B1"
    if center.z < 352.0:
        return "Ground"
    return "Upper" if center.z < 725.0 else "Roof"


def _folder(meta, key, item=None, editable=False):
    if editable:
        return "01 Editable/" + ("Storage" if key.startswith("Scan_") else "Table")
    if omission(meta):
        return "05 Hidden source/" + omission(meta)
    group = category(meta)
    if group in ("planting", "backdrop"):
        return "03 Landscape/" + group + "/" + (meta["season"].replace(",", "_") or "Perennial")
    return f"02 Reference/{_floor(item)}/{group}/{_group(meta, key)}"


def _set_mesh(comp, meta, mesh):
    comp.set_static_mesh(mesh)
    comp.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_cast_shadow(meta["layer"] not in {"glass", "water", "Horizon", "Massif"}
                         and not meta["name"].startswith(("Turf", "FineEdge", "Fringe", "BackBrome")))
    if comp.get_editor_property("static_mesh") != mesh:
        raise RuntimeError(f"Mesh assignment failed on {meta['name']}")


def _instance_group(actors, world, rows, mesh):
    key = world.row(rows[0])[0]
    meta = world.meshes[key]
    tags = ("ML_Batch_" + str(rows[0]), SOURCE + world.sha, "ML_REF", "ML_Mesh_" + key)
    item = _actor(actors, ue.Actor, ue.Vector(), ue.Rotator(), "02 Reference",
                  f"ISM {rows[0]:05d} {key} x{len(rows)}", tags)
    subsystem = ue.get_engine_subsystem(ue.SubobjectDataSubsystem)
    handles = subsystem.k2_gather_subobject_data_for_instance(item)
    params = ue.AddNewSubobjectParams(parent_handle=handles[0], new_class=ue.InstancedStaticMeshComponent)
    handle, failure = subsystem.add_new_subobject(params)
    comp = item.get_component_by_class(ue.InstancedStaticMeshComponent)
    if not comp:
        raise RuntimeError(f"Could not add an ISM for {key}: {failure}")
    _set_mesh(comp, meta, mesh)
    transforms = []
    for index in rows:
        pos, (pitch, yaw, roll), scale = world.pose(index)
        transforms.append(ue.Transform(location=ue.Vector(*pos), rotation=ue.Rotator(
            pitch=pitch, yaw=yaw, roll=roll), scale=ue.Vector(*scale)))
    comp.add_instances(transforms, False, True, False)
    if comp.get_instance_count() != len(rows):
        raise RuntimeError(f"Lost instances for {key}")
    item.set_folder_path(f"{FOLDER}/{_folder(meta, key, item)}")
    return item


def _place(actors, world, index, mesh):
    key = world.row(index)[0]
    meta = world.meshes[key]
    pos, (pitch, yaw, roll), scale = world.pose(index)
    editable = world.editable(index)
    status = "EDIT" if editable else "REF"
    tags = (ROW + str(index), SOURCE + world.sha, "ML_" + status, "ML_Mesh_" + key)
    item = _actor(actors, ue.StaticMeshActor, ue.Vector(*pos), ue.Rotator(pitch=pitch, yaw=yaw, roll=roll),
                  "02 Reference", f"{status} {index:05d} {key}", tags)
    _set_mesh(item.static_mesh_component, meta, mesh)
    item.set_actor_scale3d(ue.Vector(*scale))
    item.set_folder_path(f"{FOLDER}/{_folder(meta, key, item, editable)}")
    return item


def _preview(actors, level, view, lights):
    pos = ue.Vector(*(100.0 * v for v in view["pos"]))
    dx, dy, dz = (b - a for a, b in zip(view["pos"], view["aim"]))
    rot = ue.Rotator(pitch=math.degrees(math.atan2(dz, math.hypot(dx, dy))),
                     yaw=math.degrees(math.atan2(dy, dx)), roll=0.0)
    folder = "04 Preview"
    camera = _actor(actors, ue.CameraActor, pos, rot, folder, "Camera " + view["key"])
    camera.get_component_by_class(ue.CameraComponent).set_field_of_view(view["fov"])
    if lights:
        sun = _actor(actors, ue.DirectionalLight, pos + ue.Vector(0, 0, 350),
                     ue.Rotator(pitch=-46, yaw=-35), folder, "Preview sun")
        light = sun.get_component_by_class(ue.DirectionalLightComponent)
        light.set_mobility(ue.ComponentMobility.MOVABLE)
        light.set_intensity(5.0)
        light.set_light_color(ue.LinearColor(1.0, 0.90, 0.77, 1.0))
        fill = _actor(actors, ue.PointLight, pos + ue.Vector(0, 0, 45),
                      ue.Rotator(), folder, "Preview fill")
        lamp = fill.get_component_by_class(ue.PointLightComponent)
        lamp.set_mobility(ue.ComponentMobility.MOVABLE)
        lamp.set_intensity(850.0)
        lamp.set_attenuation_radius(1100.0)
        lamp.set_light_color(ue.LinearColor(0.82, 0.90, 1.0, 1.0))
        lamp.set_cast_shadows(False)
    if "-run=" not in ue.SystemLibrary.get_command_line().lower():
        viewport = level.get_active_viewport_config_key()
        level.set_level_viewport_camera_info(pos, rot, viewport)
        level.set_level_viewport_fov(view["fov"], viewport)


def build(argv):
    parser = argparse.ArgumentParser(description="Build a separate editor-only map from the project's existing meshes.")
    parser.add_argument("--name", required=True, help="new map name in " + ROOT)
    parser.add_argument("--world", help="optional world.json path relative to the .uproject")
    parser.add_argument("--no-lights", action="store_true", help="omit preview lights")
    parser.add_argument("--no-preview", action="store_true", help="omit camera and lights for a secondary level")
    add_filters(parser)
    args = parser.parse_args(argv)
    level, actors = require_editor()
    utils = ue.EditorLoadingAndSavingUtils
    if utils.get_dirty_map_packages():
        raise RuntimeError("Save your map changes before creating a development level")
    asset = destination(args.name)
    world = source_world(args.world)
    plan = world.select(args, project_dir() / "Content")
    ue.log("MirrorLife | " + describe(world, plan))
    # Resolve all packages before leaving the current map. Take the mesh's
    # original material instances, including their textures and colour values.
    meshes = {}
    slots = 0
    for counter, (key, path) in enumerate(plan.paths.items(), 1):
        if counter % 250 == 0:
            ue.log(f"MirrorLife | resolving package {counter}/{len(plan.paths)}")
        mesh = ue.load_asset(path)
        if not isinstance(mesh, ue.StaticMesh) or mesh.get_path_name() != path:
            raise ValueError(f"Missing or redirected mesh: {path}")
        materials = mesh.get_editor_property("static_materials")
        if not materials or any(mesh.get_material(i) is None for i in range(len(materials))):
            raise ValueError(f"Missing source material on {key}")
        meshes[key] = mesh
        slots += len(materials)
    if utils.get_dirty_map_packages():
        raise RuntimeError("A map became dirty while resolving meshes. Save it before continuing.")
    editor_world = utils.new_blank_map(False)
    if not editor_world:
        raise RuntimeError("Could not create an empty level")
    editor_world.get_world_settings().set_editor_property("default_game_mode", ue.GameModeBase)
    built = 0
    for index in plan.rows:
        key = world.row(index)[0]
        if key in plan.instances:
            rows = plan.instances[key]
            if index != rows[0]:
                continue
            _instance_group(actors, world, rows, meshes[key])
        else:
            _place(actors, world, index, meshes[key])
        built += 1
        if built % 500 == 0:
            ue.log(f"MirrorLife | built {built}/{plan.actors} actors")
    if built != plan.actors:
        raise RuntimeError(f"Expected {plan.actors} actors, built {built}")
    if not args.no_preview:
        _preview(actors, level, plan.view, not args.no_lights)
    actors.set_selected_level_actors([])
    if destination(args.name) != asset or not utils.save_map(editor_world, asset):
        raise RuntimeError(f"Could not save {asset}")
    ue.log(f"MirrorLife | saved {asset} with {slots} source material slots. EDIT rows support preview export.")
    return asset, world, plan


def row_tags(actor):
    return [str(s)[len(ROW):] for s in actor.get_editor_property("tags") if str(s).startswith(ROW)]


def capture(world, selected, all_actors):
    """Inspect only explicitly selected actors. Reject copied IDs and attachments."""
    if not selected:
        raise ValueError("Select moved EDIT actors in the Outliner")
    counts = Counter(tag for item in all_actors for tag in row_tags(item))
    operations = []
    for item in selected:
        tags = row_tags(item)
        if (not isinstance(item, ue.StaticMeshActor) or len(tags) != 1 or not tags[0].isdigit()
                or counts[tags[0]] != 1 or item.get_attach_parent_actor()):
            raise ValueError("Select original, unattached EDIT actors only. Duplicate IDs cannot be exported.")
        index = int(tags[0])
        key = world.row(index)[0]
        actual = [str(s) for s in item.get_editor_property("tags")]
        expected = [ROW + str(index), SOURCE + world.sha, "ML_EDIT", "ML_Mesh_" + key]
        if sorted(actual) != sorted(expected) or not world.editable(index):
            raise ValueError(f"Row {index} is a reference, has changed tags, or belongs to another world")
        mesh = item.static_mesh_component.get_editor_property("static_mesh")
        if not mesh or mesh.get_path_name() != mesh_path(key):
            raise ValueError(f"Row {index} has a different mesh")
        p = item.get_actor_location()
        r = item.get_actor_rotation()
        s = item.get_actor_scale3d()
        operations.append(world.operation(index, (p.x, p.y, p.z), (r.pitch, r.yaw, r.roll), (s.x, s.y, s.z)))
    return world.patch(sorted(operations, key=lambda op: op["row"]))


def export(argv):
    parser = argparse.ArgumentParser(description="Export selected changes under the project's Saved directory.")
    parser.add_argument("--name", required=True, help="new patch basename without .json")
    parser.add_argument("--world", help="same world.json used by build_map.py")
    outputs = parser.add_mutually_exclusive_group()
    outputs.add_argument("--preview-world", action="store_true", help="also produce a separate editor preview")
    outputs.add_argument("--paired", action="store_true", help="also copy and align rigid.bin for the matching revision")
    args = parser.parse_args(argv)
    _, actors = require_editor()
    current = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    if not current or not current.get_path_name().startswith(ROOT + "/"):
        raise ValueError("Open a MirrorLife development map first")
    source = source_world(args.world)
    patch = capture(source, actors.get_selected_level_actors(), actors.get_all_level_actors())
    path = project_dir() / "Saved" / "MirrorLifeDev" / (checked_name(args.name) + ".json")
    dest = runtime_folder(args.name) if args.paired else path.with_suffix("")
    if (args.preview_world or args.paired) and (dest.exists() or dest.is_symlink()):
        raise FileExistsError("Choose a new name for the exported world")
    write_new(path, patch, pretty=True)
    ue.log(f"MirrorLife | exported {len(patch['operations'])} placements to {path}")
    if args.preview_world:
        preview = dest / "world.json"
        write_new(preview, source.apply(patch))
        ue.log(f"MirrorLife | editor preview only, no updated contacts: {preview}")
    elif args.paired:
        from static_contacts import write_pair

        write_pair(source, patch, dest)
        ue.log(f"MirrorLife | saved world.json and rigid.bin in {dest}. Local play: -MLWorld={args.name}")
    return path


def quick(action):
    """Session menu callbacks use the unmodified project world."""
    name = "ML_" + action + datetime.now().strftime("_%Y%m%d_%H%M%S_%f")
    if action == "export":
        return export(["--name", name, "--preview-world"])
    if action == "pair":
        return export(["--name", name, "--paired"])
    if action == "source":
        return build(["--name", name, "--preset", "complete", "--season", "all", "--with-hidden"])
    return build(["--name", name, "--preset", action])
