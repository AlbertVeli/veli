// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_TERRAIN_H
#define VELI_TERRAIN_H

#include <stdbool.h>
#include <stddef.h>
#include "box2d/box2d.h"

#define VELI_MAX_CONTOURS 16
#define VELI_MAX_CONTOUR_POINTS 256
// Total sampled points across all contours of a map.
#define VELI_MAX_SAMPLED_POINTS 8192

typedef struct veli_stations {
    b2Vec2 points[32];
    int count;
} veli_stations;

// Which side of the contour is solid, looking along its point order.
typedef enum veli_solid_side {
    VELI_SOLID_RIGHT, // floors: points run left to right with rock below
    VELI_SOLID_LEFT   // ceilings: points run left to right with rock above
} veli_solid_side;

typedef struct veli_contour {
    b2Vec2 points[VELI_MAX_CONTOUR_POINTS];
    bool corner[VELI_MAX_CONTOUR_POINTS]; // sharp corner at this control point
    int count;
    bool closed;
    veli_solid_side solid;
    bool roof;    // touching it counts as a roof hit
    int samples; // spline samples per segment; 1 keeps the control polygon
    // Sampled geometry, shared by rendering and collision: a range in
    // veli_map.sampled.
    int first;
    int sampled_count;
} veli_contour;

typedef struct veli_map {
    veli_stations stations;
    veli_contour contours[VELI_MAX_CONTOURS];
    int contour_count;
    b2Vec2 sampled[VELI_MAX_SAMPLED_POINTS];
    b2Vec2 spawn;
    b2Vec2 jump_spawn;
    float turnaround_x, turnaround_y;
    float rival_speed; // Zero uses the default cruising speed.
    bool has_evil_start; // optional tunnel entrance marker
    float evil_start_x;
    float tank_seconds; // Zero inherits the configured tank duration.
} veli_map;

// Sampled points of a contour; *count receives their number.
const b2Vec2 *veli_map_points(const veli_map *map, int contour, int *count);

bool veli_chain_valid(const b2Vec2 *points, int count, bool closed);

// Fills in sampled geometry for every contour. Returns false if a contour is
// invalid or the map exceeds VELI_MAX_SAMPLED_POINTS.
bool veli_map_sample(veli_map *map);

// Coordinates are in metres, with positive Y upwards. Failure leaves map unchanged.
bool veli_map_load(veli_map *map, const char *path, char *err, size_t err_size);

#endif
