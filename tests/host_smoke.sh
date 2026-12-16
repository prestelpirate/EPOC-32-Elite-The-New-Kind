#!/bin/bash
# Host smoke test: builds the game core and graphics layer for Linux against a scripted stand-in for the
# window server (hostbuild/nkw_host.c), then flies a scripted game (title, new commander, launch, climb, roll,
# fire, views, hyperspace) and checks that it runs 1500 frames and exits cleanly.  No Psion needed.
set -e
set -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d /tmp/nk_smoke.XXXXXX)
S=$HERE/src
gcc -O2 -std=gnu99 -w -I$S -I$HERE/epoc -I$HERE/compat/hostinc -o $W/nk_host \
  $S/docked.c $S/elite.c $S/intro.c $S/missions.c $S/options.c $S/pilot.c $S/planet.c $S/random.c \
  $S/shipdata.c $S/shipface.c $S/space.c $S/stars.c $S/swat.c $S/threed.c $S/trade.c $S/vector.c $S/file.c \
  $S/nk_gfx.c $S/nk_main.c $S/nk_kbd.c $S/nk_sound.c $HERE/tests/host/nkw_host.c -lm
mkdir -p $W/run && cp -r $HERE/data $W/run/ && cp $HERE/data/newkind.cfg.default $W/run/newkind.cfg
cd $W/run
NK_DIR=./ NK_SCRIPT="5:N,40:1,200:A:30,260:UP:20,300:H:4,500:F2,520:F3,540:F1" NK_FRAMES=1500 NK_DUMP=1400 \
  timeout 120 $W/nk_host 2> $W/err.txt || { cat $W/err.txt; echo "host smoke test FAILED" >&2; exit 1; }
grep -q "1500 frames" $W/err.txt || { cat $W/err.txt; echo "host smoke test: did not reach 1500 frames" >&2; exit 1; }
[ -s /tmp/nk_frame_1400.ppm ] || { echo "host smoke test: no frame dumped" >&2; exit 1; }
# the dumped frame must not be blank: more than 1% of its pixels are not black
python3 - <<'EOF'
d = open('/tmp/nk_frame_1400.ppm', 'rb').read()
body = d[d.rindex(b'255\n') + 4:]
lit = sum(1 for i in range(0, len(body), 3) if body[i] or body[i+1] or body[i+2])
assert lit * 100 > len(body) // 3, 'frame is blank: %d lit pixels' % lit
print('host smoke test passed: 1500 frames, %d lit pixels in the last frame' % lit)
EOF
rm -rf $W
