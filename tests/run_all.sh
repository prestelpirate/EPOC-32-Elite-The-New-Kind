#!/bin/bash
# Runs every off-device test. Exits non-zero on the first failure.
set -e
set -o pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE/tests"
gcc -O2 -o /tmp/nk_plt planet_line_test.c && /tmp/nk_plt
gcc -O2 -o /tmp/nk_alaw alaw_test.c && /tmp/nk_alaw
g++ -O1 -fpermissive -w -include fake/e32base.h -I fake -x c++ -o /tmp/nk_mixer mixer_test.cpp ../epoc/epocsnd.cpp && /tmp/nk_mixer
"$HERE/tests/host_smoke.sh"
echo "ALL TESTS PASSED"
