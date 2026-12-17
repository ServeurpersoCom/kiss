#!/bin/bash

# the C++ the page shares with the server, compiled to WebAssembly by the
# WASI SDK, in /opt/wasi-sdk unless WASI_SDK_PATH names it
"${WASI_SDK_PATH:-/opt/wasi-sdk}/bin/clang++" -x c++ -std=c++17 -Oz -DNDEBUG -w \
    -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -mexec-model=reactor \
    -Iserver -Ivendor/yyjson \
    webui/shared/shared.cpp server/protocols/*.cpp server/lib/protocol.cpp server/lib/compaction.cpp \
    server/lib/conversation.cpp server/engine/parse.cpp server/engine/seal.cpp server/engine/text.cpp \
    vendor/yyjson/yyjson.c \
    -lunwind -Wl,--strip-all,--export=malloc,--export=free -o webui/shared/shared.wasm || exit 1

cd webui
rm -rf node_modules
npm install
npm run format
npm run check
npm test
npm run build
