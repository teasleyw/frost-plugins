// Audio Unit (v2) effect for FL Studio: GUITAR 808, every pick of a guitar hits LOOK AT ME's 808 on the lowest note played
// (src/guitar808.hpp, whose 808 is LookAtMe/src/frost808.hpp, included, never copied), through the Frost suite's one pedal
// adapter. Name, knobs and subtype all come from guitar808::kInfo / guitar808::kParams -- nothing is retyped here. Its own
// bundle FrostGuitar808.component (FrML/Gt88). Build: au/build-guitar808.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/guitar808.hpp"
// its drawn window is Guitar808View.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(guitar808, "com.frostmilano.guitar808", "FrostGuitar808ViewFactory_1")
