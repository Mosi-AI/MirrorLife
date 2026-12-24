"""Read a Humanoit project, or search/verify an indexed Midnight library. Standard Python 3.10+."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import sys
import zipfile


def read_json(path):
    return json.loads(path.read_bytes())


def profile(path):
    """Only inspect the two parameter records. Never unpack geometry or load project code."""
    with zipfile.ZipFile(path) as z:
        def read(key):
            files = [f for f in z.infolist() if f.filename == key]
            if len(files) != 1 or files[0].file_size > 128 * 1024 * 1024:
                raise ValueError(f'Expected one bounded {key}')
            return json.loads(z.read(files[0]))
        project = read('project.json')
        wardrobe = read('wardrobe.json') if 'wardrobe.json' in z.namelist() else project.get('wardrobe', {})
    look = project['look']
    detail = project.get('detail', {})
    groom = look.get('groom') or {}
    def numeric(data):
        return {k: v for k, v in data.items() if type(v) in (float, int, bool)}
    def simple(data):
        return {k: v for k, v in data.items() if type(v) in (float, int, bool)
                or (isinstance(v, str) and len(v) < 100)}
    def pairs(data):
        return {side: numeric((data or {}).get(side, {})) for side in ('left', 'right')}
    keys = ('skin', 'lip', 'eye', 'brow', 'nail')
    return {
        'project': {k: project.get(k) for k in ('name', 'version', 'engine', 'preset')},
        'wardrobe': [item['name'] for item in wardrobe.get('items', [])],
        'look': {k: v for k, v in simple(look).items() if k.startswith(keys) or k in (
            'hairColor', 'renderStyle', 'keyPower', 'fillPower', 'ambientPower', 'edgePower',
            'lightAngle', 'keyElevation', 'keyShadow', 'exposure')},
        'creatorEyes': look.get('creatorEyes'),
        'creatorLashes': look.get('creatorLashes'),
        'anatomy': pairs(project.get('head', {}).get('anatomy')),
        'handDetail': pairs(look.get('handDetail')),
        'footDetail': pairs(look.get('footDetail')),
        'digits': pairs(project.get('digits')),
        'groom': simple(groom),
        'proportions': numeric(detail.get('proportions', {})),
        'abdomen': detail.get('abdomen'),
        'localContours': numeric(detail.get('localContours', {})),
        'support': {**pairs(detail.get('breasts')), 'support': (detail.get('breasts') or {}).get('physics', {}).get('support')},
        'pipelineSettings': look.get('pipelineSettings')
    }


def changes(a, b, path=''):
    if isinstance(a, dict) and isinstance(b, dict):
        for key in sorted(a.keys() | b.keys()):
            yield from changes(a.get(key), b.get(key), (path + '.' + key).lstrip('.'))
    elif a != b:
        yield dict(key=path, before=a, after=b)


def library(hint):
    p = (hint or Path.cwd()).resolve()
    if hint is not None:
        if not (p / 'library' / 'assets.json').is_file():
            raise ValueError('Provide the asset root containing library/assets.json')
        return p
    for parent in [p, *p.parents]:
        for suffix in ('', 'Midnight', 'projects/Midnight', 'humanoit/projects/Midnight',
                       'assets/humanoit/projects/Midnight', 'ROBOTLIFE/assets/humanoit/projects/Midnight'):
            candidate = parent / suffix
            if (candidate / 'library' / 'assets.json').is_file():
                inv = read_json(candidate / 'library' / 'assets.json')
                if inv.get('schema') == 'humanoit-library/1':
                    return candidate
    raise ValueError('No local catalog. Use --root <character directory> or native <file.humanoit>.')


def safe_path(base, key):
    rel = PurePosixPath(key)
    if not key or rel.is_absolute() or '..' in rel.parts or ':' in key or '\\' in key or rel.as_posix() != key:
        raise ValueError('Invalid relative path ' + key)
    resolved = (base / rel).resolve()
    if not resolved.is_relative_to(base):
        raise ValueError('Path leaves project ' + key)
    return resolved


def digest(p):
    h = hashlib.sha256()
    with p.open('rb') as f:
        for buf in iter(lambda: f.read(1024 * 1024), b''):
            h.update(buf)
    return h.hexdigest()


def scan(folder, deep):
    """List reusable source items under an explicitly selected local character."""
    folder = folder.resolve(strict=True)
    if not folder.is_dir():
        raise ValueError('Expected the character folder')
    groups = {'project': ('.humanoit', '.blend', '.uproject', '.usd', '.usda', '.usdc'),
              'mesh': ('.fbx', '.glb', '.gltf', '.obj'), 'groom': ('.abc',),
              'image': ('.png', '.tga', '.exr', '.jpg', '.jpeg', '.tif', '.tiff', '.hdr'),
              'engine': ('.umap', '.uasset')}
    kinds = {ext: group for group, exts in groups.items() for ext in exts}
    ignored = {'saved', 'deriveddatacache', 'intermediate', 'config', 'binaries', 'node_modules',
               'archive', 'runtime', 'upstream', 'privateassets', '__pycache__', 'vite-cache'}
    pending = [folder]
    while pending:
        current = pending.pop()
        for f in sorted(current.iterdir()):
            if f.name.startswith('.') or f.is_symlink() or (hasattr(f, 'is_junction') and f.is_junction()):
                continue
            if f.resolve() != f or not f.resolve().is_relative_to(folder):
                continue
            if f.is_dir():
                if f.name.casefold() not in ignored:
                    pending.append(f)
                continue
            group = kinds.get(f.suffix.casefold())
            if group and f.is_file():
                row = dict(path=f.relative_to(folder).as_posix(), kind=group, bytes=f.stat().st_size)
                if deep:
                    row['sha256'] = digest(f)
                yield row


def verify(base, catalog, deep):
    seen, errors = set(), []
    for entry in catalog['files']:
        key = entry['path']
        p = safe_path(base, key)
        if key.casefold() in seen:
            errors.append('duplicate ' + key)
        seen.add(key.casefold())
        if not p.is_file():
            errors.append('missing ' + key)
        elif not p.stat().st_size or p.stat().st_size != entry['bytes']:
            errors.append('size ' + key)
        elif deep and digest(p) != entry['sha256']:
            errors.append('content ' + key)
    if not seen:
        errors.append('empty catalog')
    if errors:
        raise ValueError('\n'.join(errors))
    if catalog['character'] != 'Midnight':
        return
    def need(cond, why):
        if not cond:
            raise ValueError(why)
    def local(key):
        need(key.casefold() in seen, 'Not indexed ' + key)
        return safe_path(base, key)
    stats = read_json(local('library/parameters.json'))
    viewer = base / 'library' / 'index.html'
    if viewer.is_file():
        html = viewer.read_text(encoding='utf-8')
        marker = '<script id="database" type="application/json">'
        need(html.count(marker) == 1, 'Library data not found in viewer')
        data = json.loads(html.partition(marker)[2].partition('</script>')[0])
        keys = ('path', 'status', 'category', 'label', 'note', 'tags', 'bytes')
        need(data['files'] == [{k: row[k] for k in keys} for row in catalog['files']], 'Viewer catalog is stale')
        need(data['params'] == stats, 'Viewer parameters are stale')
    source = 'MidnightStudio/SourceArt/'
    native = profile(local('Midnight-Home-Polished.humanoit'))
    need(native == stats['humanoit'], 'Native profile changed. Compare the files before updating references.')
    need(len(native['wardrobe']) == 10 and native['groom']['density'] == 20000, 'Wardrobe or native groom')
    ue, blend = stats['unreal']['report'], stats['blender']
    fig = read_json(local(source + 'figure.json'))
    spec = read_json(local(source + 'surfaces.json'))
    need(sum(fig['triangles'].values()) == 3436412 and ue['total'] == 3436411, 'Mesh totals')
    for group, n in fig['triangles'].items():
        local(source + 'SM_' + group + '.fbx')
        need(ue['parts'][group]['triangles'] == n - int(group == 'Face'), 'UE triangles ' + group)
        need(blend['groups'][group]['triangles'] == n, 'Blender triangles ' + group)
        for label in ue['parts'][group]['materials']:
            need(label.removeprefix('M_') in spec['materials'], 'Unknown slot ' + label)
    textures = {name for name in ue['textures']}
    need(len(textures) == 23 and len(blend['maps']) == 23, 'Map count')
    for t in textures:
        p = local(source + 'Maps/' + t + '.png')
        with p.open('rb') as f:
            header = f.read(24)
        res = [int.from_bytes(header[i:i + 4], 'big') for i in (16, 20)]
        b = blend['maps'][p.name]
        need(b['pixels'] == res and b['present'], 'Map dimensions ' + p.name)
        need(b['color_space'] == ('sRGB' if t.endswith('_C') else 'Non-Color'), 'Color space ' + p.name)
    need(len(ue['views']) == 16, 'Camera count')
    for cam in ue['views']:
        local(catalog['current'] + '/ue5/' + cam.split('/')[-1].strip() + '.png')
    hairs = stats['unreal']['layers']
    for label, props in hairs.items():
        p = local(source + label + '.abc')
        with p.open('rb') as f:
            need(f.read(5) == b'Ogawa', 'Alembic header ' + label)
        need(props['strands'] == ue[props['report_key']], 'Layer count ' + label)
    need(len(hairs) == 3 and sum(layer['strands'] for layer in hairs.values()) == ue['strands']
         == sum(layer['strands'] for layer in blend['hair'].values()) == 60000, 'Hair total')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, help='Asset root, e.g. the Midnight folder')
    sub = parser.add_subparsers(dest='op', required=True)
    sub.add_parser('locate')
    files = sub.add_parser('scan', help='List model assets in one specific character folder')
    files.add_argument('folder', type=Path)
    files.add_argument('--deep', action='store_true')
    ls = sub.add_parser('find')
    ls.add_argument('text', nargs='*')
    ls.add_argument('--status', choices=['current', 'source', 'history', 'tool'])
    ls.add_argument('--json', action='store_true')
    check = sub.add_parser('verify')
    check.add_argument('--deep', action='store_true', help='Recompute every SHA-256')
    read = sub.add_parser('native')
    read.add_argument('file', type=Path)
    read.add_argument('--section')
    diff = sub.add_parser('diff')
    diff.add_argument('old', type=Path)
    diff.add_argument('new', type=Path)
    opts = parser.parse_args()
    if opts.op == 'scan':
        print(json.dumps(sorted(scan(opts.folder, opts.deep), key=lambda x: x['path']),
                         ensure_ascii=False, indent=2))
        return
    if opts.op == 'native':
        data = profile(opts.file)
        if opts.section:
            for key in opts.section.split('.'):
                data = data[key]
        print(json.dumps(data, ensure_ascii=False, indent=2))
        return
    if opts.op == 'diff':
        print(json.dumps(list(changes(profile(opts.old), profile(opts.new))), ensure_ascii=False, indent=2))
        return
    base = library(opts.root)
    catalog = read_json(base / 'library' / 'assets.json')
    if catalog.get('schema') != 'humanoit-library/1':
        raise ValueError('Unknown asset catalog schema')
    if opts.op == 'locate':
        print(base)
    elif opts.op == 'verify':
        verify(base, catalog, opts.deep)
        print('OK', len(catalog['files']), 'files', 'SHA256' if opts.deep else 'paths and sizes',
              '+ catalog cross-checks for', catalog['character'])
    else:
        matches = []
        for item in catalog['files']:
            s = ' '.join([item['path'], item['label'], item['category'], item['note'], *item['tags']]).casefold()
            if opts.status and opts.status != item['status']:
                continue
            if all(t.casefold() in s for t in opts.text):
                safe_path(base, item['path'])
                matches.append(item)
        if opts.json:
            print(json.dumps(matches, ensure_ascii=False, indent=2))
        else:
            for item in matches:
                print(item['status'], item['label'], item['path'], sep='\t')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile) as error:
        sys.exit(f'Error: {error}')
