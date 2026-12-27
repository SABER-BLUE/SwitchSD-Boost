from pathlib import Path
import zipfile, hashlib
root = Path(__file__).resolve().parent
sd = root / 'prebuilt/SD'
files = sorted(p for p in sd.rglob('*') if p.is_file())
assert len(files) == 10
sums = []
for lang in ('zh-CN', 'en'):
    archive = root / f'SwitchSD-Boost-R44-{lang}.zip'
    with zipfile.ZipFile(archive, 'w') as z:
        for p in files + [root / f'README.md', root / 'LICENSE', root / 'overlay/LICENSE', root / 'overlay/libtesla/LICENSE', root / 'bridge/libnx-LICENSE.md', root / 'kernel/LICENSE', root / 'emummc/LICENSE']:
            name = p.relative_to(sd.parent if p in files else root).as_posix()
            if lang == 'en' and p.suffix == '.ovl':
                p = root / 'prebuilt/English' / p.relative_to(sd)
            z.writestr(zipfile.ZipInfo(name), p.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
    sums.append(hashlib.sha256(archive.read_bytes()).hexdigest() + '  ' + archive.name)
(root / 'SHA256SUMS').write_bytes(('\n'.join(sums) + '\n').encode())
