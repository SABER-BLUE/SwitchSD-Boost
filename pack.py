from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256
import ast,struct,sys
if not __debug__ or sys.argv[1:] not in ([],['--prebuilt']):
    raise SystemExit('Use python3 pack.py [--prebuilt] with assertions enabled')
prebuilt = '--prebuilt' in sys.argv
dest=Path('release')
dest.mkdir(exist_ok=True)
def archive(name,files):
    path=dest/('SwitchSD-Boost-R10-'+name+'.zip')
    with ZipFile(path,'w',ZIP_DEFLATED,compresslevel=9) as z:
        for key,src in sorted(files.items()):z.write(src,key)
    with ZipFile(path) as z:
        assert z.testzip() is None and set(z.namelist())==set(files)
        for key,src in files.items():assert z.read(key)==Path(src).read_bytes()
    return sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n'
module = Path('prebuilt/Hekate/bootloader/sys/emummc.kipm' if prebuilt else 'dist-idle166/emummc.kipm')
data=module.read_bytes()
assert len(data)==393344 and b'S166/1 ' in data and b'/S166.REQ' in data
def verify(path,title,version):
    data=path.read_bytes()
    end=struct.unpack_from('<I',data,24)[0]
    assert data[16:20]==b'NRO0' and data[end:end+4]==b'ASET'
    off,size=struct.unpack_from('<QQ',data,end+24)
    nacp=data[end+off:end+off+size]
    assert size==len(nacp)==16384
    assert nacp.startswith(title.encode()+b'\0') and nacp[0x3060:].startswith(version.encode()+b'\0')
    assert b'BoostGuard' not in data
    return data[:end]

def check_marker(name, head):
    path = Path('prebuilt/Hekate') / name
    assert path.read_bytes() == head.ljust(511,b' ')+b'\n', name
    return path

def marker_head(name):
    head = ast.literal_eval(Path('emummc/source/emuMMC',name).read_text()).encode()
    assert head in data
    return head

assert b'/S166.DIA' in data and b'S166D/1 ' in data and b'S166T/1 ' in data
shared = {
    'SD/bootloader/sys/emummc.kipm': module,
    'SD/S166.INI': check_marker('S166.INI',marker_head('panel_marker.inc')),
    'SD/S166.DIA': check_marker('S166.DIA',marker_head('diag_marker.inc')),
    'SD/S166.REQ': check_marker('S166.REQ',b'S166-v1:000000000ffffffff'),
    'LICENSE': Path('LICENSE'),
    'NOTICE.md': Path('NOTICE.md'),
    'Overlay-LICENSE.txt': Path('overlay/LICENSE'),
    'Tesla-LICENSE.txt': Path('overlay/libtesla/LICENSE'),
    'docs/R10.md': Path('docs/R10.md'),
}
sums=''
for lang in ('zh-CN','en'):
    plug = (Path('prebuilt')/lang/'switch/.overlays' if prebuilt else Path('overlay/build')/lang)/'SwitchSD166.ovl'
    image=verify(plug,'SwitchSD DDR166 ('+lang+')','1.0.4')
    for token in ['S166T/1 ', '/S166.REQ','/S166.INI','/S166.DIA','swipe_to_open','DDR166 1.0.4',
        '首错重试成功' if lang=='zh-CN' else 'Retry OK']:
        assert token.encode() in image,token
    sums+=archive(lang,{**shared,'SD/switch/.overlays/SwitchSD166.ovl':plug,
        'README.md':Path('README.md' if lang=='zh-CN' else 'docs/EN.md'),
        'Overlay.md':Path('overlay/README.md' if lang=='zh-CN' else 'overlay/README-en.md')})
# The corresponding complete source is GitHub's archive of the release tag.
(dest/'SHA256SUMS').write_bytes(sums.encode())
print(sums)
