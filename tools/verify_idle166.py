from pathlib import Path
import subprocess as sp,sys,tempfile,shutil
sys.dont_write_bytecode=True
import verify_artifacts as v
p=Path(__file__).resolve().parents[1]
d=p/'dist-idle166'
b=p/'build'
(b/'emummc-idle166').mkdir(parents=True,exist_ok=True)
d.mkdir(exist_ok=True)
for f in 'AB':
    blocks=[f'DDR200 PLACEHOLDER v1 {f}{i} 746edf64f0954db7ba410635307721b1 - export from running emuMMC only'.encode().ljust(511)+b'\n' for i in range(8)]
    (d/f'DDR_{f}.TXT').write_bytes(b''.join(blocks))
    assert (d/f'DDR_{f}.TXT').read_bytes()==(p/f'prebuilt/markers/DDR_{f}.TXT').read_bytes()
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'test'
    sp.run(['cc','-std=c11','-Wall','-Werror','-fsanitize=undefined','-I',p/'emummc/source/emuMMC',p/'tools/test_idle166.c','-o',exe],check=True)
    results=sp.check_output([exe,d/'DDR_A.TXT',d/'DDR_B.TXT'])
    assert len(results)==8192
    (b/'emummc-idle166/simulated.txt').write_bytes(results)
    print('Marker and snapshot tests PASS')
if sys.argv[1:]==['--host']: sys.exit(0)
kip,h,u,size=v.check_kip('idle166',d/'emummc.kip',b/'emummc-idle166/emummc_unpacked.kip')
v.check_kipm('idle166',d/'emummc.kipm',kip,h,u,size,b/'kipm-idle166/emummc.data')
v.check_elf('idle166',b/'emummc-idle166/emummc.elf')
assert b'wake_build=1' in u
assert b'idle_build=3' in u
assert kip==(b/'emummc-idle166/emummc.kip').read_bytes()
assert b'DDR166 FIXED v1' in u and b'normal+status-log' not in u
assert h['caps']==v.parse_kip(p/'prebuilt/fusee/atmosphere/emummc.kip')[1]['caps']
print('Deep build verified')

