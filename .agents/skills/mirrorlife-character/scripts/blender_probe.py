"""Print aggregate counts for Blender's already-open, trusted scene.

Run from Blender's Text Editor. This script does not open a file, load an
add-on, switch scenes, export data, or print object names or custom properties.
Share only the JSON record, not Blender's own console logs.
"""
import json


def statistics(scene):
    result = {
        "objects": 0, "mesh_objects": 0, "unique_meshes": 0,
        "vertices": 0, "polygons": 0, "armatures": 0, "bones": 0,
        "curve_objects": 0, "materials": 0,
    }
    meshes, rigs, materials = set(), set(), set()
    for obj in scene.objects:
        result["objects"] += 1
        for slot in obj.material_slots:
            if slot.material is not None:
                materials.add(slot.material.as_pointer())
        data = obj.data
        if data is None:
            continue
        uid = data.as_pointer()
        if obj.type == "MESH":
            result["mesh_objects"] += 1
            if uid not in meshes:
                meshes.add(uid)
                result["vertices"] += len(data.vertices)
                result["polygons"] += len(data.polygons)
        elif obj.type == "ARMATURE" and uid not in rigs:
            rigs.add(uid)
            result["bones"] += len(data.bones)
        elif obj.type in ("CURVE", "CURVES"):
            result["curve_objects"] += 1
    result.update(unique_meshes=len(meshes), armatures=len(rigs), materials=len(materials))
    return result


if __name__ == "__main__":
    try:
        import bpy
        print(json.dumps(statistics(bpy.context.scene), sort_keys=True))
    except (Exception, KeyboardInterrupt):
        print('{"error": "blender_scene_unavailable"}')
