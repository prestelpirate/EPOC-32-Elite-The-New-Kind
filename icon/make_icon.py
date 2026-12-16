#!/usr/bin/env python3
"""New Kind icon: the game's own Cobra Mk III wireframe (icon/cobra3.json, dumped by dump_cobra.c from shipdata.c),
rendered with the game's own rules (threed.c draw_wireframe_ship): perspective projection, and an edge is drawn when at
least one of its two faces is visible, where a face is visible if cos(normal, camera) < -0.2.
24/32/48 px 4-grey bitmaps on black, opaque mask, and newkind.aif (aif.py).
Usage: make_icon.py <app uid, e.g. 0x10005a47>"""
import sys, json, math
from PIL import Image, ImageDraw
import aif

K, D, L, W = 0, 85, 170, 255
M = json.load(open("cobra3.json"))
P = M["points"]; E = M["lines"]; N = M["normals"]

def mul(v, m): return tuple(sum(v[j] * m[j][i] for j in range(3)) for i in range(3))
def rotm(yaw, pitch, roll):
    cy, sy = math.cos(yaw), math.sin(yaw); cp, sp = math.cos(pitch), math.sin(pitch); cr, sr = math.cos(roll), math.sin(roll)
    Y = [[cy, 0, -sy], [0, 1, 0], [sy, 0, cy]]; X = [[1, 0, 0], [0, cp, sp], [0, -sp, cp]]; Z = [[cr, sr, 0], [-sr, cr, 0], [0, 0, 1]]
    def mm(a, b): return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    return mm(mm(Y, X), Z)

def build(yaw, pitch, roll, dist=420.0):
    R = rotm(math.radians(yaw), math.radians(pitch), math.radians(roll))
    pts = [mul(p, R) for p in P]
    pts = [(x, y, z + dist) for x, y, z in pts]
    # the ship sits at (0,0,dist); the game's camera vector is the unit vector from the ship to the viewer, in model space
    nrm = []
    for n in N:
        rn = mul(n, R); l = math.sqrt(sum(c * c for c in rn)) or 1.0; nrm.append((rn[0] / l, rn[1] / l, rn[2] / l))
    cam = (0.0, 0.0, -1.0)           # viewer is at the origin, looking +z; direction ship -> viewer is -z
    vis = [(n == (0, 0, 0)) or (n[0] * cam[0] + n[1] * cam[1] + n[2] * cam[2] < -0.2) for n in nrm]
    return pts, vis

def render(n, pts, vis, ss=8):
    S = n * ss
    proj = [(256.0 * x / z, -256.0 * y / z) for x, y, z in pts]
    xs = [p[0] for p in proj]; ys = [p[1] for p in proj]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    span = max(max(xs) - min(xs), max(ys) - min(ys))
    sc = S * 0.92 / span
    def pt(p): return (S / 2 + (p[0] - cx) * sc, S / 2 + (p[1] - cy) * sc)
    im = Image.new("L", (S, S), K)
    d = ImageDraw.Draw(im)
    w = max(ss, int(ss * (1.0 if n >= 48 else 1.2)))
    cnt = 0
    for a, b, f1, f2 in E:
        if vis[f1] or vis[f2]:
            d.line([pt(proj[a]), pt(proj[b])], fill=W, width=w); cnt += 1
    im = im.resize((n, n), Image.LANCZOS)
    return im.point(lambda v: min((K, D, L, W), key=lambda g: abs(g - v))), cnt

if __name__ == "__main__":
    yaw, pitch, roll = (float(a) for a in sys.argv[2:5]) if len(sys.argv) >= 5 else (35.0, 35.0, -6.0)
    uid = int(sys.argv[1], 16)
    pts, vis = build(yaw, pitch, roll)
    icons = []
    for n in (24, 32, 48):
        im, cnt = render(n, pts, vis)
        mk = Image.new("1", (n, n), 0)
        im.save("icon%d.bmp" % n); mk.save("mask%d.bmp" % n)
        icons.append((im, mk))
    print("edges drawn:", cnt, "of", len(E), "faces visible:", sum(vis), "of", len(vis))
    prev = Image.new("L", (8 * (24 + 32 + 48) + 40, 8 * 48 + 20), 60)
    x = 10
    for n, (im, mk) in zip((24, 32, 48), icons):
        prev.paste(im.resize((8 * n, 8 * n), Image.NEAREST), (x, 10)); x += 8 * n + 10
    prev.save("preview.png")
    render(240, pts, vis, 2)[0].save("cobra_big.png")
    size = aif.write_aif("newkind.aif", uid, [(1, "New Kind")], icons)
    print("newkind.aif", size, "bytes")
