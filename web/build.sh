#!/bin/sh
# Builds the Web version into web/build. Serve web/build over HTTP and open index.html.
set -e
WEB_DIR=$(cd "$(dirname "$0")" && pwd)
EMSDK_DIR=${EMSDK_DIR:-$WEB_DIR/../../emsdk}
"$EMSDK_DIR/upstream/emscripten/emcmake" cmake -S "$WEB_DIR" -B "$WEB_DIR/build" -DCMAKE_BUILD_TYPE=${BUILD_TYPE:-Release}
cmake --build "$WEB_DIR/build" -j
