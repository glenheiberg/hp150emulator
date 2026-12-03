#!/usr/bin/env python3
"""Audit the source-only release's tracked files and reachable history.

Reports paths/categories, never matched credential values. This is a heuristic
check, not a guarantee against all secrets or copied proprietary content.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

FIXTURE = 'fixtures/cmos-release-d.bin'
FIXTURE_SHA = 'fc3ec6b70cbbdf12ea56f71729132c513e809aa4315ce97cc2feda4b47d0f607'
DENIED_DIRS = {'originals', 'local', 'build', 'runs', 'backups', 'research', 'native',
               '.aws', '.ssh', '.codex', '.agents', '.venv', '__pycache__'}
DENIED_SUFFIXES = {'.rom', '.bin', '.exe', '.com', '.td0', '.tdo', '.hpi', '.chd',
                   '.mfi', '.ima', '.img', '.raw', '.iso', '.hp1', '.pdf', '.zip',
                   '.7z', '.gz', '.tar', '.wav', '.bmp', '.jpg', '.png', '.pem', '.key'}
PATTERNS = {
    'private-key': rb'-----BEGIN (?:RSA |OPENSSH |EC |DSA )?PRIVATE KEY-----',
    'github-token': rb'\b(?:gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{40,})\b',
    'aws-access-key': rb'\b(?:AKIA|ASIA)[A-Z0-9]{16}\b',
    'service-token': rb'\b(?:sk-proj-[A-Za-z0-9_-]{30,}|xox[baprs]-[A-Za-z0-9-]{20,})\b',
    'credential-url': rb'https?://[^\s/"<>]+:[^\s/@"<>]+@',
}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[1])
    a = p.parse_args()
    repo = a.repo.resolve()
    def git(*args):
        return subprocess.check_output(['git', '-C', str(repo), *args])
    failures = []
    def inspect(path, data, context):
        parts = Path(path).parts
        if path == FIXTURE:
            if len(data) != 256 or hashlib.sha256(data).hexdigest() != FIXTURE_SHA:
                failures.append([context, path, 'unexpected CMOS fixture'])
            return
        if (any(v in DENIED_DIRS for v in parts) or Path(path).suffix.lower() in DENIED_SUFFIXES
                or Path(path).name.startswith('.env')):
            failures.append([context, path, 'excluded path/type'])
        if b'\0' in data:
            failures.append([context, path, 'unapproved binary'])
        for category, pattern in PATTERNS.items():
            if re.search(pattern, data):
                failures.append([context, path, category])
    tracked = git('ls-files', '-z').decode().split('\0')
    for path in filter(None, tracked):
        f = repo/path
        if f.is_symlink():
            failures.append(['working tree', path, 'symlink requires review'])
        elif f.exists():
            inspect(path, f.read_bytes(), 'working tree')
        else:
            failures.append(['working tree', path, 'missing tracked file'])
    # Retain every path for blobs reused under different filenames.
    versions = set()
    for revision in git('rev-list', '--all').decode().splitlines():
        for entry in git('ls-tree', '-r', '-z', revision).split(b'\0'):
            if not entry:
                continue
            meta, path = entry.split(b'\t', 1)
            mode, kind, sha = meta.split()
            name = path.decode()
            if kind != b'blob' or mode == b'120000':
                failures.append(['history', name, 'non-regular file requires review'])
            else:
                versions.add((sha.decode(), name))
    proc = subprocess.Popen(['git', '-C', str(repo), 'cat-file', '--batch'],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    try:
        for sha, path in sorted(versions):
            proc.stdin.write((sha+'\n').encode()); proc.stdin.flush()
            header = proc.stdout.readline().split()
            size = int(header[2])
            data = proc.stdout.read(size); proc.stdout.read(1)
            inspect(path, data, 'history')
    finally:
        proc.stdin.close(); proc.wait()
    print(json.dumps(dict(trackedFiles=len(list(filter(None, tracked))),
                          historicalFileVersions=len(versions), findings=failures), indent=2))
    if failures:
        raise SystemExit(1)

if __name__ == '__main__':
    main()
