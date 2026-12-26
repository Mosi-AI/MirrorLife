# SPDX-License-Identifier: Apache-2.0
"""UE 5.9 Python commandlet smoke test. Creates a new level and a separate world copy."""

import argparse
import math
from pathlib import Path
import sys

import unreal as ue

if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

import ml_editor as editor
from world_edits import GROUPS, PRESETS, World, load_json, write_new


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def check_transform(transform, expected, index):
    position, (pitch, yaw, roll), scale = expected
    location, size = transform.translation, transform.scale3d
    require(max(abs(x-y) for x, y in zip((location.x, location.y, location.z), position)) < 0.003,
            f"Placement changed after loading row {index}")
    require(max(abs(x-y) for x, y in zip((size.x, size.y, size.z), scale)) < 0.00001,
            f"Scale changed after loading row {index}")
    # An instance matrix can be decomposed with the opposite quaternion sign.
    goal = ue.Rotator(pitch=pitch, yaw=yaw, roll=roll).quaternion()
    q = transform.rotation
    actual = (q.x, q.y, q.z, q.w)
    reference = (goal.x, goal.y, goal.z, goal.w)
    require(min(math.dist(actual, reference), math.dist(actual, tuple(-a for a in reference))) < 0.00001,
            f"Rotation changed after loading row {index}")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--name", required=True, help="new development map name")
    parser.add_argument("--preset", choices=sorted(PRESETS), default="setting")
    parser.add_argument("--group", choices=GROUPS, action="append", default=[])
    parser.add_argument("--all-source", action="store_true", help="include hidden and off-season placement records")
    parser.add_argument("--paired", action="store_true", help="also exercise the local game export on a fork preset")
    args = parser.parse_args(argv)
    name = editor.checked_name(args.name)
    dest = editor.project_dir() / "Saved" / "MirrorLifeDev" / name
    if dest.exists():
        raise FileExistsError(f"Choose a new test name. {dest} exists.")
    options = ["--name", name, "--preset", args.preset]
    for group in args.group:
        options += ["--group", group]
    if args.all_source:
        options += ["--season", "all", "--with-hidden"]
    asset, source, plan = editor.build(options)
    level, subsystem = editor.require_editor()
    utils = ue.EditorLoadingAndSavingUtils
    require(not utils.get_dirty_map_packages(), "Unexpected unsaved changes")
    require(utils.new_blank_map(False), "Could not release development map")
    require(level.load_level(asset), "Saved map could not be reloaded")
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    require(world.get_path_name().split(".")[0] == asset, "Wrong map after reload")
    actors = ue.GameplayStatics.get_all_actors_of_class(world, ue.Actor)
    placed = {}
    batches = {}
    for item in actors:
        for value in item.get_editor_property("tags"):
            tag = str(value)
            if tag.startswith(editor.ROW):
                index = int(tag[len(editor.ROW):])
                require(index not in placed, f"Duplicate actor for row {index}")
                placed[index] = item
            if tag.startswith("ML_Batch_"):
                index = int(tag[len("ML_Batch_"):])
                require(index not in batches, f"Duplicate ISM group for row {index}")
                batches[index] = item
    require(len(placed) + len(batches) == plan.actors, "Missing or extra mesh actors")
    material_slots = 0
    references = {}
    for key, ids in plan.instances.items():
        component = batches[ids[0]].get_component_by_class(ue.InstancedStaticMeshComponent)
        require(component and component.get_instance_count() == len(ids), f"Lost ISM placements for {key}")
        for offset, index in enumerate(ids):
            references[index] = (component, offset)
    require(len(references) + len(placed) == len(plan.rows), "Missing source rows")
    for index in plan.rows:
        expected = source.pose(index)
        if index in references:
            component, offset = references[index]
            transform = component.get_instance_transform(offset, True)
        else:
            item = placed[index]
            transform = item.get_actor_transform()
            component = item.static_mesh_component
        check_transform(transform, expected, index)
        mesh = component.get_editor_property("static_mesh")
        require(mesh and mesh.get_path_name() == plan.paths[source.row(index)[0]], f"Incorrect model for {index}")
        slots = component.get_num_materials()
        require(slots and slots == len(mesh.get_editor_property("static_materials")),
                f"Incorrect material count for {index}")
        for slot in range(slots):
            material = component.get_material(slot)
            require(material and material == mesh.get_material(slot), f"Incorrect material at {index}/{slot}")
            material_slots += 1
    ue.log(f"MLPROOF {asset} {len(plan.rows)} restored placements, {len(placed)} singles, "
           f"{len(batches)} ISM groups, {material_slots} material references. Transforms and slots verified.")
    index = next((i for i in plan.rows if source.row(i)[0] == "EmberFork"), None)
    if index is None:
        require(not args.paired, "Paired check requires the table setting. Use --preset setting or complete.")
        require(editor.source_world().sha == source.sha, "The project source changed")
        return
    actor = placed[index]
    original = source.row(index)
    loc, rot = actor.get_actor_location(), actor.get_actor_rotation()
    loc.x += 1.0
    rot.yaw += 3.0
    # Headless commandlets have no interactive Outliner selection.
    with ue.ScopedEditorTransaction("Demonstrate a fork placement"):
        actor.modify()
        actor.set_actor_location_and_rotation(loc, rot, False, True)
        patch = editor.capture(source, [actor], actors)
        interactive = "-run=" not in ue.SystemLibrary.get_command_line().lower()
        if interactive:
            subsystem.set_selected_level_actors([actor])
            selected = editor.export(["--name", "Selected_" + name[:54], "--preview-world"])
            require(load_json(selected.read_bytes()) == patch, "Editor selection differs from target")
            require(World(selected.with_suffix("") / "world.json").doc == source.apply(patch),
                    "Selected preview differs from checked patch")
            ue.log("MLPROOF editor selection, patch and exported world match")
        if args.paired:
            from static_contacts import write_pair

            paired_name = "Play_" + name[:43]
            paired = editor.runtime_folder(paired_name)
            if interactive:
                saved = editor.export(["--name", paired_name, "--paired"])
                require(load_json(saved.read_bytes()) == patch, "Paired export differs from the selected change")
            else:
                write_pair(source, patch, paired)
            require(World(paired / "world.json").doc == source.apply(patch), "Wrong local world")
            require((paired / "rigid.bin").stat().st_size == source.doc["staticFit"]["bytes"],
                    "Unexpected collision payload size")
            ue.log(f"MLPROOF selected pose and paired contacts written for -MLWorld={paired_name}")
        try:
            ref = next(placed[i] for i in placed if not source.editable(i))
            editor.capture(source, [ref], actors)
        except ValueError:
            pass
        else:
            raise RuntimeError("Reference edit should have failed")
        previous, (pitch, yaw, roll), _ = source.pose(index)
        actor.set_actor_location_and_rotation(ue.Vector(*previous), ue.Rotator(
            pitch=pitch, yaw=yaw, roll=roll), False, True)
    write_new(dest / "change.json", patch, pretty=True)
    updated = source.apply(load_json((dest / "change.json").read_bytes()))
    write_new(dest / "world.json", updated)
    result = World(dest / "world.json")
    require(editor.source_world().sha == source.sha, "The project source changed")
    changed = [i for i, row in enumerate(source.objects) if row != result.objects[i]]
    require(changed == [index], "Expected exactly one changed object")
    require({**result.doc, "objects": source.objects} == source.doc, "Unexpected metadata change")
    position, rotation, _ = result.pose(index)
    require(abs(position[0] - previous[0] - 1) < 1e-4 and abs(rotation[1] - yaw - 3) < 1e-4,
            "The requested 1 cm and 3 degree edit did not round-trip")
    ue.log(f"MLPROOF one changed row #{index}: {original} -> {result.row(index)}. Project source intact.")


if __name__ == "__main__":
    main(sys.argv[1:])
