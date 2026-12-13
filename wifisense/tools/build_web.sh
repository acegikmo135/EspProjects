#!/bin/sh
# Regenerates the gzip files embedded in the hub firmware.
cd "$(dirname "$0")/.." || exit 1
gzip -9 -c web/index.html > web/index.html.gz
[ -f web/three.min.js.gz ] || gzip -9 -c web/three.min.js > web/three.min.js.gz
ls -l web
