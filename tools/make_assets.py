#!/usr/bin/env python3
"""Convert New Kind's Allegro assets into the plain binary files the EPOC port loads.

Inputs  (pristine source, read only): ../newkind/elite.dat, scanner.bmp, data/*.bmp
Outputs (data/):
  nk.pal      768 bytes RGB palette (8-bit per channel) taken from scanner.bmp
  scanner.raw 512x129 8-bit indexed pixels, row-major top-down
  nk.spr      sprite table: for each of the 9 sprites: u16 w, u16 h, w*h bytes (index 0 = transparent
              exactly as Allegro's draw_sprite treats colour 0)
  font1.fnt   ELITE_1 : proportional mono font, glyphs 32..127, 16 rows each: per glyph u8 width (4..17),
              u8 height (16), then 16 rows of a 16-bit big-endian bitmap, MSB = leftmost pixel
              (the widest glyph is 17 wide: its 17th column is dropped).
  font2.fnt   ELITE_2 : colour (8-bit) glyphs 32..127, per glyph: u8 w, u8 h, w*h bytes
"""
import struct, sys, os
src = sys.argv[1]; out = sys.argv[2]
d = open(os.path.join(src, 'elite.dat'), 'rb').read()
assert d[:8] == b'slh.ALL.'
cnt = struct.unpack('>i', d[8:12])[0]
pos = 12
objs = {}
for i in range(cnt):
    props = {}
    while d[pos:pos+4] == b'prop':
        pos += 4
        t = d[pos:pos+4]; pos += 4
        sz = struct.unpack('>i', d[pos:pos+4])[0]; pos += 4
        props[t] = d[pos:pos+sz]; pos += sz
    typ = d[pos:pos+4]; pos += 4
    csz, sz = struct.unpack('>ii', d[pos:pos+8]); pos += 8
    assert csz == sz            # not packed
    objs[props.get(b'NAME', b'').decode()] = (typ, d[pos:pos+sz]); pos += sz

def bmp(name):
    typ, b = objs[name]
    assert typ == b'BMP '
    bpp, w, h = struct.unpack('>HHH', b[:6])
    assert bpp == 8, (name, bpp)
    return w, h, b[6:6+w*h]

# --- palette from scanner.bmp
from PIL import Image
im = Image.open(os.path.join(src, 'scanner.bmp'))
assert im.mode == 'P' and im.size == (512, 129)
pal = im.getpalette()[:768]
pal += [0] * (768 - len(pal))
open(os.path.join(out, 'nk.pal'), 'wb').write(bytes(pal))
open(os.path.join(out, 'scanner.raw'), 'wb').write(bytes(im.tobytes()))

# --- sprites, in the order used by gfx_draw_sprite
order = ['GRNDOT', 'REDDOT', 'SAFE', 'ELITETXT', 'ECM', 'BLAKE', 'MISSILE_G', 'MISSILE_Y', 'MISSILE_R']
sp = bytearray()
for n in order:
    w, h, px = bmp(n)
    sp += struct.pack('<HH', w, h) + px
open(os.path.join(out, 'nk.spr'), 'wb').write(bytes(sp))

# --- fonts
def font(name):
    typ, f = objs[name]
    assert typ == b'FONT'
    hdr, n = struct.unpack('>hh', f[:4])
    assert (hdr, n) == (0, 1)
    p = 4
    mono = f[p]; p += 1
    s, e = struct.unpack('>ii', f[p:p+8]); p += 8
    assert (s, e) == (32, 127)
    gl = []
    for g in range(e - s + 1):
        w, h = struct.unpack('>HH', f[p:p+4]); p += 4
        if mono:
            n = ((w + 7) // 8) * h
            gl.append((mono, w, h, f[p:p+n])); p += n
        else:
            gl.append((mono, w, h, f[p:p+w*h])); p += w*h
    assert p == len(f)
    return gl

g1 = font('ELITE_1')
o = bytearray()
for mono, w, h, bits in g1:
    assert mono and h == 16 and w <= 17, (w, h)
    stride = (w + 7) // 8
    o += struct.pack('<BB', w, h)
    for r in range(h):
        row = 0
        for x in range(min(w, 16)):
            if (bits[r * stride + x // 8] >> (7 - x % 8)) & 1:
                row |= 0x8000 >> x
        o += struct.pack('>H', row)
open(os.path.join(out, 'font1.fnt'), 'wb').write(bytes(o))
g2 = font('ELITE_2')
o = bytearray()
for mono, w, h, px in g2:
    assert not mono
    o += struct.pack('<BB', w, h) + px
open(os.path.join(out, 'font2.fnt'), 'wb').write(bytes(o))
print('assets ok')
