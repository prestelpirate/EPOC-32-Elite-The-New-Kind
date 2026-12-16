#!/bin/bash
# Stage System/Apps/NewKind for a CF card and make the zip:  SDK=... ./package.sh [outdir]
# Needs: build.sh already run, launcher/newkind.app + .rsc, icon/newkind.aif, data/ (tools/make_assets.py output).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
: "${SDK:?set SDK to the psion_cpp_sdk_linux directory}"
OUT=${1:-$HERE/dist}
VER=1.0
REL=$SDK/epoc_cpp_sdk/epoc32/release/marm/rel
A=$OUT/System/Apps/NewKind
for f in $REL/newkind.exe $HERE/launcher/newkind.app $HERE/launcher/newkind.rsc $HERE/icon/newkind.aif; do
  [ -s "$f" ] || { echo "missing $f" >&2; exit 1; }
done
for f in nk.pal scanner.raw nk.spr font1.fnt font2.fnt sound/launch.al sound/danube.al sound/theme.al; do
  [ -s "$HERE/data/$f" ] || { echo "missing data/$f (run tools/make_assets.py)" >&2; exit 1; }
done
mkdir -p "$OUT" && rm -rf "$OUT/System"
mkdir -p "$A/data"
cp $REL/newkind.exe "$A/"
cp "$HERE/launcher/newkind.app" "$HERE/launcher/newkind.rsc" "$A/"
cp "$HERE/icon/newkind.aif" "$A/"
for f in nk.pal scanner.raw nk.spr font1.fnt font2.fnt; do cp "$HERE/data/$f" "$A/data/"; done
mkdir -p "$A/data/sound" && cp "$HERE"/data/sound/*.al "$A/data/sound/"
cp "$HERE/data/newkind.cfg.default" "$A/newkind.cfg"
cp "$HERE/README.md" "$A/README.txt"
cp "$HERE/LICENSE-NOTES.txt" "$A/"
ZIP="$OUT/newkind-$VER-epoc32-strongarm.zip"
rm -f "$ZIP"
(cd "$OUT" && zip -qr "$ZIP" System)
# verify
for f in newkind.exe newkind.app newkind.rsc newkind.aif; do
  unzip -l "$ZIP" | grep -q "System/Apps/NewKind/$f" || { echo "zip lacks $f" >&2; exit 1; }
done
unzip -l "$ZIP"
echo "PACKAGE OK: $ZIP"
