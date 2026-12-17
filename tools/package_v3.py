#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Package the committed V3 binaries with their corresponding source."""
import hashlib
import io
import subprocess
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
out = root / 'release'
base = 'SwitchSD-Boost-DDR166-Idle-v3'
def git(*args):
    return subprocess.check_output(['git', *args], cwd=root)

def digest(data):
    return hashlib.sha256(data).hexdigest()

if git('status', '--porcelain', '--untracked-files=no'):
    raise SystemExit('Commit or set aside tracked changes before packaging.')
out.mkdir(exist_ok=True)
prefix = 'SwitchSD-Boost/'
archive = git('archive', '--format=zip', '--prefix='+prefix, 'HEAD')
source = out / (base+'-Source.zip')
package = out / (base+'-Release.zip')
with zipfile.ZipFile(io.BytesIO(archive)) as z:
    def read(name):
        return z.read(prefix+name)
    files = {}
    for line in read('prebuilt/SHA256SUMS').decode().splitlines():
        sha, name = line.split('  ', 1)
        data = read('prebuilt/'+name)
        if digest(data) != sha:
            raise SystemExit('Hash mismatch: '+name)
        files[name] = data
    for name in ['LICENSE', 'README.md', 'CHANGELOG.md', 'NOTICE.md', 'docs/EN.md', 'docs/BUILD.md']:
        files[name] = read(name)
    files['SOURCE/'+source.name] = archive
    files['COMMIT.txt'] = git('rev-parse', 'HEAD')
    files['SHA256SUMS'] = ''.join(f'{digest(data)}  {name}\n' for name,data in files.items()).encode()
    date = z.getinfo(prefix+'README.md').date_time
source.write_bytes(archive)
with zipfile.ZipFile(package, 'w') as z:
    for name, data in files.items():
        z.writestr(zipfile.ZipInfo(name, date), data, compress_type=zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(package) as z:
    if z.testzip() or any(z.read(name)!=data for name,data in files.items()):
        raise SystemExit('Release verification failed')
(out/'SHA256SUMS').write_text(''.join(f'{digest(f.read_bytes())}  {f.name}\n' for f in [source,package]), encoding='ascii')
print((out/'SHA256SUMS').read_text())
