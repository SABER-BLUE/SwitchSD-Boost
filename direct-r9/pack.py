from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256
dest=Path('release')
dest.mkdir(exist_ok=True)
def archive(name,files):
    path=dest/('SwitchSD-DDR166-Direct-R9-'+name+'.zip')
    with ZipFile(path,'w',ZIP_DEFLATED,compresslevel=9) as z:
        for key,src in sorted(files.items()):z.write(src,key)
    with ZipFile(path) as z:
        assert z.testzip() is None and set(z.namelist())==set(files)
        for key,src in files.items():assert z.read(key)==Path(src).read_bytes()
    return sha256(path.read_bytes()).hexdigest()+'  '+path.name+'\n'
doc={k:Path(k) for k in ['README.md','LICENSE','NOTICE.md']}
module=Path('dist-idle166/emummc.kipm')
data=module.read_bytes()
assert len(data)==393344 and b'S166/1 ' in data and b'/S166.REQ' in data
import ast,struct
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

tag=ast.literal_eval(Path('emummc/source/emuMMC/diag_marker.inc').read_text()).encode()
assert tag in data and b'/S166.DIA' in data and b'S166D/1 ' in data
marker=Path('dist-idle166/S166.DIA')
marker.write_bytes(tag.ljust(511,b' ')+b'\n')
sums=''
for lang in ('zh-CN','en'):
    plug=Path('overlay/build')/lang/'SwitchSD166.ovl'
    image=verify(plug,'SwitchSD DDR166 ('+lang+')','1.0.3')
    for token in ['/S166.REQ','/S166.INI','/S166.DIA','swipe_to_open','DDR166 1.0.3',
        '首错重试成功' if lang=='zh-CN' else 'Retry OK']:
        assert token.encode() in image,token
    sums+=archive('Update-'+lang,{**doc,'bootloader/sys/emummc.kipm':module,
        'S166.DIA':marker,'switch/.overlays/SwitchSD166.ovl':plug,
        'Overlay-LICENSE.txt':Path('overlay/LICENSE'),'Tesla-LICENSE.txt':Path('overlay/libtesla/LICENSE'),
        'Overlay.md':Path('overlay/README.md' if lang=='zh-CN' else 'overlay/README-en.md')})
source={**doc,**{k:Path(k) for k in 'check.c repeat.c wake_test.c check_overlay.cpp controller.hpp status.hpp build.sh local-overlay.sh language.h flags.txt verify.py test-offline.sh pack.py'.split()}}
for folder in ['emummc','tools','overlay']:
    for file in Path(folder).rglob('*'):
        if file.is_file() and '__pycache__' not in file.parts and 'build' not in file.parts:source[file.as_posix()]=file
sums+=archive('Source',source)
(dest/'SHA256SUMS').write_bytes(sums.encode())
print(sums)
