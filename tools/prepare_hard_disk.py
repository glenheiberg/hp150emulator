"""Wrap an HPDrive logical HPI in the native HP9133D/9134D service area and writable CHD.

See research/hard-disk.md. Existing working images are never replaced.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CYLINDERS, HEADS, SECTORS, SECTOR_BYTES = 612, 4, 32, 256
USER_START = HEADS * SECTORS
USER_BLOCKS = 57984


def describe_hpi(data):
    assert data[:3] == bytes.fromhex('eb 1c 90'), 'Expected HP-150 filesystem header'
    bps, spc, reserved, fats, entries, total, media, spf = struct.unpack_from('<HBHBHHBH', data, 11)
    assert bps == SECTOR_BYTES and len(data) == total*bps
    assert 0 < total <= USER_BLOCKS and spc and fats == 2
    fat_start = reserved*bps
    assert data[fat_start:fat_start+spf*bps] == data[fat_start+spf*bps:fat_start+2*spf*bps]
    root = (reserved+fats*spf)*bps
    names = []
    for pos in range(root, root+entries*32, 32):
        e = data[pos:pos+32]
        if not e[0]:
            break
        if e[0] != 229:
            names.append(e[:11].decode('ascii', errors='replace'))
    assert all(name in names for name in ['IO      SYS', 'MSDOS   SYS', 'COMMAND COM', 'CHKDSK  EXE'])
    extents = []
    for pos in range(bps, bps*2, 8):
        count, start, offset, segment = struct.unpack_from('<4H', data, pos)
        if count == 0xffff:
            break
        assert count and start+count <= total
        block = data[start*bps:(start+count)*bps]
        extents.append(dict(block=start, count=count, segment=segment, offset=offset,
                            sha256=hashlib.sha256(block).hexdigest()))
    return dict(bytesPerSector=bps, sectorsPerCluster=spc, totalSectors=total,
                reservedSectors=reserved, sectorsPerFAT=spf, rootEntries=entries,
                media=media, rootNames=names, bootExtents=extents)


def physical_image(data):
    describe_hpi(data)
    physical = bytearray(CYLINDERS*HEADS*SECTORS*SECTOR_BYTES)
    start = USER_START*SECTOR_BYTES
    physical[start:start+len(data)] = data
    # ROM table: service cylinders 0 and 610, diagnostic cylinder 611.
    # CE22/CDDF/CD8C: duplicate spare tables at 0/2, information tables at 1/3.
    for cylinder in (0, 610):
        base = cylinder*HEADS*SECTORS*SECTOR_BYTES
        for sector in (0, 2):
            pos = base+sector*SECTOR_BYTES
            physical[pos:pos+SECTOR_BYTES] = b'\xff'*SECTOR_BYTES
        for sector in (1, 3):
            pos = base+sector*SECTOR_BYTES
            # F0 = formatted; interleave 7; other parameters zero, eight volumes.
            physical[pos:pos+32] = bytes.fromhex('f0 07 00 00')*8
    assert physical[start:start+len(data)] == data
    return physical


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image', type=Path, default=ROOT/'originals/150loaded.hpi')
    p.add_argument('--output', type=Path, default=ROOT/'local/disks/150loaded.chd')
    p.add_argument('--chdman', type=Path, default=ROOT/'build/chdman')
    a = p.parse_args()
    source = a.image.read_bytes()
    info = describe_hpi(source)
    dest = a.output.resolve()
    assert dest != a.image.resolve() and not dest.is_relative_to(ROOT/'originals')
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists():
        print(f'Kept existing working disk: {dest}')
        return
    env = dict(os.environ)
    env['LD_LIBRARY_PATH'] = str(ROOT/'build/lib')+os.pathsep+env.get('LD_LIBRARY_PATH', '')
    with tempfile.TemporaryDirectory(prefix='.hard-convert-', dir=dest.parent) as temp:
        temp = Path(temp)
        raw, chd, extracted = temp/'physical.raw', temp/'disk.chd', temp/'roundtrip.raw'
        raw.write_bytes(physical_image(source))
        subprocess.run([str(a.chdman.resolve()), 'createhd', '-i', str(raw), '-o', str(chd),
                        '-chs', '612,4,32', '-ss', '256', '-c', 'none'], check=True, env=env)
        subprocess.run([str(a.chdman.resolve()), 'extracthd', '-i', str(chd), '-o', str(extracted)],
                       check=True, env=env)
        assert raw.read_bytes() == extracted.read_bytes(), 'CHD round-trip mismatch'
        manifest = dict(source=str(a.image.resolve()), sourceSHA256=hashlib.sha256(source).hexdigest(),
                        output=str(dest), initialCHDSHA256=hashlib.sha256(chd.read_bytes()).hexdigest(),
                        physicalGeometry=dict(cylinders=612, heads=4, sectors=32, sectorBytes=256),
                        logicalOffsetBytes=USER_START*SECTOR_BYTES, hpi=info, roundTripVerified=True)
        # Atomic no-replace publication; never erase accumulated guest writes.
        os.link(chd, dest)
        dest.with_suffix('.conversion.json').write_text(json.dumps(manifest, indent=2)+'\n')
    assert a.image.read_bytes() == source
    print(f'Created writable hard disk: {dest}')


if __name__ == '__main__':
    main()
