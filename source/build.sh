#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
compiler="${CXX:-x86_64-w64-mingw32-g++}"
if [[ "$("$compiler" -dumpmachine)" != x86_64-w64-mingw32* ]]; then
    echo 'Windows x64 MinGW-w64 compiler required.' >&2
    exit 1
fi
mkdir -p build
x86_64-w64-mingw32-windres -O coff -o build/myclient_res.o myclient.rc
# The Closet's capes (HUD only, as in .github/workflows/build-hud.yml): without them no cape can be chosen.
x86_64-w64-mingw32-windres -O coff -o build/capes_res.o assets/capes/capes.rc
# The HUD's name, as the DLL's (tools/build_client.py): ORIGINX_RELEASE=r58 is the general release, which leaves Replay
# out (HudRelease.h); r58-test350 a test build; nothing = "dev".
release="${ORIGINX_RELEASE:-dev}"
[[ "$release" =~ ^(dev|r[0-9]{1,4}(-test[0-9]{1,7})?)$ ]] || { echo "ORIGINX_RELEASE must look like r58 or r58-test130 (got '$release')" >&2; exit 1; }
flags=(-std=c++17 -O2 -Wall -Wextra -Wno-unknown-pragmas -DNOMINMAX -D_WIN32_WINNT=0x0601 -static -static-libgcc -static-libstdc++)
"$compiler" "${flags[@]}" -DMYCLIENT_BRIDGE_BUILD -shared MyClientBridge.cpp \
    -o build/MyClientBridge.dll -Wl,--exclude-all-symbols \
    -Wl,--out-implib,build/libMyClientBridge.dll.a
"$compiler" "${flags[@]}" -DMYCLIENT_RELEASE="\"$release\"" MyClient.cpp MinecraftDataProvider.cpp PingMonitor.cpp ReplayPlayer.cpp \
    build/myclient_res.o build/capes_res.o -o build/MyClient.exe -mwindows -luser32 -lgdi32 -lshell32 -lws2_32 -lwinhttp -lwinmm -lole32 -luuid -lwindowscodecs -lcrypt32 -lmsimg32 -limm32
"$compiler" "${flags[@]}" -Ilauncher/vendor -I. launcher/MyClientLauncher.cpp launcher/vendor/tinyxml2/tinyxml2.cpp build/myclient_res.o \
    -o build/MyClientLauncher.exe -municode -mwindows -luser32 -lgdi32 -lcomdlg32 -lshell32 -lole32 -luuid -lbcrypt -lversion -lwinhttp -lws2_32 -lwindowscodecs -lcrypt32 -lmsimg32
"$compiler" "${flags[@]}" -I. tests/bridge_smoke.cpp MinecraftDataProvider.cpp \
    -o build/bridge_smoke.exe build/libMyClientBridge.dll.a -luser32
echo 'Built Windows x64 launcher, bridge DLL, overlay, and bridge smoke test in build/.'
echo 'For the Minecraft 26.51 data mod, also run tools/build_client.py; see README.md.'
