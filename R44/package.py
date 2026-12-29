from pathlib import Path
import zipfile, hashlib
root = Path(__file__).resolve().parent
sd = root / 'prebuilt/SD'
files = sorted(p for p in sd.rglob('*') if p.is_file())
assert len(files) == 11
sums = []
for lang in ('zh-CN', 'en'):
    archive = root / f'SwitchSD-Boost-R45-Lite-{lang}.zip'
    with zipfile.ZipFile(archive, 'w') as z:
        # All release assets use SD/ as their only top-level directory.
        for p in files:
            name = p.relative_to(sd.parent).as_posix()
            if lang == 'en' and p.suffix == '.ovl':
                p = root / 'prebuilt/English' / p.relative_to(sd)
            z.writestr(zipfile.ZipInfo(name), p.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
        assert z.namelist() == [p.relative_to(sd.parent).as_posix() for p in files]
    sums.append(hashlib.sha256(archive.read_bytes()).hexdigest() + '  ' + archive.name)
    patch = root / f'R45-Lite-Overlay-{lang}.zip'
    name = 'SD/switch/.overlays/SwitchSD166.ovl'
    with zipfile.ZipFile(archive) as src, zipfile.ZipFile(patch,'w') as out:
        out.writestr(zipfile.ZipInfo(name),src.read(name),compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(patch) as z:
        assert z.namelist() == [name] and z.testzip() is None
    sums.append(hashlib.sha256(patch.read_bytes()).hexdigest() + '  ' + patch.name)
(root / 'SHA256SUMS').write_bytes(('\n'.join(sums) + '\n').encode())
