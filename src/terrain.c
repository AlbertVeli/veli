// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "terrain.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "spline.h"
#include "tiled.h"

static bool coordinate(const cJSON *item, float *out)
{
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) ||
        fabs(item->valuedouble) > 100000.0) {
        return false;
    }
    *out = (float)item->valuedouble;
    return true;
}

static bool point(const cJSON *item, b2Vec2 *out)
{
    return cJSON_IsArray(item) && cJSON_GetArraySize(item) == 2 &&
           coordinate(item->child, &out->x) && coordinate(item->child->next, &out->y);
}

bool veli_map_sample(veli_map *map)
{
    int used = 0;
    for (int i = 0; i < map->contour_count; i++) {
        veli_contour *c = &map->contours[i];
        int n = veli_spline_count(c->count, c->closed, c->samples);
        if (!n || used + n > VELI_MAX_SAMPLED_POINTS ||
            veli_spline_sample(c->points, c->corner, c->count, c->closed,
                               c->samples, map->sampled + used, n) != n) {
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

bool veli_map_set_tank_seconds(veli_map *map, double seconds)
{
    if (!isfinite(seconds) || seconds < 0.01 || seconds > 86400) {
        return false;
    }
    map->tank_seconds = (float)seconds;
    return true;
}

static const char *parse_map(veli_map *map, const cJSON *root)
{
    if (!cJSON_IsObject(root)) {
        return "expected a JSON object";
    }
    const cJSON *tank = cJSON_GetObjectItemCaseSensitive(root, "tank_seconds");
    if (tank && (!cJSON_IsNumber(tank) || !veli_map_set_tank_seconds(map, tank->valuedouble))) {
        return "tank_seconds must be between 0.01 and 86400";
    }
    // Unversioned demo maps predate the version field and use the v1 layout.
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (version && (!cJSON_IsNumber(version) || version->valuedouble != 1)) {
        return "unsupported map version (expected 1)";
    }
    if (!point(cJSON_GetObjectItemCaseSensitive(root, "spawn"), &map->spawn) ||
        !point(cJSON_GetObjectItemCaseSensitive(root, "jump_spawn"), &map->jump_spawn)) {
        return "spawn and jump_spawn must be [x, y] points";
    }
    if (!coordinate(cJSON_GetObjectItemCaseSensitive(root, "turnaround_x"),
                    &map->turnaround_x) || map->turnaround_x <= map->spawn.x) {
        return "turnaround_x must be to the right of spawn";
    }
    const cJSON *roof = cJSON_GetObjectItemCaseSensitive(root, "roof");
    b2Vec2 roof_points[2];
    if (!cJSON_IsArray(roof) || cJSON_GetArraySize(roof) != 2 ||
        !point(roof->child, &roof_points[0]) ||
        !point(roof->child->next, &roof_points[1]) ||
        b2Distance(roof_points[0], roof_points[1]) < 0.01f) {
        return "roof needs two distinct [x, y] points";
    }
    const cJSON *ground = cJSON_GetObjectItemCaseSensitive(root, "ground");
    if (!cJSON_IsArray(ground) || cJSON_GetArraySize(ground) < 2) {
        return "ground needs at least two points";
    }
    // The v1 layout is one floor and one roof segment, drawn as-is.
    map->contour_count = 2;
    veli_contour *surface = &map->contours[0];
    veli_contour *ceiling = &map->contours[1];
    surface->solid = VELI_SOLID_RIGHT;
    surface->samples = 1;
    ceiling->solid = VELI_SOLID_LEFT;
    ceiling->samples = 1;
    ceiling->roof = true;
    ceiling->count = 2;
    ceiling->points[0] = roof_points[0];
    ceiling->points[1] = roof_points[1];
    const cJSON *item;
    cJSON_ArrayForEach(item, ground) {
        if (surface->count == VELI_MAX_CONTOUR_POINTS) {
            return "too many ground points";
        }
        b2Vec2 p;
        if (!point(item, &p)) {
            return "expected a ground point [x, y]";
        }
        if (surface->count) {
            b2Vec2 prev = surface->points[surface->count - 1];
            if (p.x < prev.x || b2Distance(prev, p) < 0.01f) {
                return "ground must run left to right with points at least 1 cm apart";
            }
        }
        surface->points[surface->count++] = p;
    }
    const cJSON *samples = cJSON_GetObjectItemCaseSensitive(root, "ground_samples");
    if (samples) {
        if (!cJSON_IsNumber(samples) || samples->valuedouble < 1 ||
            samples->valuedouble > VELI_SPLINE_MAX_SAMPLES ||
            samples->valuedouble != floor(samples->valuedouble)) {
            return "ground_samples must be an integer from 1 to 64";
        }
        surface->samples = (int)samples->valuedouble;
    }
    const cJSON *corners = cJSON_GetObjectItemCaseSensitive(root, "ground_corners");
    if (corners) {
        if (!cJSON_IsArray(corners)) {
            return "ground_corners must be an array of point indices";
        }
        cJSON_ArrayForEach(item, corners) {
            if (!cJSON_IsNumber(item) || item->valuedouble < 0 ||
                item->valuedouble >= surface->count ||
                item->valuedouble != floor(item->valuedouble)) {
                return "ground_corners must be an array of point indices";
            }
            surface->corner[(int)item->valuedouble] = true;
        }
    }
    float left = surface->points[0].x, right = surface->points[surface->count - 1].x;
    if (map->spawn.x < left || map->turnaround_x > right ||
        map->jump_spawn.x < left || map->jump_spawn.x > right) {
        return "spawn points and turnaround_x must lie within the course";
    }
    const cJSON *stations = cJSON_GetObjectItemCaseSensitive(root, "fuel_stations");
    map->stations.count = 0;
    if (stations) {
        if (!cJSON_IsArray(stations)) {
            return "fuel_stations must be an array of [x, y] points";
        }
        cJSON_ArrayForEach(item, stations) {
            b2Vec2 p;
            if (map->stations.count == 32 || !point(item, &p) ||
                p.x < left || p.x > right) {
                return "expected up to 32 fuel stations within the course";
            }
            map->stations.points[map->stations.count++] = p;
        }
    }
    return veli_map_sample(map) ? NULL : "map geometry is invalid";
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
        } else if (veli_tiled_detect(root)) {
            error = veli_tiled_parse(&candidate, root, msg, sizeof msg);
        } else {
            error = parse_map(&candidate, root);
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
