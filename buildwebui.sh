#!/bin/bash

set -e

# the core, the C++ the page shares with the server, compiled to WebAssembly
"${WASI_SDK_PATH:-/opt/wasi-sdk}/bin/clang++" -x c++ -std=c++17 -Oz -flto -DNDEBUG -w \
    -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -mexec-model=reactor \
    -Icore -Ivendor/yyjson -Iwebui/shared \
    webui/shared/*.cpp core/protocols/*.cpp core/lib/*.cpp core/engine/*.cpp core/commands/*.cpp \
    core/modules/*.cpp vendor/yyjson/yyjson.c \
    -lunwind -Wl,-mllvm,-exception-model=wasm,-mllvm,-wasm-enable-eh,-mllvm,-wasm-use-legacy-eh=false \
    -Wl,--strip-all,--export=malloc,--export=free -o webui/shared/shared.wasm

cd webui
rm -rf node_modules
npm install
npm run format
npm run check
npm test
npm run build
