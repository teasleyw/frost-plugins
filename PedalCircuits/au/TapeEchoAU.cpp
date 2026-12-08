// Frost: Glacier -- the tape echo engine (the Echoplex EP-3 and RE-201 circuits) (src/tapeecho.hpp) as its own FL Audio Unit.
// The suite's one adapter (FrostSuite/kit/pedal_au.hpp) takes the knobs and the name from the engine's kParams/kInfo.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/tapeecho.hpp"
// its drawn window is TapeEchoView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(tapeecho, "com.frostmilano.tapeecho", "FrostTapeEchoViewFactory_3")
