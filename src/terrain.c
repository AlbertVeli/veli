// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "terrain.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spline.h"
#include "tiled.h"

static int side(b2Vec2 a, b2Vec2 b, b2Vec2 p)
{
    double cross = ((double)b.x - a.x) * ((double)p.y - a.y) -
                   ((double)b.y - a.y) * ((double)p.x - a.x);
    return (cross > 0) - (cross < 0);
}

static bool separated(float a, float b, float c, float d)
{
    return (a < c && a < d && b < c && b < d) ||
           (a > c && a > d && b > c && b > d);
}

bool veli_chain_valid(const b2Vec2 *points, int count, bool closed)
{
    if (count < (closed ? 3 : 2)) {
        return false;
    }
    int edges = closed ? count : count - 1;
    for (int i = 0; i < edges; i++) {
        b2Vec2 a = points[i], b = points[(i + 1) % count];
        // Box2D requires consecutive vertices farther apart than its linear slop.
        if (!b2IsValidVec2(a) || !b2IsValidVec2(b) || b2Distance(a, b) <= 0.005f) {
            return false;
        }
        if (closed || i > 0) {
            b2Vec2 prev = points[(i + count - 1) % count];
            if (side(prev, a, b) == 0 && b2Dot(b2Sub(a, prev), b2Sub(b, a)) < 0) {
                return false; // Adjacent edges double back.
            }
        }
        for (int j = 0; j < i - 1; j++) {
            if (closed && j == 0 && i == count - 1) {
                continue; // Neighbours at the loop seam.
            }
            b2Vec2 c = points[j], d = points[j + 1];
            if (separated(a.x, b.x, c.x, d.x) || separated(a.y, b.y, c.y, d.y)) {
                continue;
            }
            // Include endpoint touches and collinear overlaps.
            if (side(a, b, c) * side(a, b, d) <= 0 &&
                side(c, d, a) * side(c, d, b) <= 0) {
                return false;
            }
        }
    }
    return true;
}

bool veli_map_sample(veli_map *map)
{
    int used = 0;
    for (int i = 0; i < map->contour_count; i++) {
        veli_contour *c = &map->contours[i];
        int n = veli_spline_count(c->count, c->closed, c->samples);
        if (!n || used + n > VELI_MAX_SAMPLED_POINTS ||
            veli_spline_sample(c->points, c->corner, c->count, c->closed,
                               c->samples, map->sampled + used, n) != n ||
            !veli_chain_valid(map->sampled + used, n, c->closed)) {
            return false;
        }
        c->first = used;
        c->sampled_count = n;
        used += n;
    }
    return true;
}

const b2Vec2 *veli_map_points(const veli_map *map, int contour, int *count)
{
    const veli_contour *c = &map->contours[contour];
    *count = c->sampled_count;
    return map->sampled + c->first;
}

bool veli_map_load(veli_map *map, const char *path, char *err, size_t err_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(err, err_size, "%s: %s", path, strerror(errno));
        return false;
    }
    enum { LIMIT = 1 << 20 };
    char *data = malloc(LIMIT + 1);
    if (!data) {
        fclose(file);
        snprintf(err, err_size, "out of memory loading map");
        return false;
    }
    size_t size = fread(data, 1, LIMIT + 1, file);
    bool failed = ferror(file);
    fclose(file);
    char msg[200];
    const char *error = NULL;
    if (failed || size > LIMIT) {
        error = failed ? "map read failed" : "map exceeds 1 MiB";
    } else {
        data[size] = 0;
        const char *end = NULL;
        cJSON *root = cJSON_ParseWithLengthOpts(data, size + 1, &end, true);
        veli_map candidate = {0};
        if (!root || end != data + size) {
            error = "invalid JSON";
        } else {
            error = veli_tiled_parse(&candidate, root, msg, sizeof msg);
        }
        if (!error) {
            *map = candidate;
        }
        cJSON_Delete(root);
    }
    free(data);
    if (error) {
        snprintf(err, err_size, "%s: %s", path, error);
    }
    return !error;
}
