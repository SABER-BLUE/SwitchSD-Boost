from pathlib import Path
from tools import verify_artifacts as v
import struct,ast
d=Path('dist-idle166')
b=Path('build')
kip,h,u,size=v.check_kip('166',d/'emummc.kip',b/'emummc-idle166/emummc_unpacked.kip')
k=v.check_kipm('166',d/'emummc.kipm',kip,h,u,size,b/'kipm-idle166/emummc.data')
v.check_elf('166',b/'emummc-idle166/emummc.elf')
m=ast.literal_eval(Path('emummc/source/emuMMC/panel_marker.inc').read_text()).encode()
assert m in k
# GCC can materialize the 8-byte tag in MOV/MOVK instructions instead of rodata.
assert b'S166-v1:' in k or bytes.fromhex('622a86d2c2c6a6f2a2c5cef22246e7f2') in k
for text in (b'/S166.INI',b'/S166.REQ',b'S166/1 '):
    assert text in k, text
for text in (b'/BOOST.INI',b'/DDRMON.INI',b'/S166.CMD',b'BoostGuard'):
    assert text not in k
print('PASS ELF, KIP, KIPM, direct S166 protocol')
