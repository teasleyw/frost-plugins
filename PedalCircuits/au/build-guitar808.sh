#!/bin/bash
# Build FrostGuitar808.component (arm64), sign it ad hoc, install it for this user. Its own bundle: never touches
# PedalCircuits.component. The plugin is the suite's pedal adapter (FrostSuite/kit/pedal_au.hpp) around
# src/guitar808.hpp (its ear is Choir Lead's, which needs Accelerate's FFT; its 808 is LookAtMe/src/frost808.hpp); the SDK is the suite's one copy (FrostSuite/third_party/AudioUnitSDK).
# Do not reinstall it while FL Studio has it loaded (pgrep -x OsxFL): build with NOINSTALL=1 then.
set -e
cd "$(dirname "$0")"
SDK=../../FrostSuite/third_party/AudioUnitSDK
OUT=build-guitar808/FrostGuitar808.component
rm -rf build-guitar808 && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$SDK/.." \
  "$SDK"/AUBase.cpp "$SDK"/AUBuffer.cpp "$SDK"/AUBufferAllocator.cpp "$SDK"/AUEffectBase.cpp "$SDK"/AUInputElement.cpp \
  "$SDK"/AUOutputElement.cpp "$SDK"/AUPlugInDispatch.cpp "$SDK"/AUScopeElement.cpp "$SDK"/ComponentBase.cpp Guitar808AU.cpp \
  -x objective-c++ -fobjc-arc Guitar808View.mm \
  -bundle -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -framework Accelerate -o "$OUT/Contents/MacOS/FrostGuitar808"
cp Guitar808-Info.plist "$OUT/Contents/Info.plist"
printf 'BNDL????' > "$OUT/Contents/PkgInfo"
codesign --force --sign - "$OUT"
nm -gU "$OUT/Contents/MacOS/FrostGuitar808" | grep -q '_guitar808_PedalAUFactory$' || { echo "factory symbol missing"; exit 1; }
if [ -n "$NOINSTALL" ]; then echo "built (not installed): $OUT"; exit 0; fi
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed (close FL, then run again)"; exit 0; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostGuitar808.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST"
echo built and installed: "$DEST"
