#!/usr/bin/env python3
import hashlib, os, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST = os.path.join(ROOT, 'dist')
BUILD = os.path.join(ROOT, 'build')

def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

def parse_kip(path):
    d = open(path, 'rb').read()
    assert len(d) >= 0x100, 'too small'
    magic, name = struct.unpack_from('<4s12s', d, 0)
    assert magic == b'KIP1', magic
    program_id, version = struct.unpack_from('<QI', d, 16)
    prio, cpu, unk, flag_lo = struct.unpack_from('<BBBB', d, 28)
    flags16 = struct.unpack_from('<H', d, 30)[0]
    segs = []
    for i in range(6):
        dst, dec, comp, attr = struct.unpack_from('<IIII', d, 0x20 + i * 16)
        segs.append(dict(dst=dst, dec=dec, comp=comp, attr=attr))
    caps = list(struct.unpack_from('<32I', d, 0x80))
    return d, dict(name=name.rstrip(b'\0').decode('ascii', 'replace'), program_id=program_id,
                   version=version, prio=prio, cpu=cpu, flags16=flags16, segs=segs, caps=caps)

def check_kip(label, path, unpacked_path):
    d, h = parse_kip(path)
    print(f'[{label}] file={os.path.basename(path)} size={len(d)} name={h["name"]} pid=0x{h["program_id"]:x} '
          f'version={h["version"]} prio={h["prio"]} cpu={h["cpu"]} flags16=0x{h["flags16"]:x}')
    assert h['name'] == 'FS', h['name']
    assert h['program_id'] == 0x0100000000000000, hex(h['program_id'])
    assert h['version'] == 1 and h['prio'] == 45 and h['cpu'] == 3
    assert (h['flags16'] & 7) == 0, hex(h['flags16'])
    active = [s for s in h['segs'] if s['dec'] or s['comp'] or s['dst']]
    print(f'  segments: ' + ', '.join(f'dst=0x{s["dst"]:x}/dec=0x{s["dec"]:x}/comp=0x{s["comp"]:x}/attr=0x{s["attr"]:x}' for s in h['segs'][:4]))
    # payload size
    payload = sum(s['comp'] for s in h['segs'][:4])
    assert len(d) == 0x100 + payload, (len(d), 0x100 + payload)
    # page-aligned section starts, non-overlapping layout, bss ends on a page
    prev_end = 0
    for i, s in enumerate(h['segs'][:4]):
        assert s['dst'] % 0x1000 == 0, (i, s)
        assert s['dst'] >= prev_end, (i, s)
        prev_end = s['dst'] + s['dec']
    assert h['segs'][3]['comp'] == 0
    assert prev_end % 0x1000 == 0, hex(prev_end)
    image_size = prev_end
    print(f'  image size (bss end) = 0x{image_size:x}')
    # unpacked check
    u = open(unpacked_path, 'rb').read()
    assert len(u) >= 0x100
    # The uncompressed KIP keeps metadata but rewrites comp sizes and clears flag bits; compare the rest.
    assert u[:0x1e] == d[:0x1e], 'unpacked metadata mismatch'
    for i in range(6):
        udst, udec, ucomp, uattr = struct.unpack_from('<IIII', u, 0x20 + i * 16)
        assert (udst, udec, uattr) == (h['segs'][i]['dst'], h['segs'][i]['dec'], h['segs'][i]['attr']), i
        if i < 3:
            assert ucomp == udec, i
        else:
            assert ucomp == 0, i
    assert u[0x80:0x100] == d[0x80:0x100], 'unpacked caps mismatch'
    assert len(u) == 0x100 + sum(s['dec'] for s in h['segs'][:3]), (len(u), sum(s['dec'] for s in h['segs'][:3]))
    print(f'  ELF sections: {len(u)} bytes (header + decompressed .text/.rodata/.rwdata)')
    return d, h, u, image_size

