// Audio Unit (v2) effect for FL Studio: CHOIR LEAD, a banjo or a guitar as the lead of a choir with a shimmer behind it
// (src/choirlead.hpp), through the Frost suite's one pedal adapter. Name, knobs and subtype all come from
// choirlead::kInfo / choirlead::kParams -- nothing is retyped here. Its own bundle FrostChoirLead.component (FrML/ChLd).
// Build: au/build-choirlead.sh.
#include "../../FrostSuite/kit/pedal_au.hpp"
#include "../src/choirlead.hpp"
// its drawn window is ChoirLeadView.mm (built into this bundle); the window macro also adds the "On" footswitch
FROST_PEDAL_AU_WINDOW(choirlead, "com.frostmilano.choirlead", "FrostChoirLeadViewFactory_1")
