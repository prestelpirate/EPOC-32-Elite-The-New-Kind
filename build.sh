#!/bin/bash
# Build New Kind for EPOC32 (MARM release, StrongARM only) using psion_cpp_sdk_linux.
#   SDK=/path/to/psion_cpp_sdk_linux ./build.sh
# Series 7 / netBook only: there is no ARM710 build (see README).
set -e
set -o pipefail
: "${SDK:?set SDK to the psion_cpp_sdk_linux directory}"
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$SDK" && source ./start_epoc_sdk.sh
ln -sfn "$HERE" "$EPOCROOT/newkind"
cd "$HERE/group"
makmake newkind marm 2>&1 | grep -v 'may be incomplete' || true
M=newkind.marm
[ -s "$M" ] || { echo "makmake produced no $M" >&2; exit 1; }
# C files: gnu99 plus a forced prelude (libc headers, math.h)
sed -i '/\.c$/s|\$(GCC\(U\?\)\(REL\|DEB\))|$(GCC\1\2) -std=gnu99 -include '"$HERE"'/compat/prelude.h|' "$M"
# C++ files (epoc/): no exceptions / RTTI
sed "s|PRELUDE|$HERE/compat/prelude.h|" cxxflags.sed > cxxflags.local.sed
sed -i -f cxxflags.local.sed "$M"
# StrongARM only (ARMv4: native halfword loads, SA scheduling)
sed -i 's/-mcpu=arm710/-mcpu=strongarm110/; s/-mshort-load-bytes//' "$M"
make ${MAKEFLAGS_EXTRA} -f "$M" rel
test -s "$EPOCROOT/epoc32/release/marm/rel/newkind.exe"
echo "BUILD OK: $EPOCROOT/epoc32/release/marm/rel/newkind.exe"
