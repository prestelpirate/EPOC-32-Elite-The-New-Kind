#!/usr/bin/env python3
"""Check an E32 exe's DLL imports (UID + highest ordinal) against an ER5 ROM image.
Usage: check_imports.py <exe> <rom-image>"""
import struct, re, sys
exe = sys.argv[1]
if len(sys.argv) < 3: sys.exit(__doc__)
romf = sys.argv[2]
rom = open(romf, 'rb').read()
hdr = 0x100 if rom[:7] == b'EPOCARM' else 0
def romdll(nm):
    for m in re.finditer(re.escape(nm.encode()), rom, re.I):
        o = m.start()
        if rom[o-1] != len(nm): continue
        size, addr, att = struct.unpack_from('<IIB', rom, o-10)
        off = addr - 0x50000000 + hdr
        if 0 <= off < len(rom) - 80:
            h = struct.unpack_from('<20I', rom, off)
            if h[0] == 0x10000079: return h[2], h[15]
e = open(exe, 'rb').read()
imp = struct.unpack_from('<I', e, 0x6c)[0]
ndll = struct.unpack_from('<I', e, 0x54)[0]
p = imp + 4
ok = True
for i in range(ndll):
    noff, n = struct.unpack_from('<ii', e, p); p += 8
    name = e[imp+noff:imp+noff+32].split(b'\x00')[0].decode()
    ords = struct.unpack_from('<%dI' % n, e, p); p += 4*n
    base = name.split('[')[0] + '.dll'; uid = int(name.split('[')[1].split(']')[0], 16)
    rd = romdll(base)
    good = bool(rd) and rd[0] == uid and max(ords) <= rd[1]
    ok &= good
    print('%-24s max ordinal %4d  ROM: %s  %s' % (name, max(ords), (hex(rd[0]), rd[1]) if rd else 'not in ROM', 'OK' if good else 'CHECK'))
sys.exit(0 if ok else 1)
