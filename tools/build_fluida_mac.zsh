#!/bin/zsh
set -euo pipefail

root=${0:A:h:h}
cd "$root"
build="$root/out/cache/ninja"
output="$root/out/Fluida"
if ! grep -qx 'CMAKE_BUILD_TYPE:STRING=Debug' "$build/CMakeCache.txt" ||
	! grep -qx 'CMAKE_GENERATOR:INTERNAL=Ninja' "$build/CMakeCache.txt"; then
	print -u2 "Expected a configured Debug Ninja tree in $build."
	exit 1
fi

opus="$root/out/cache/opus-dred-1.6.1"
MACOSX_DEPLOYMENT_TARGET=$(sed -n 's/^CMAKE_OSX_DEPLOYMENT_TARGET:STRING=//p' "$build/CMakeCache.txt") \
	zsh tools/build_fluida_opus.zsh "$opus"
env -u QT cmake -S . -B "$build" -DFLUIDA_OPUS_LIBRARY:FILEPATH="$opus/local/lib/libopus.0.dylib"
env -u QT cmake --build "$build" --config Debug --target Telegram --parallel 6
mkdir -p -m 700 "$output"
if [[ ! -e "$output/tdata" ]]; then
	mkdir -p -m 700 "$output/TelegramForcePortable"
fi
stage=$(mktemp -d "$root/out/cache/fluida-deploy.XXXXXX")
app="$stage/Fluida.app"
ditto "$build/Fluida.app" "$app"
plist="$app/Contents/Info.plist"
plutil -replace CFBundleIdentifier -string local.liquidgram.fluida "$plist"
plutil -replace CFBundleURLTypes.0.CFBundleURLName -string local.liquidgram.fluida "$plist"
plutil -replace CFBundleDisplayName -string Fluida "$plist"
python3 "$root/tools/deploy_fluida_mac.py" "$app"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
python3 - "$app/Contents/Frameworks/libopus.0.dylib" <<'PY'
from ctypes import CDLL
import sys

if CDLL(sys.argv[1]).opus_dred_get_size() <= 0:
    raise SystemExit("Packaged Opus lacks DRED support required by WebRTC.")
PY
destination="$output/Fluida.app"
if [[ -e "$destination" ]]; then
	destination="$output/Fluida-$(date +%Y%m%d-%H%M%S).app"
fi
mv -n "$app" "$destination"
rmdir "$stage"
print -r -- "$destination"
