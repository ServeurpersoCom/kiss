#!/bin/bash

# the C++ the page shares with the server, compiled to WebAssembly by the
# WASI SDK, in /opt/wasi-sdk unless WASI_SDK_PATH names it, optimized as one
# program at link time, where the exceptions of WebAssembly are named again
"${WASI_SDK_PATH:-/opt/wasi-sdk}/bin/clang++" -x c++ -std=c++17 -Oz -flto -DNDEBUG -w \
    -fwasm-exceptions -mllvm -wasm-use-legacy-eh=false -mexec-model=reactor \
    -Iserver -Ivendor/yyjson -Iwebui/shared \
    webui/shared/*.cpp server/protocols/*.cpp server/lib/protocol.cpp server/lib/compaction.cpp \
    server/lib/conversation.cpp server/lib/remote.cpp server/lib/output.cpp server/lib/prompts-page.cpp \
    server/lib/library.cpp server/lib/actions.cpp server/lib/turns.cpp server/lib/turn.cpp server/lib/reply.cpp \
    server/lib/models.cpp server/lib/mcp.cpp server/lib/doors.cpp server/lib/pulse.cpp server/lib/tools.cpp \
    $(ls server/engine/*.cpp | grep -v -e /folder.cpp -e /ask.cpp) \
    $(ls server/commands/*.cpp | grep -v -e /show-logging.cpp -e /show-version.cpp) \
    server/modules/chat.cpp server/modules/endpoints.cpp server/modules/mcp.cpp server/modules/models.cpp \
    server/modules/tools.cpp vendor/yyjson/yyjson.c \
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
