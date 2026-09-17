#!/usr/bin/env python3
"""Build the pinned downstream mpv locally; never install packages or files globally."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import tarfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]


def prepare():
    lock = json.loads((ROOT / 'native/upstream.json').read_text())
    work = ROOT / '.build'
    work.mkdir(exist_ok=True)
    source = work / ('mpv-' + lock['version'])
    stamp = source / '.ugreen-source'
    patch = ROOT / 'native/patches/0001-ugreen-processing.patch'
    digest = hashlib.sha256(patch.read_bytes()).hexdigest()
    if not stamp.exists() or stamp.read_text().strip() != digest:
        archive = urllib.request.urlopen(lock['url'], timeout=60).read()
        if hashlib.sha256(archive).hexdigest() != lock['sha256']:
            raise RuntimeError('Pinned upstream archive checksum mismatch')
        # This directory is reserved for this helper; no checkout or user source lives here.
        if source.exists():
            shutil.rmtree(source)
        with tarfile.open(fileobj=io.BytesIO(archive), mode='r:gz') as bundle:
            bundle.extractall(work, filter='data')
        subprocess.run(['patch', '-p1', '--batch', '-i', str(patch)], cwd=source, check=True)
        stamp.write_text(digest + '\n')
    destination = source / 'video/out/ugreen'
    destination.mkdir(exist_ok=True)
    for path in (ROOT / 'native').iterdir():
        if path.suffix in ('.c', '.cpp', '.h'):
            shutil.copy2(path, destination / path.name)
    shader = (ROOT / 'native/processing.glsl').read_text()
    (destination / 'processing.inc').write_text('\n'.join(json.dumps(line + '\n') for line in shader.splitlines()) + '\n')
    return source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare-only', action='store_true')
    args = parser.parse_args()
    source = prepare()
    if args.prepare_only:
        print(source)
        return
    build = ROOT / '.build/native-build'
    # No dependency downloads through Meson. Missing development packages are an explicit error.
    cmd = ['meson', 'setup', str(build), str(source), '--wrap-mode=nodownload',
           '-Dugreen=true', '-Dgpl=true', '-Dlibmpv=false', '-Dtests=false']
    if (build / 'meson-private/coredata.dat').exists():
        cmd.insert(2, '--reconfigure')
    subprocess.run(cmd, cwd=ROOT, check=True)
    subprocess.run(['meson', 'compile', '-C', str(build)], cwd=ROOT, check=True)
    print('Built:', build / 'mpv')


if __name__ == '__main__':
    main()
