"""Read the loaded scene without saving. Run via Blender in a separate background process."""
from pathlib import Path
import json
import sys

import bpy


def scalar(v):
    if isinstance(v, (float, int)):
        return round(float(v), 7)
    return [round(float(x), 7) for x in v]


def image_name(img):
    return Path(bpy.path.abspath(img.filepath, library=img.library)).name


def material_info(material):
    nodes = material.node_tree.nodes
    bs = next((n for n in nodes if n.bl_idname in (
        'ShaderNodeBsdfPrincipled', 'ShaderNodeBsdfHairPrincipled')), None)
    data = {}
    if bs:
        data['shader'] = bs.bl_idname
        keys = ('Metallic', 'Roughness', 'Specular IOR Level', 'Sheen Weight',
                'Sheen Roughness', 'IOR', 'Subsurface Weight', 'Subsurface Radius',
                'Subsurface Scale', 'Coat Weight', 'Coat Roughness', 'Coat IOR',
                'Alpha', 'Radial Roughness', 'Random Roughness', 'Coat', 'Normal')
        for key in keys:
            s = bs.inputs.get(key)
            if s and s.is_linked:
                data[key] = 'linked/' + s.links[0].from_node.name
            elif s and key != 'Normal':
                data[key] = scalar(s.default_value)
    for n in nodes:
        if n.type == 'VALTORGB':
            data[n.name] = [[scalar(e.position), *scalar(e.color[:3])] for e in n.color_ramp.elements]
        elif n.type in ('BUMP', 'NORMAL_MAP', 'TEX_NOISE') or n.name in (
                'Iris and sclera', 'Aim point', 'Iris magnification', 'Pupillary margin',
                'Iris contrast transition', 'Outer sclera lock', 'Iris centre'):
            data[n.name] = {s.name: scalar(s.default_value) for s in n.inputs
                            if s.enabled and not s.is_linked and s.type in ('RGBA', 'VALUE', 'VECTOR')
                            and s.name not in ('Normal', 'Color')}
    data['maps'] = sorted({image_name(n.image) for n in nodes
                           if n.type == 'TEX_IMAGE' and n.image})
    return data


def snapshot():
    s = bpy.context.scene
    report = dict(blender=bpy.app.version_string, source=Path(bpy.data.filepath).name,
                  unit_scale=s.unit_settings.scale_length, look=s.view_settings.look,
                  exposure=scalar(s.view_settings.exposure), samples=s.cycles.samples,
                  maps={}, groups={}, hair={}, materials={}, lights={}, cameras={}, controls={})
    for key in ('IrisScale', 'GazeOffset', 'RelaxedEyelids', 'RootLayerCount',
                'VolumeCount', 'VolumeGroups', 'SatinGroom', 'HairReference'):
        if key in s:
            report['controls'][key] = s[key]
    for img in bpy.data.images:
        if img.source != 'FILE' or not img.filepath:
            continue
        embedded = bool(img.packed_file)
        valid = embedded or Path(bpy.path.abspath(img.filepath, library=img.library)).is_file()
        report['maps'][img.name] = dict(name=image_name(img), present=valid,
            relative=img.filepath.startswith('//'), packed=embedded,
            color_space=img.colorspace_settings.name, pixels=list(img.size) if valid else [])
    for ob in s.objects:
        if ob.hide_render:
            continue
        data = ob.data
        if ob.type == 'MESH':
            category = next((c.name.rsplit('/', 1)[-1].strip() for c in ob.users_collection
                             if c.name.startswith('Midnight  /  ')), 'Other')
            g = report['groups'].setdefault(category, dict(triangles=0, objects=[], materials=[]))
            g['triangles'] += len(data.loop_triangles)
            g['objects'].append(ob.name)
            g['materials'] = sorted(set(g['materials']) | {m.name for m in data.materials if m})
        elif ob.type == 'CURVES':
            report['hair'][ob.name] = dict(strands=len(data.curves), points=len(data.points),
                                           materials=[m.name for m in data.materials if m])
        elif ob.type == 'CAMERA':
            report['cameras'][ob.name] = dict(mm=scalar(data.lens), position=scalar(ob.location))
        elif ob.type == 'LIGHT':
            report['lights'][ob.name] = dict(power=scalar(data.energy), position=scalar(ob.location),
                size=scalar(data.size) if hasattr(data, 'size') else None,
                linked=bool(ob.light_linking.receiver_collection), diffuse=ob.visible_diffuse)
    for m in bpy.data.materials:
        if m.users and m.node_tree and m.name.startswith('M_'):
            report['materials'][m.name] = material_info(m)
    return report


def validate_midnight(r):
    def require(ok, desc):
        if not ok:
            raise ValueError('Midnight / ' + desc)
    src = Path(bpy.data.filepath).parent
    figure = json.loads((src / 'figure.json').read_bytes())
    require(len(r['maps']) == 23, 'expected 23 source maps')
    for key, img in r['maps'].items():
        require(img['present'] and (img['packed'] or img['relative']), 'image link ' + key)
        color = img['name'].endswith('_C.png')
        require(img['color_space'] == ('sRGB' if color else 'Non-Color'), 'color space ' + key)
    for part, count in figure['triangles'].items():
        require(r['groups'].get(part, {}).get('triangles') == count, 'triangle count ' + part)
    layers = {v['materials'][0]: (v['strands'], v['points']) for v in r['hair'].values()}
    require(len(r['hair']) == 3 and layers == {
        'M_SmokePearl': (20000, 480000), 'M_PearlRoots': (24000, 384000),
        'M_HoneyLowlights': (16000, 384000)}, 'three current hair layers')
    for name in layers:
        mat = r['materials'][name]
        ramp = mat['Soft anisotropic shine']
        require(mat['Roughness'] == 'linked/Soft anisotropic shine'
                and min(ramp[0][1], ramp[-1][1]) > ramp[2][1], 'hair roughness ' + name)
    require(len(r['cameras']) == 5 and len(r['lights']) >= 8, 'studio')
    require(abs(r['controls']['IrisScale'] - 1.081) < .0001, 'iris scale')
    require(abs(r['controls']['GazeOffset'] - .031) < .0001, 'gaze offset')
    for mat in ('M_Face', 'M_Body'):
        require(abs(r['materials'][mat]['Subsurface Weight'] - .192) < .0001, 'SSS ' + mat)


if __name__ == '__main__':
    if not bpy.data.filepath:
        raise RuntimeError('Load the intended .blend before running the probe')
    result = snapshot()
    if '--' in sys.argv and '--midnight' in sys.argv[sys.argv.index('--') + 1:]:
        validate_midnight(result)
    print('CHARACTER_PROBE=' + json.dumps(result, ensure_ascii=True, separators=(',', ':')))
