# Frost Cab

One FL Studio plugin that is a whole guitar rig: a pedalboard, an amp head and a speaker cabinet with a mic (or the
rotary speaker in place of the cabinet). AU v2 effect, `aufx` / `FCab` / `FrML`, FL name **Frost: Frost Cab**.

Every pedal and amp in it is that plugin's own engine, `#include`d from its own folder (`PedalCircuits/src`,
`FrostAmps/src`). Its name and knobs come from that plugin's `kInfo` and `kParams`. Rename a pedal or add a knob there
and Frost Cab follows on the next build. `src/frostcab.hpp` holds the board order (`kBoard`), the amps, the cabinets
and the presets. Its header explains the fixed parameter ids that keep FL's saved songs working.

## Build (Mac, Apple silicon)

```
au/build.sh                  # FrostCab.component, signed ad hoc, installed for this user (never while FL is open)
NOINSTALL=1 TEST=1 au/build.sh   # build only, after tools/cabtest.cpp passes
tools/build-cab-check.sh     # build, then open the built plugin the way FL does and check it (tools/cab_check.mm)
```

`tools/cabtest.cpp` checks the sound: every board pedal against its own plugin, sample for sample, the presets, levels
across the amp heads. `tools/cab_check.mm` checks the window. It opens the plugin and clicks, drags and scrolls the
real view. It checks that every word is 13 pt or more and never cut off. It writes screenshots to `shots/`.

## The window

`au/CabView.mm` is the window. It shows a stage in one of three rooms (HENDRIX, BLUES HALL, OASIS). The chosen head
stands on the chosen cabinet. In front is the pedal board, holding only the pedals you put down, in signal order. Click
the head, the cabinet or a pedal and its knobs come up big in the strip along the bottom. The arrows beside the head
and the cabinet swap them. The dashed spot on the board puts the next pedal down. Every knob on a pedal's face turns
too: drag it up or down (Shift for fine), double-click to reset, scroll to nudge.

Changed 2026-12-08 (the owner's ask: the pedals "should look more like a real boss stompbox and they should be oriented
towards you like fl's hardcore plugin. the background is also obviously ai generated and ugly"):

- Each pedal is a compact stompbox seen from straight above, toe towards you, on a carpeted board that runs the
  width of the window. The two-in-one Deep Freeze is a twin. The white pointers on
  the face knobs are drawn by the window, so they show the real values.
- The three rooms are modelled and lit in Blender like the amps, replacing the painted walls:
  - HENDRIX is a velvet drape with two lava lamps.
  - BLUES HALL is a brick wall with timber posts and two bare bulbs.
  - OASIS is a night courtyard: a low adobe wall with a tile band and brass lanterns, then dunes, palms, a moon and
    stars beyond it.
- The pedals have winter names, and only a BOSS replica the owner can match keeps its code (the DS-1); see
  `PedalCircuits/README.md`, "Names". Their names on the board, the presets and the cabinet choice (Blizzard, the
  rotary speaker) follow.
- Each pedal on the board carries its print, as a real compact does (the owner's pick, "Add small knob labels"):
  - its name in capitals, and its kind under it, on its label strip (a twin: its name on the left strip, its kind on
    the right);
  - each knob's name under the knob, all at one size per pedal: the biggest at which no name runs off the panel and
    two neighbours keep 2.5 pt apart. Where the plain words do not fit at 5 pt, a pedal maker's short form does
    (`kPrintShort` in `au/CabView.mm`: F.BACK, INTENS., WOW, OUTPUT, SPEED, -2, -1);
  - dark ink where the rendered paint is light (over 0.3 linear luminance: orange, silver, cream, light blue) and
    light ink on the rest, as real pedals are printed.
  The print scales with the pedal picture: 5.5 to 9 pt with up to eleven pedals down, from 3.1 pt with all sixteen.
  It is the window's one lettering under 13 pt (FrostSuite SUITE.md "Readable windows"; `kCabMinPrintPt` 2.8 pt in
  `au/cab_ui.h`). cab_check checks that it fits and is never smaller than that, and that every pedal prints its
  name, its kind and one name per face knob.

## The pictures

Everything you see is a render of one Blender scene, `art/build_cab.py`. It renders every cabinet, every head on
every seat, every pedal, the board and the three rooms to `art/out` (committed). It also writes `layout.json`, which
records where each picture lands in the 1280 x 800 window. Then `tools/make_art.sh` puts them in `au/Resources`, with
the PNGs' edges faded. It writes `au/CabLayout.h` from the layout: each picture's place, each pedal's face knobs, the
board, the stack's floor line, where each pedal's print goes (its label strips; the spot under each knob and how wide a
name may be there), and how light the rendered pedal is under that print (measured on the renders, so the lights'
lift counts: the paint colour alone chose wrong ink for seven pedals).

```
/Applications/Blender.app/Contents/MacOS/Blender -b -P art/build_cab.py -- art/out 96
tools/make_art.sh            # BLENDER_PY=<a Blender's python> if it is not in /Applications
```

Options after `--`: `--only walls` (or `cabs`, `heads`, `pedals`, `board`, `wall-oasis`, `pedal-TS80`, a comma
list), `--pct 50` for a quick half-size look, `--layout-only` to write `layout.json` without rendering, `--preview`.
On Windows the same script runs in Blender 5.2 (it renders on the CPU there, about an hour for the full set at 96
samples).

A room's props are placed by where the window shows them (`at_pt`: a window point to a point on a plane in the scene).
They stand at the window's left and right edges, clear of the stack and the names beside it.
