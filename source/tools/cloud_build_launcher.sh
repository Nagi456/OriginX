#!/usr/bin/env bash
# Builds MyClientLauncher.exe in a Claude Code cloud container exactly as build-launcher.yml does, for when GitHub
# Actions cannot run (author, 2026-12-15: "ギットハブ使えない時致命的すぎる").
#   bash source/tools/cloud_build_launcher.sh <build>
# <build> is the self-update number baked in (MYCLIENT_LAUNCHER_BUILD); it must be newer than stable/launcher.json's,
# or 0 for a local build that never replaces itself. Publishes nothing: stable/launcher.json is made and signed by the
# author (docs/signing.md), and the site hands out the build that list names (worker/src/stable-launcher.ts).
# Output: source/build/MyClientLauncher.exe and its SHA256. Prints OK or FAILED last.
set -uo pipefail
[ $# -eq 1 ] || { echo "usage: $0 <build>" >&2; exit 2; }
build="$1"
fail() { echo "FAILED: $*" >&2; exit 1; }
[[ "$build" =~ ^[0-9]+$ ]] || fail "build must be a number"
src="$(cd "$(dirname "$0")/.." && pwd)"
cd "$src" || fail "no source folder"

if [ "$build" != 0 ]; then
  current="$(curl -fsS https://originx.originx-client.workers.dev/dl/stable/launcher.json | python3 -c 'import json,sys; print(json.load(sys.stdin)["build"])')" ||
    fail "cannot read stable/launcher.json to check the build number"
  [ "$build" -gt "$current" ] || fail "build $build is not newer than the published build $current"
  # The test channel's list cannot be read from here (test/ needs a role), and test/launcher/<build>/ cannot be
  # written twice: numbers up to 56 are taken there (TODO.md, 2026-12-16; 9248 came from a CI run, #732).
  [ "$build" -gt 56 ] || [ "${LAUNCHER_BUILD_REUSE:-}" = 1 ] || fail "build $build is taken on the test channel (use 57 or more)"
fi
command -v x86_64-w64-mingw32-g++-posix >/dev/null || { sudo apt-get update -qq && sudo apt-get install -y -qq mingw-w64 g++-mingw-w64-x86-64-posix; } ||
  fail "cannot install MinGW"

mkdir -p build
x86_64-w64-mingw32-windres -O coff -o build/myclient_res.o myclient.rc || fail "windres myclient.rc"
x86_64-w64-mingw32-windres -i launcher/vendor/gamelaunchhelper/Library.rc -o build/glh_res.o || fail "windres Library.rc"
x86_64-w64-mingw32-gcc -O3 -s -Wl,--gc-sections,--exclude-all-symbols,--wrap=memset -shared -nostdlib -e DllMain \
  launcher/vendor/gamelaunchhelper/Library.c build/glh_res.o -DWIN32_LEAN_AND_MEAN \
  -lntdll -lkernel32 -luser32 -lwtsapi32 -o build/gamelaunchhelper.dll || fail "gamelaunchhelper.dll"
x86_64-w64-mingw32-windres -O coff -o build/helper_res.o launcher/helper.rc || fail "windres helper.rc"
x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -Wall -Wextra -Wno-unknown-pragmas \
  -DNOMINMAX -D_WIN32_WINNT=0x0601 -DMYCLIENT_LAUNCHER_BUILD="$build" -static -static-libgcc -static-libstdc++ \
  -Ilauncher/vendor -I. \
  launcher/MyClientLauncher.cpp launcher/vendor/tinyxml2/tinyxml2.cpp build/myclient_res.o build/helper_res.o \
  -o build/MyClientLauncher.exe \
  -municode -mwindows -luser32 -lgdi32 -lcomdlg32 -lshell32 -lole32 -luuid -lbcrypt -lversion -lwinhttp \
  -lws2_32 -lwindowscodecs -lcrypt32 -lmsimg32 || fail "MyClientLauncher.exe"
echo "build $build"
# compared by the author with the hash worked out again on their PC before signing (docs/signing.md §3)
sha256sum build/MyClientLauncher.exe

echo OK
