#!/bin/sh
# Copy the browser build (sim/build.sh) and its flash (tools/demo_flash.py) into the website: SITE/public/demo, with
# demo.json naming their version (the page loads them with it, so a browser never mixes an old build with a new page).
#   sh sim/publish.sh build-sim ~/Projects/open-stomp-site
set -e
cd "$(dirname "$0")/.."
SRC=$1; DST=$2/public/demo
. ./sim/version.sh
mkdir -p "$DST"
cp "$SRC/pedal.js" "$SRC/pedal.wasm" "$SRC/demo-flash.bin" "$DST/"
HASH=$(cat "$DST/pedal.js" "$DST/pedal.wasm" "$DST/demo-flash.bin" | sha256sum | cut -c1-12)
printf '{"version": "%s", "build": %s, "files": "%s"}\n' "$VERSION" "$BUILD" "$HASH" > "$DST/demo.json"
cat "$DST/demo.json"
