// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_TERRAIN_H
#define VELI_TERRAIN_H

#include <stdbool.h>
#include <stddef.h>
#include "box2d/box2d.h"

#define VELI_MAX_GROUND_POINTS 256

typedef struct veli_stations {
    b2Vec2 points[32];
    int count;
} veli_stations;

typedef struct veli_map {
    veli_stations stations;
    b2Vec2 ground[VELI_MAX_GROUND_POINTS];
    int count;
    b2Segment roof;
    b2Vec2 spawn;
    b2Vec2 jump_spawn;
    float turnaround_x;
} veli_map;

// Coordinates are in metres, with positive Y upwards. Failure leaves map unchanged.
bool veli_map_load(veli_map *map, const char *path, char *err, size_t err_size);

#endif
