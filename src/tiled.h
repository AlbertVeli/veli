// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_TILED_H
#define VELI_TILED_H

#ifdef VELI_CJSON_SUBDIR
#include <cjson/cJSON.h>
#else
#include <cJSON.h>
#endif
#include "terrain.h"

#define VELI_TILED_DEFAULT_PPM 32.0
#define VELI_TILED_DEFAULT_SAMPLES 8

// Builds a map from a parsed Tiled JSON (.tmj) document. Returns NULL on
// success, otherwise msg holding the reason. Object layers are read as:
//   class floor | ceiling | wall   polyline (open contour)
//   class rock | hollow            polygon (solid inside | solid outside)
//   class spawn | jump_spawn | turnaround | fuel_station   point
//   class evil_start               point, optional tunnel entrance (EVIL starts)
// Optional object properties: samples (int), corners (string "0,3" or "all"),
// roof (bool), solid ("left" | "right", walls only). The map property
// pixels_per_metre (default 32) sets the scale. Y is flipped so the bottom
// of the Tiled map is y = 0.
const char *veli_tiled_parse(veli_map *map, const cJSON *root, char *msg, size_t msg_size);

#endif
