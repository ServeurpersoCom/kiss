#!/bin/bash

# the core, the C++ the page shares with the server, compiled to WebAssembly
# by the WASI SDK, in /opt/wasi-sdk unless WASI_SDK_PATH names it, optimized
# as one program at link time, where the exceptions of WebAssembly are named
# again
"${WASI_SDK_PATH:-/opt/wasi-sdk}/bin/clang++" -x c++ -std=c++17 -Oz -flto -DNDEBUG -w \
    -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -mexec-model=reactor \
    -Icore -Ivendor/yyjson -Iwebui/shared \
    webui/shared/*.cpp core/protocols/*.cpp core/lib/*.cpp core/engine/*.cpp core/commands/*.cpp \
    core/modules/*.cpp vendor/yyjson/yyjson.c \
    -lunwind -Wl,-mllvm,-exception-model=wasm,-mllvm,-wasm-enable-eh,-mllvm,-wasm-use-legacy-eh=false \
    -Wl,--strip-all,--export=malloc,--export=free -o webui/shared/shared.wasm || exit 1

# each step stops the build where it fails: a law of the page that breaks
# builds no page
cd webui || exit 1
rm -rf node_modules
npm install || exit 1
npm run format || exit 1
npm run check || exit 1
npm test || exit 1
npm run build || exit 1
