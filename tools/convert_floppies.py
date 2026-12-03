"""Convert TD0/TDO inputs to persistent MFI working images without replacing existing images."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('images', type=Path, nargs='+')
p.add_argument('--floptool', type=Path, default=root / 'build/floptool')
p.add_argument('--output-dir', type=Path, default=root / 'local/disks')
p.add_argument('--manifest', type=Path)
a = p.parse_args()
if not a.floptool.is_file():
    p.error('Build floptool first; see research/disk-persistence.md')
a.output_dir.mkdir(parents=True, exist_ok=True)
results = []
for source in a.images:
    source = source.resolve()
    if source.suffix.lower() not in ('.td0', '.tdo'):
        p.error(f'Expected a TD0/TDO source: {source}')
    source_hash = hashlib.sha256(source.read_bytes()).hexdigest()
    dest = a.output_dir.resolve() / (source.stem.lower() + '.mfi')
    converted = False
    if not dest.exists():
        with tempfile.TemporaryDirectory(prefix='.mfi-convert-', dir=a.output_dir) as temp:
            candidate = Path(temp) / dest.name
            subprocess.run([str(a.floptool.resolve()), 'flopconvert', 'td0', 'mfi', str(source), str(candidate)], check=True)
            subprocess.run([str(a.floptool.resolve()), 'identify', str(candidate)], check=True, stdout=subprocess.PIPE)
            # Publish only a completed conversion; never overwrite a working disk.
            try:
                os.link(candidate, dest)
                converted = True
            except FileExistsError:
                pass
    assert hashlib.sha256(source.read_bytes()).hexdigest() == source_hash, 'Source image changed'
    info = subprocess.run([str(a.floptool.resolve()), 'identify', str(dest)], check=True, text=True, stdout=subprocess.PIPE).stdout.strip()
    result = dict(source=str(source), sourceSHA256=source_hash, output=str(dest),
                  outputSHA256=hashlib.sha256(dest.read_bytes()).hexdigest(), converted=converted, identification=info)
    results.append(result)
    print(('Converted: ' if converted else 'Kept existing: ') + str(dest))
if a.manifest:
    a.manifest.write_text(json.dumps(results, indent=2) + '\n')