def check_kipm(label, kipm_path, kip, kip_header, unpacked, image_size, kipm_data_path):
    k = open(kipm_path, 'rb').read()
    caps = struct.pack('<32I', *kip_header['caps'])
    assert k[:0x80] == caps, 'KIPM caps != KIP caps'
    assert len(k) == 0x80 + image_size, (len(k), 0x80 + image_size)
    data = k[0x80:]
    # reconstruct image from unpacked sections
    image = bytearray(image_size)
    off = 0x100
    for s in kip_header['segs'][:3]:
        image[s['dst']:s['dst'] + s['dec']] = unpacked[off:off + s['dec']]
        off += s['dec']
    bss = kip_header['segs'][3]
    assert all(b == 0 for b in image[bss['dst']:bss['dst'] + bss['dec']]), 'bss not zero'
    assert bytes(image) == data, 'KIPM data != reconstructed image from unpacked KIP'
    kd = open(kipm_data_path, 'rb').read()
    assert kd == data, 'kipm data differs from kip1converter output'
    print(f'[{label}] {os.path.basename(kipm_path)} size={len(k)} caps=OK data_size=0x{len(data):x} layout=OK')
    return k

def run(cmd):
    return subprocess.check_output(cmd, text=True, stderr=subprocess.STDOUT)

def check_elf(label, elf_path):
    print(f'[{label}] ELF checks: {elf_path}')
    hdr = run([os.environ.get('TC','/opt/xpack/bin')+'/aarch64-none-elf-readelf', '-hW', elf_path])
    assert 'Type:' in hdr and 'DYN' in hdr
    assert 'Entry point address:               0x0' in hdr, hdr
    ph = run([os.environ.get('TC','/opt/xpack/bin')+'/aarch64-none-elf-readelf', '-lW', elf_path])
    loads = [l for l in ph.splitlines() if l.strip().startswith('LOAD')]
    dyn = [l for l in ph.splitlines() if l.strip().startswith('DYNAMIC')]
    assert len(loads) == 3, loads
    assert len(dyn) == 1, dyn
    rel = run([os.environ.get('TC','/opt/xpack/bin')+'/aarch64-none-elf-readelf', '-rW', elf_path])
    types = set()
    for line in rel.splitlines():
        parts = line.split()
        for p in parts:
            if p.startswith('R_AARCH64_'):
                types.add(p)
    assert types == {'R_AARCH64_RELATIVE'}, types
    print(f'  PHDRs: 3 LOAD + 1 DYNAMIC; relocations: {len([l for l in rel.splitlines() if "R_AARCH64_" in l])} x R_AARCH64_RELATIVE')
    undef = run([os.environ.get('TC','/opt/xpack/bin')+'/aarch64-none-elf-nm', '-u', elf_path]).strip()
    assert undef == '', undef
    nm = run([os.environ.get('TC','/opt/xpack/bin')+'/aarch64-none-elf-nm', '-S', elf_path])
    # Static helpers may be inlined at -O2; require the public functions that wrap them.
    needed = ['_start', '__argdata__', '_sd_storage_enable_uhs_low_volt', 'sdmmc_tuning_execute',
              'sdmmc_setup_clock', 'nx_sd_initialize', 'nx_sd_init_retry']
    for sym in needed:
        hits = [l for l in nm.splitlines() if l.split() and l.split()[-1] == sym]
        assert hits, f'missing symbol {sym}'
        print('  symbol', sym, hits[0].strip())
    for sym in ['_sd_storage_enable_ddr200', '_sdmmc_tuning_execute_ddr200', '_sdmmc_manual_tuning_set_tap']:
        hits = [l for l in nm.splitlines() if l.split() and l.split()[-1] == sym]
        print('  static helper', sym, 'present' if hits else 'inlined (expected at -O2)')
    bad = [l for l in nm.splitlines() if 'stack_chk' in l or '__tls_get_addr' in l or ' __tdata_lma' in l]
    # tdata_lma symbol is linker provided and harmless; only flag stack_chk/tls_get
    bad = [l for l in nm.splitlines() if 'stack_chk' in l or '__tls_get_addr' in l]
    assert not bad, bad
    print('  no stack_chk / TLS helper symbols')
