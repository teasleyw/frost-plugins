#!/bin/bash
# Build FrostAutoPan.component (arm64), sign it ad hoc, install it for this user. Its own bundle. A REINSTALL needs FL
# Studio closed (replacing a loaded plugin has crashed FL). NOINSTALL=1 only builds; OUT= builds elsewhere (the text control).
set -e
cd "$(dirname "$0")"
KIT=../../FrostSuite; SDK=$KIT/third_party/AudioUnitSDK; OUT=${OUT:-build/FrostAutoPan.component}
rm -rf "$OUT" && mkdir -p "$OUT/Contents/MacOS"
clang++ -std=c++17 -O3 ${EXTRA:-} -arch arm64 -mmacosx-version-min=12.0 -fvisibility=hidden -I"$SDK" -I"$KIT/third_party" \
  "$SDK"/{AUBase,AUBuffer,AUBufferAllocator,AUEffectBase,AUInputElement,AUOutputElement,AUPlugInDispatch,AUScopeElement,ComponentBase}.cpp \
  AutoPanAU.cpp -x objective-c++ -fobjc-arc AutoPanView.mm -bundle \
  -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation -framework AppKit -framework QuartzCore \
  -o "$OUT/Contents/MacOS/FrostAutoPan"
cp Info.plist "$OUT/Contents/Info.plist" && printf 'BNDL????' > "$OUT/Contents/PkgInfo" && codesign --force --sign - "$OUT"
nm -gU "$OUT/Contents/MacOS/FrostAutoPan" | grep -q '_AutoPanAUFactory$' || { echo "factory symbol missing"; exit 1; }
[ -n "$NOINSTALL" ] && { echo "built (not installed): $OUT"; exit 0; }
if pgrep -x OsxFL >/dev/null; then echo "FL Studio is running: built, NOT installed (close FL, then run again)"; exit 3; fi
DEST="$HOME/Library/Audio/Plug-Ins/Components/FrostAutoPan.component"
rm -rf "$DEST" && cp -R "$OUT" "$DEST" && echo "built and installed: $DEST"
