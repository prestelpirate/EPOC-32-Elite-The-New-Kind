#!/usr/bin/env python3
"""Convert EPOC32 multi-bitmap screenshots (8-bit, byte RLE, EColor256) to JPEG.
usage: mbm2jpg.py <out_dir> <in_file> [<in_file> ...]
The EColor256 palette is read from gdi.dll of the SDK (a table of 256 x 32-bit 0x00RRGGBB at a fixed offset)."""
import os, struct, sys
from PIL import Image
GDI = os.environ.get('EPOC_GDI_DLL')
def palette():
    d = open(GDI, 'rb').read()
    for off in range(0, len(d) - 1024, 4):
        t = struct.unpack_from('<256I', d, off)
        if t[0] == 0 and t[1] == 0x33 and t[255] == 0xFFFFFF and len(set(t)) == 256:
            return [((x >> 16) & 255, (x >> 8) & 255, x & 255) for x in t]
    sys.exit('EColor256 palette not found in ' + GDI)
def rle8(src, n):
    out = bytearray(); i = 0
    while i < len(src) and len(out) < n:
        c = src[i]; i += 1
        if c < 128: out += bytes([src[i]]) * (c + 1); i += 1
        else: k = 256 - c; out += src[i:i + k]; i += k
    return bytes(out)
def load(path, pal):
    d = open(path, 'rb').read()
    uid1, uid2 = struct.unpack_from('<II', d, 0)
    if (uid1, uid2) != (0x10000037, 0x10000042): sys.exit(path + ': not an EPOC multi-bitmap file')
    bsize, hsize, w, h, tw, th, bpp, color, npal, comp = struct.unpack_from('<10I', d, 20)
    if bpp != 8 or not color or npal: sys.exit(path + ': expected an 8-bit colour bitmap without its own palette')
    body = d[20 + hsize:20 + bsize]
    px = rle8(body, w * h) if comp == 1 else body
    if len(px) != w * h: sys.exit('%s: decoded %d bytes, expected %d' % (path, len(px), w * h))
    img = Image.frombytes('P', (w, h), px)
    flat = []
    for r, g, b in pal: flat += [r, g, b]
    img.putpalette(flat)
    return img.convert('RGB')
if __name__ == '__main__':
    if len(sys.argv) < 3 or not GDI: sys.exit(__doc__ + '\nset EPOC_GDI_DLL to the SDK epoc32/release/wins/rel/gdi.dll')
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); pal = palette()
    for p in sys.argv[2:]:
        name = os.path.splitext(os.path.basename(p))[0].strip().replace(' ', '-') + '.jpg'
        load(p, pal).save(os.path.join(out, name), 'JPEG', quality=92, optimize=True)
        print(name)