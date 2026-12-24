"""Prepare a local Midnight interchange ZIP from verified current sources. Does not upload."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import zipfile

from character import digest, library, read_json, safe_path, verify


INSIDE = 'Midnight/'
INDEX = INSIDE + 'library/exchange.json'


def selection(folder, catalog):
    verify(folder, catalog, False)
    if catalog.get('schema') != 'humanoit-library/1' or catalog['character'] != 'Midnight':
        raise ValueError('This exchange recipe is for the indexed Midnight project')
    source = 'MidnightStudio/SourceArt/'
    spec = read_json(folder / 'library' / 'parameters.json')['unreal']
    exact = {'library/parameters.json'}
    exact.update(source + name for name in ('Midnight.blend', 'figure.json', 'surfaces.json',
                                            'Surface-notices.txt', 'Groom-notices.txt'))
    exact.update(source + 'SM_' + name + '.fbx' for name in spec['report']['parts'])
    exact.update(source + name + '.abc' for name in spec['layers'])
    exact.update(source + 'Maps/' + name + '.png' for name in spec['report']['textures'])
    exact.update(catalog['current'] + '/ue5/' + name + '.png' for name in (
        'Portrait', 'Figure', 'Hands', 'Sandals', 'Crown', 'FaceTurn', 'Waist', 'Bodice', 'Eyes'))
    selected = {item['path']: item for item in catalog['files']
                if item['status'] == 'current' and item['path'] in exact}
    if set(selected) != exact or len(selected) != 48:
        raise ValueError('Missing or unexpected exchange files')
    return selected


def check(archive, selected=None):
    with zipfile.ZipFile(archive) as z:
        if z.getinfo(INDEX).file_size > 256 * 1024:
            raise ValueError('Check exchange manifest')
        record = json.loads(z.read(INDEX))
        if selected is None:
            selected = {row['path']: row for row in record['files']}
            if len(selected) != 48 or len(record['files']) != 48:
                raise ValueError('Unexpected number of files')
            for key in selected:
                if not key or '..' in key.split('/') or key.startswith('/') or ':' in key or '\\' in key:
                    raise ValueError('Unsafe member ' + key)
        expected = {INSIDE + path for path in selected} | {INDEX}
        if len(z.infolist()) != len(expected) or set(z.namelist()) != expected:
            raise ValueError('Unexpected ZIP contents')
        if record['files'] != list(selected.values()):
            raise ValueError('Unexpected exchange inventory')
        for path, item in selected.items():
            entry = z.getinfo(INSIDE + path)
            if entry.file_size != item['bytes']:
                raise ValueError('Size differs ' + path)
            sha = hashlib.sha256()
            with z.open(entry) as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''):
                    sha.update(block)
            if sha.hexdigest() != item['sha256']:
                raise ValueError('Hash differs ' + path)


def create(archive, folder, items, rev):
    if archive.suffix.lower() != '.zip':
        raise ValueError('Provide a new .zip file in an existing delivery directory')
    for key, row in items.items():
        if digest(safe_path(folder, key)) != row['sha256']:
            raise ValueError('Source changed ' + key)
    record = {'revision': rev, 'open': 'MidnightStudio/SourceArt/Midnight.blend',
              'base': 'Midnight', 'maps': 'MidnightStudio/SourceArt/Maps',
              'scene': 'Static clothed character. Open the .blend with its Maps folder alongside.',
              'notices': ['MidnightStudio/SourceArt/Surface-notices.txt',
                          'MidnightStudio/SourceArt/Groom-notices.txt'],
              'files': list(items.values())}
    # Exclusive open also protects against pre-existing user files and symlinks.
    out = archive.open('xb')
    try:
        with out, zipfile.ZipFile(out, 'w', allowZip64=True) as z:
            for key in items:
                method = zipfile.ZIP_DEFLATED if key.endswith(('.json', '.txt', '.abc')) else zipfile.ZIP_STORED
                z.write(safe_path(folder, key), INSIDE + key, compress_type=method, compresslevel=3)
            z.writestr(INDEX, json.dumps(record, ensure_ascii=False, indent=2).encode('utf8'))
        check(archive, items)
    except BaseException:
        # Only the new incomplete archive opened by this call is eligible.
        archive.unlink(missing_ok=True)
        raise


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=Path)
    choice = p.add_mutually_exclusive_group(required=True)
    choice.add_argument('--out', type=Path, help='Create a new archive. Existing files are refused.')
    choice.add_argument('--check', type=Path, help='Compare an existing archive with the local catalog.')
    args = p.parse_args()
    if args.check and args.root is None:
        check(args.check)
        print('OK 48 files verified against the embedded exchange inventory')
        return
    folder = library(args.root)
    catalog = read_json(folder / 'library' / 'assets.json')
    items = selection(folder, catalog)
    if args.out:
        create(args.out, folder, items, catalog['revision'])
    else:
        check(args.check, items)
    print('OK', len(items), 'verified files and one exchange inventory')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, zipfile.BadZipFile) as error:
        sys.exit(f'Error: {error}')
