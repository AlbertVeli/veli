// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "terrain.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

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

static const char *parse_map(veli_map *map, const cJSON *root)
{
    if (!cJSON_IsObject(root)) {
        return "expected a JSON object";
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
    if (!cJSON_IsArray(roof) || cJSON_GetArraySize(roof) != 2 ||
        !point(roof->child, &map->roof.point1) ||
        !point(roof->child->next, &map->roof.point2) ||
        b2Distance(map->roof.point1, map->roof.point2) < 0.01f) {
        return "roof needs two distinct [x, y] points";
    }
    const cJSON *ground = cJSON_GetObjectItemCaseSensitive(root, "ground");
    if (!cJSON_IsArray(ground) || cJSON_GetArraySize(ground) < 2) {
        return "ground needs at least two points";
    }
    map->count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, ground) {
        if (map->count == VELI_MAX_GROUND_POINTS) {
            return "too many ground points";
        }
        b2Vec2 p;
        if (!point(item, &p)) {
            return "expected a ground point [x, y]";
        }
        if (map->count) {
            b2Vec2 prev = map->ground[map->count - 1];
            if (p.x < prev.x || b2Distance(prev, p) < 0.01f) {
                return "ground must run left to right with points at least 1 cm apart";
            }
        }
        map->ground[map->count++] = p;
    }
    float left = map->ground[0].x, right = map->ground[map->count - 1].x;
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
    return NULL;
}

bool veli_map_load(veli_map *map, const char *path, char *err, size_t err_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        snprintf(err, err_size, "%s: %s", path, strerror(errno));
        return false;
    }
    enum { LIMIT = 65536 };
    char *data = malloc(LIMIT + 1);
    if (!data) {
        fclose(file);
        snprintf(err, err_size, "out of memory loading map");
        return false;
    }
    size_t size = fread(data, 1, LIMIT + 1, file);
    bool failed = ferror(file);
    fclose(file);
    const char *error = NULL;
    if (failed || size > LIMIT) {
        error = failed ? "map read failed" : "map exceeds 64 KiB";
    } else {
        data[size] = 0;
        const char *end = NULL;
        cJSON *root = cJSON_ParseWithLengthOpts(data, size + 1, &end, true);
        veli_map candidate = {0};
        error = root && end == data + size ? parse_map(&candidate, root) : "invalid JSON";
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
