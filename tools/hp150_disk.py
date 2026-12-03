#!/usr/bin/env python3
"""Copy host files into HP-150 CHDs and create blank MAME media."""
import argparse
from datetime import datetime
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from fat_hpi import Volume

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = ROOT / 'local/disks/150loaded.chd'
OFFSET = 32768


def digest(data):
    return hashlib.sha256(data).hexdigest()


def run(*args):
    env = dict(os.environ, MTOOLS_SKIP_CHECK='1')
    env['LD_LIBRARY_PATH'] = str(ROOT / 'build/lib') + ':' + env.get('LD_LIBRARY_PATH', '')
    subprocess.run([str(a) for a in args], env=env, check=True, stdout=subprocess.DEVNULL)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, default=DEFAULT, help='CHD to read or update')
    sub = parser.add_subparsers(dest='command', required=True)
    put = sub.add_parser('put', help='copy one or more host files into an existing DOS directory')
    put.add_argument('files', type=Path, nargs='+')
    put.add_argument('--to', default='/', help='DOS directory, e.g. /TYPE')
    put.add_argument('--replace', action='store_true', help='allow replacing existing files')
    ls = sub.add_parser('ls', help='list files in the CHD')
    ls.add_argument('path', nargs='?', default='/')
    mkdir = sub.add_parser('mkdir', help='create a DOS directory')
    mkdir.add_argument('path')
    for command in ['new-floppy', 'new-hard']:
        new = sub.add_parser(command, help='create unformatted media for guest initialization')
        new.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.command == 'new-floppy':
        # MAME mfi_format header and zero-sized entries represent blank tracks.
        data = struct.pack('<16s4I', b'MAMEFLOPPYIMAGE\0\0', 80, 2, 0x20203533, 0x44445344)
        with args.output.open('xb') as f:
            f.write(data + bytes(80 * 2 * 16))
        print(f'Created unformatted 80-cylinder double-sided MFI: {args.output}')
        return
    chdman = ROOT / 'build/chdman'
    if args.command == 'new-hard':
        if args.output.exists():
            parser.error('output already exists')
        run(chdman, 'createhd', '-o', args.output, '-chs', '612,4,32', '-ss', '256', '-c', 'none')
        print(f'Created blank HP9134D CHD: {args.output}')
        return
    image = args.image.resolve()
    if args.command != 'ls' and image.is_relative_to(ROOT / 'originals'):
        parser.error('choose a working copy outside originals/')
    # Refuse to replace a mounted image. Linux exposes open image descriptors here.
    for proc in Path('/proc').glob('[0-9]*/fd'):
        try:
            if any(fd.resolve() == image for fd in proc.iterdir()):
                parser.error('image is open by another process; close MAME first')
        except (OSError, PermissionError):
            pass
    before_hash = digest(image.read_bytes())
    with tempfile.TemporaryDirectory(prefix='.hp150-disk-', dir=image.parent) as temp:
        work = Path(temp)
        raw = work / 'disk.raw'
        run(chdman, 'extracthd', '-i', image, '-o', raw)
        physical = raw.read_bytes()
        sectors = struct.unpack_from('<H', physical, OFFSET + 19)[0]
        volume = physical[OFFSET:OFFSET + sectors * 256]
        old = Volume(volume).audit()
        vol = work / 'volume.img'
        vol.write_bytes(volume)
        target = getattr(args, 'to', getattr(args, 'path', '/')).replace('\\', '/').strip('/')
        if ':' in target or '..' in target.split('/'):
            parser.error('use a DOS path without a drive letter or ..')
        if args.command == 'ls':
            run_args = ['mdir', '-i', vol, '::/' + target]
            env = dict(os.environ, MTOOLS_SKIP_CHECK='1')
            subprocess.run([str(a) for a in run_args], env=env, check=True)
            return
        changed = set()
        if args.command == 'mkdir':
            run('mmd', '-i', vol, '::/' + target)
        else:
            sources = []
            for source in args.files:
                name = source.name.upper()
                pieces = name.split('.')
                if not source.is_file() or len(pieces) > 2 or not 1 <= len(pieces[0]) <= 8 or (len(pieces) == 2 and not 1 <= len(pieces[1]) <= 3) or any(c not in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_$~!#%&-{}()@\'.' for c in name):
                    parser.error(f'file must have a DOS 8.3 name: {source}')
                dest = '/'.join(filter(None, [target.upper(), name]))
                if dest in changed or (dest in old['files'] and not args.replace):
                    parser.error(f'{dest} already exists; use --replace to overwrite')
                changed.add(dest)
                sources.append((source, dest, digest(source.read_bytes())))
            for source, dest, expected in sources:
                run('mcopy', '-o', '-m', '-i', vol, source.resolve(), '::/' + dest)
        after_volume = vol.read_bytes()
        new = Volume(after_volume).audit()
        if new['crosslinks'] or new['lostClusters'] != old['lostClusters']:
            raise RuntimeError('FAT integrity check failed')
        for name, entry in old['files'].items():
            if name not in changed and new['files'].get(name) != entry:
                raise RuntimeError(f'existing file changed: {name}')
        if args.command == 'put':
            for source, dest, expected in sources:
                if new['files'].get(dest, {}).get('sha256') != expected:
                    raise RuntimeError(f'copy verification failed: {dest}')
        raw.write_bytes(physical[:OFFSET] + after_volume + physical[OFFSET + len(volume):])
        candidate = work / 'updated.chd'
        run(chdman, 'createhd', '-i', raw, '-o', candidate, '-chs', '612,4,32', '-ss', '256', '-c', 'none')
        roundtrip = work / 'roundtrip.raw'
        run(chdman, 'extracthd', '-i', candidate, '-o', roundtrip)
        if roundtrip.read_bytes() != raw.read_bytes() or digest(image.read_bytes()) != before_hash:
            raise RuntimeError('CHD verification failed or source changed during operation')
        backup = ROOT / 'backups/disk-tool' / (datetime.now().strftime('%Y%m%d-%H%M%S-%f') + '-' + image.name)
        backup.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(image, backup)
        os.replace(candidate, image)
        print(f'Updated {image}\nBackup: {backup}')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, AssertionError, RuntimeError, subprocess.CalledProcessError) as error:
        raise SystemExit(f'Disk operation failed: {error}')
