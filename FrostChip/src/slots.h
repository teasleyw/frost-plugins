// The sampler slots' choices by name, for the plugin (FL's list) and the window alike: 0 EMPTY, 1 YOUR FILE (a sound
// dropped on the slot), then the factory one-shots of src/oneshots.h in their fixed order.
#pragma once
#include "chip_params.h"
#include "oneshots.h"
inline const char *chipSlotName(int i) { return i <= kChipSlotEmpty ? "EMPTY" : i == kChipSlotFile ? "YOUR FILE" : (i - kChipSlotFirstShot < (int)kNumOneShots ? kChipOneShots[i - kChipSlotFirstShot].name : "-"); }
