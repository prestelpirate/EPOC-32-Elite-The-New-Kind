#!/usr/bin/env python3
"""Convert New Kind's sound effects and music to 8 kHz A-law, the format the EPOC ER5 sound driver (RDevSound) plays.

Usage: make_sound.py <newkind source dir> <out dir>
  Effects: the 14 .wav files (44.1 kHz 16-bit mono) -> <out>/<name>.al, peak-normalised and low-passed before decimation.
  Music:   data/theme.mid and data/danube.mid are rendered with timidity (TimGM6mb/FluidR3 soundfont) -> <out>/theme.al, danube.al.

A-law is G.711: 8 bits per sample, 8000 samples per second (KAlawSamplesPerSecond in d32snd.h), silence = 0x55.
Needs: python3, numpy, scipy, timidity, ffmpeg.
"""
import sys, os, subprocess, wave, struct
import numpy as np
from scipy import signal

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
RATE = 8000

def alaw_encode(x):
    """x: int16 array -> uint8 A-law (G.711), exact table-free encoder."""
    x = x.astype(np.int32)
    sign = np.where(x >= 0, 0x80, 0x00)
    mag = np.abs(x)
    mag = np.minimum(mag, 32635)
    # segment (exponent) from magnitude
    seg = np.zeros_like(mag)
    for s, lim in enumerate((0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000, 0x4000), start=1):
        seg = np.where(mag >= lim, s, seg)
    shift = np.where(seg == 0, 4, seg + 3)
    mant = (mag >> shift) & 0x0F
    a = (seg << 4) | mant
    return ((a | sign) ^ 0x55).astype(np.uint8)

def alaw_decode(b):
    b = (b.astype(np.int32) ^ 0x55)
    sign = (b & 0x80) != 0
    seg = (b >> 4) & 7
    mant = b & 15
    v = np.where(seg == 0, (mant << 4) + 8, ((mant << 4) + 0x108) << np.maximum(seg - 1, 0))
    return np.where(sign, v, -v).astype(np.int16)

def to_rate(path, peak):
    w = wave.open(path)
    n, ch, sw, fr = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
    assert sw == 2
    d = np.frombuffer(w.readframes(n), dtype=np.int16).astype(np.float64)
    if ch > 1: d = d.reshape(-1, ch).mean(axis=1)
    # resample with a polyphase filter (anti-alias low-pass built in)
    from math import gcd
    g = gcd(RATE, fr)
    y = signal.resample_poly(d, RATE // g, fr // g)
    m = np.max(np.abs(y)) or 1.0
    y = y * (peak * 32767.0 / m)
    return np.clip(y, -32767, 32767).astype(np.int16)

total = 0
names = "launch crash dock gameover pulse hitem explode ecm missile hyper incom1 incom2 beep boop".split()
for n in names:
    y = to_rate(os.path.join(src, n + ".wav"), 0.9)
    a = alaw_encode(y)
    open(os.path.join(out, n + ".al"), "wb").write(a.tobytes())
    total += len(a)
    # round trip check: decoded A-law must be close to the 16-bit signal
    err = np.sqrt(np.mean((alaw_decode(a).astype(np.float64) - y) ** 2)) / max(1.0, np.sqrt(np.mean(y.astype(np.float64) ** 2)))
    print("%-10s %6d bytes  %.2f s   relative error %.3f" % (n, len(a), len(a) / RATE, err))

tmp = os.path.join(out, "_tmp"); os.makedirs(tmp, exist_ok=True)
for n in ("theme", "danube"):
    wav = os.path.join(tmp, n + ".wav")
    sf = None
    for cand in ("/usr/share/sounds/sf2/FluidR3_GM.sf2", "/usr/share/sounds/sf2/TimGM6mb.sf2"):
        if os.path.exists(cand): sf = cand; break
    cmd = ["timidity", "-Ow", "-s", "32000", "-A", "120", "-o", wav, os.path.join(src, "data", n + ".mid")]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    y = to_rate(wav, 0.8)
    # trim trailing silence, then 0.6 s of silence so a repeat does not clip the last note
    nz = np.nonzero(np.abs(y) > 300)[0]
    y = y[: (nz[-1] + 1 if len(nz) else len(y))]
    a = alaw_encode(y)
    open(os.path.join(out, n + ".al"), "wb").write(a.tobytes())
    total += len(a)
    print("%-10s %6d bytes  %.1f s" % (n, len(a), len(a) / RATE))
    os.remove(wav)
os.rmdir(tmp)
print("total", total, "bytes")
