#!/bin/bash
# After art/build_cab.py has rendered art/out: the window's pictures into au/Resources (the three rooms and the board
# as JPEG, every head, cabinet and pedal as PNG with its transparency, its edges faded so a cut shadow leaves no
# rectangle) and where everything lands into au/CabLayout.h.
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/build_cab.py -- art/out 128 && tools/make_art.sh
# Any Blender's own Python will do (it has numpy and OpenImageIO): the newest one found, or BLENDER_PY.
set -e
cd "$(dirname "$0")/.."
OUT=art/out; RES=au/Resources
PY=${BLENDER_PY:-}
if [ -z "$PY" ]; then
    for p in /Applications/Blender.app/Contents/Resources/*/python/bin/python3.[0-9]*; do case "$p" in *-config) ;; *) PY=$p ;; esac; done
fi
[ -x "$PY" ] || { echo "no Blender Python found: set BLENDER_PY"; exit 1; }
for f in wall-hendrix wall-blues wall-oasis board; do [ -f "$OUT/$f.jpg" ] || { echo "missing $OUT/$f.jpg: render first"; exit 1; }; done
rm -rf "$RES" && mkdir -p "$RES"
cp "$OUT"/wall-hendrix.jpg "$OUT"/wall-blues.jpg "$OUT"/wall-oasis.jpg "$OUT"/board.jpg "$RES"/
"$PY" - "$OUT" "$RES" <<'PY'
import sys, glob, os, numpy as np, OpenImageIO as oiio
src, dst = sys.argv[1], sys.argv[2]
n = 0
for f in sorted(glob.glob(src + "/cab-*.png") + glob.glob(src + "/head-*.png") + glob.glob(src + "/pedal-*.png")):
    a = oiio.ImageBuf(f).get_pixels(oiio.FLOAT)
    h, w = a.shape[:2]; F = 30.0
    fy = np.clip(np.minimum(np.arange(h), h - 1 - np.arange(h)) / F, 0, 1); fx = np.clip(np.minimum(np.arange(w), w - 1 - np.arange(w)) / F, 0, 1)
    fe = fy[:, None] * fx[None, :]; fe = fe * fe * (3 - 2 * fe)
    o = oiio.ImageBuf(oiio.ImageSpec(w, h, 4, oiio.UINT8)); o.set_pixels(oiio.ROI(), np.clip(a * fe[:, :, None], 0, 1)); o.write(dst + "/" + os.path.basename(f)); n += 1
print(n, "pictures feathered")
PY
"$PY" - "$OUT/layout.json" au/CabLayout.h "$OUT" <<'PY'
import json, sys, numpy as np, OpenImageIO as oiio
L = json.load(open(sys.argv[1])); o = []
def lit(p, spots):
    """how light the rendered pedal is under its print (linear luminance, the darkest of the spots): its paint as lit"""
    a = oiio.ImageBuf("%s/pedal-%s.png" % (sys.argv[3], p["code"])).get_pixels(oiio.FLOAT)[:, :, :3]
    s = a.shape[1] / (p["crop"][2] - p["crop"][0]); a = np.where(a <= 0.04045, a / 12.92, ((a + 0.055) / 1.055) ** 2.4)
    y = 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]
    return min(float(y[int((y0 - p["crop"][1]) * s):int((y1 - p["crop"][1]) * s), int((x0 - p["crop"][0]) * s):int((x1 - p["crop"][0]) * s)].mean())
               for x0, y0, x1, y1 in spots)
r = lambda a: "{" + ", ".join("%.1f" % v for v in a) + "}"
o.append("// Made by tools/make_art.sh from art/out/layout.json (art/build_cab.py): where each picture lands in the window, in")
o.append("// points (x0 y0 x1 y1). Do not edit by hand: change the scene and render again.")
o.append("#pragma once")
o.append(f"static constexpr CGFloat kArtW = {L['W']}, kArtH = {L['H']};")
nc = len(L["cabs"]); ns = len(L["heads"][0]["on"])
o.append(f"static const int kCabArtCount = {nc}, kSeatCount = {ns};   // cabinets drawn; seats = those cabinets' tops + the floor")
o.append("static const char *const kCabArtKey[%d] = {%s};" % (nc, ", ".join('"%s"' % c["key"] for c in L["cabs"])))
o.append("static const CGFloat kCabCrop[%d][4] = {%s};" % (nc, ", ".join(r(c["crop"]) for c in L["cabs"])))
o.append("static const CGFloat kCabHit[%d][4] = {%s};" % (nc, ", ".join(r(c["hit"]) for c in L["cabs"])))
nh = len(L["heads"])
o.append("static const CGFloat kHeadCrop[%d][%d][4] = {%s};" % (nh, ns, ", ".join("{" + ", ".join(r(s["crop"]) for s in h["on"]) + "}" for h in L["heads"])))
o.append("static const CGFloat kHeadHit[%d][%d][4] = {%s};" % (nh, ns, ", ".join("{" + ", ".join(r(s["hit"]) for s in h["on"]) + "}" for h in L["heads"])))
np_ = len(L["pedals"])
o.append("static const int kPedalArtCount = %d;" % np_)
o.append("static const char *const kPedalArtCode[%d] = {%s};" % (np_, ", ".join('"%s"' % p["code"] for p in L["pedals"])))
o.append("static const CGFloat kPedalCrop[%d][4] = {%s};   // in the pedal camera's frame" % (np_, ", ".join(r(p["crop"]) for p in L["pedals"])))
o.append("static const CGFloat kPedalHit[%d][4] = {%s};" % (np_, ", ".join(r(p["hit"]) for p in L["pedals"])))
o.append("static const CGFloat kPedalAnchor[2] = %s;   // the pedals' front edge, centre, in that frame" % r(L["pedalAnchor"]))
nk = max(len(p["knobs"]) for p in L["pedals"])
pad = lambda ks: ks + [[0, 0, 0, 0]] * (nk - len(ks))
o.append("// the knobs on each pedal's face, in the pedal camera's frame: {index in the pedal's own kParams, centre x, centre y, radius}")
o.append("static const int kPedalKnobMax = %d;" % nk)
o.append("static const int kPedalKnobCount[%d] = {%s};" % (np_, ", ".join(str(len(p["knobs"])) for p in L["pedals"])))
o.append("static const CGFloat kPedalKnob[%d][%d][4] = {%s};" % (np_, nk, ", ".join("{" + ", ".join(r(k) for k in pad(p["knobs"])) + "}" for p in L["pedals"])))
o.append("// where each knob's name is printed on the pedal (centre x, y and the widest it may be on the panel), in kPedalKnob's order")
o.append("static const CGFloat kPedalKnobPrint[%d][%d][3] = {%s};" % (np_, nk, ", ".join("{" + ", ".join(r(k) for k in (p["knobPrint"] + [[0, 0, 0]] * nk)[:nk]) + "}" for p in L["pedals"])))
o.append("// each pedal's label strips (a twin has two), in the same frame: the window prints the pedal's name and kind on them")
o.append("static const int kPedalPlateCount[%d] = {%s};" % (np_, ", ".join(str(len(p["plates"])) for p in L["pedals"])))
o.append("static const CGFloat kPedalPlate[%d][2][4] = {%s};" % (np_, ", ".join("{" + ", ".join(r(q) for q in (p["plates"] + [[0, 0, 0, 0]])[:2]) + "}" for p in L["pedals"])))
o.append("// how light each pedal is, as rendered, under its knobs' names and under its label strips (linear luminance)")
o.append("static const CGFloat kPedalPanelLum[%d] = {%s};" % (np_, ", ".join("%.3f" % lit(p, [[x - w / 2, y - 3, x + w / 2, y + 3] for x, y, w in p["knobPrint"]]) for p in L["pedals"])))
o.append("static const CGFloat kPedalStripLum[%d] = {%s};" % (np_, ", ".join("%.3f" % lit(p, p["plates"]) for p in L["pedals"])))
o.append("static const CGFloat kBoardRect[4] = %s;   // board.jpg, in the window" % r(L["board"]))
o.append("static const CGFloat kStageFloorY = %.1f;" % L["floorY"])
open(sys.argv[2], "w", newline="\n").write("\n".join(o) + "\n"); print("wrote", sys.argv[2])
PY
du -sh "$RES"
