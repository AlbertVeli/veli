// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_BIKE_H
#define VELI_BIKE_H

#include <stdbool.h>
#include <stddef.h>

#include "params.h"

#define VELI_DEFAULT_BIKE "zedexaki"

// Applies a bike's fork, shock, brake and engine settings to p. The JSON file is
//   {"name": "...", "fork": {"hertz", "damping", "lower", "upper"},
//    "shock": {same keys}, "brakes": {"front", "rear"},
//    "engine": {"speed", "torque", "tank_seconds"}}
// Omitted settings keep their current values; unknown keys, non-numbers and
// out-of-range values are errors. On failure p is unchanged and err is set.
bool veli_bike_load(veli_params *p, const char *path, char *err, size_t err_size);

#endif
