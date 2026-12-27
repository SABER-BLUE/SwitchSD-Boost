# SPDX-License-Identifier: GPL-2.0-only
"""Build the uncompressed KIP layout from the same ELF used by elf2kip."""
from pathlib import Path
from struct import unpack_from, pack_into
import sys

def convert(root):
    elf = (root / 'emummc.elf').read_bytes()
    header = bytearray((root / 'emummc.kip').read_bytes()[:256])
    if elf[:6] != b'\x7fELF\x02\x01' or header[:4] != b'KIP1':
        raise ValueError('Expected little-endian ELF64 and KIP1')
    off, = unpack_from('<Q', elf, 32)
    size, count = unpack_from('<HH', elf, 54)
    loads = []
    for i in range(count):
        kind, _, pos, addr, _, length, _, _ = unpack_from('<II6Q', elf, off+i*size)
        if kind == 1:
            loads.append((addr, elf[pos:pos+length]))
    if len(loads) != 3:
        raise ValueError('Expected three PT_LOAD segments')
    for i, (addr, data) in enumerate(loads):
        section = 32 + 16*i
        if (addr, len(data)) != unpack_from('<II', header, section):
            raise ValueError(f'ELF/KIP layout mismatch in section {i}')
        pack_into('<I', header, section+8, len(data))
    header[31] &= ~7
    (root / 'emummc_unpacked.kip').write_bytes(header + b''.join(data for _, data in loads))

if __name__ == '__main__':
    convert(Path(sys.argv[1]))
