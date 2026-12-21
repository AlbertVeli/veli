// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "tiled.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spline.h"

#define MIN_POINT_SPACING 0.01f
#define MAX_PIXELS 1000000.0
#define MAX_COORD 100000.0

typedef struct converter {
    double ppm;
    double height_px;
} converter;

typedef struct kind_flags {
    bool seen_spawn, seen_jump, seen_turn, seen_evil;
    bool has_floor;
} kind_flags;

static const char *fail(char *msg, size_t size, const char *fmt, const char *a, int n)
{
    snprintf(msg, size, fmt, a, n);
    return msg;
}

static bool number(const cJSON *item, double *out)
{
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) ||
        fabs(item->valuedouble) > MAX_PIXELS) {
        return false;
    }
    *out = item->valuedouble;
    return true;
}

static const cJSON *property(const cJSON *owner, const char *name)
{
    const cJSON *props = cJSON_GetObjectItemCaseSensitive(owner, "properties");
    const cJSON *p;
    cJSON_ArrayForEach(p, props) {
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(p, "name");
        if (cJSON_IsString(n) && strcmp(n->valuestring, name) == 0) {
            return cJSON_GetObjectItemCaseSensitive(p, "value");
        }
    }
    return NULL;
}

static b2Vec2 convert(const converter *c, double x, double y)
{
    return (b2Vec2){(float)(x / c->ppm), (float)((c->height_px - y) / c->ppm)};
}

static bool in_range(b2Vec2 p)
{
    return fabsf(p.x) <= MAX_COORD && fabsf(p.y) <= MAX_COORD;
}

static float cross(b2Vec2 o, b2Vec2 a, b2Vec2 b)
{
    return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

static bool segments_cross(b2Vec2 a, b2Vec2 b, b2Vec2 c, b2Vec2 d)
{
    float d1 = cross(a, b, c), d2 = cross(a, b, d);
    float d3 = cross(c, d, a), d4 = cross(c, d, b);
    return ((d1 > 0) != (d2 > 0)) && d1 != 0 && d2 != 0 &&
           ((d3 > 0) != (d4 > 0)) && d3 != 0 && d4 != 0;
}

static bool self_intersects(const b2Vec2 *p, int n, bool closed)
{
    int segs = closed ? n : n - 1;
    for (int i = 0; i < segs; i++) {
        for (int j = i + 2; j < segs; j++) {
            if (closed && i == 0 && j == segs - 1) {
                continue;
            }
            if (segments_cross(p[i], p[(i + 1) % n], p[j], p[(j + 1) % n])) {
                return true;
            }
        }
    }
    return false;
}

static double signed_area(const b2Vec2 *p, int n)
{
    double a = 0;
    for (int i = 0; i < n; i++) {
        b2Vec2 q = p[(i + 1) % n];
        a += (double)p[i].x * q.y - (double)q.x * p[i].y;
    }
    return 0.5f * a;
}

static void reverse_contour(veli_contour *c)
{
    for (int i = 0, j = c->count - 1; i < j; i++, j--) {
        b2Vec2 p = c->points[i];
        c->points[i] = c->points[j];
        c->points[j] = p;
        bool k = c->corner[i];
        c->corner[i] = c->corner[j];
        c->corner[j] = k;
    }
}

static const char *parse_corners(veli_contour *c, const cJSON *value, char *msg, size_t size)
{
    if (!value) {
        return NULL;
    }
    if (!cJSON_IsString(value)) {
        return fail(msg, size, "corners must be a string like \"0,3\" or \"all\"", "contour", 0);
    }
    if (strcmp(value->valuestring, "all") == 0) {
        for (int i = 0; i < c->count; i++) {
            c->corner[i] = true;
        }
        return NULL;
    }
    const char *s = value->valuestring;
    while (*s) {
        char *end;
        long index = strtol(s, &end, 10);
        if (end == s || index < 0 || index >= c->count ||
            (*end != ',' && *end != 0)) {
            return fail(msg, size, "corners must list point indices below %s%d", "", c->count);
        }
        c->corner[index] = true;
        s = *end ? end + 1 : end;
    }
    return NULL;
}

static const char *parse_points(veli_contour *c, const cJSON *list, const cJSON *obj,
                                const converter *conv, bool closed,
                                char *msg, size_t size)
{
    double ox, oy;
    if (!number(cJSON_GetObjectItemCaseSensitive(obj, "x"), &ox) ||
        !number(cJSON_GetObjectItemCaseSensitive(obj, "y"), &oy)) {
        return fail(msg, size, "object needs numeric x and y", "contour", 0);
    }
    int count = cJSON_GetArraySize(list);
    if (count < (closed ? 3 : 2) || count > VELI_MAX_CONTOUR_POINTS) {
        return fail(msg, size, "contours need %s 2..256 points (3..256 if closed)", "", 0);
    }
    c->count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, list) {
        double px, py;
        if (!number(cJSON_GetObjectItemCaseSensitive(item, "x"), &px) ||
            !number(cJSON_GetObjectItemCaseSensitive(item, "y"), &py)) {
            return fail(msg, size, "points need numeric x and y", "contour", 0);
        }
        b2Vec2 p = convert(conv, ox + px, oy + py);
        if (!in_range(p)) {
            return fail(msg, size, "point outside +-100 km", "contour", 0);
        }
        c->points[c->count++] = p;
    }
    int edges = closed ? count : count - 1;
    for (int i = 0; i < edges; i++) {
        if (b2Distance(c->points[i], c->points[(i + 1) % count]) < MIN_POINT_SPACING) {
            return fail(msg, size, "points must be at least 1 cm apart", "contour", 0);
        }
    }
    if (self_intersects(c->points, count, closed)) {
        return fail(msg, size, "contour crosses itself", "contour", 0);
    }
    return NULL;
}

static const char *parse_contour(veli_map *map, const cJSON *obj, const char *kind,
                                 const converter *conv, kind_flags *flags,
                                 char *msg, size_t size)
{
    if (map->contour_count == VELI_MAX_CONTOURS) {
        return fail(msg, size, "too many contours (limit %s%d)", "", VELI_MAX_CONTOURS);
    }
    bool closed = strcmp(kind, "rock") == 0 || strcmp(kind, "hollow") == 0;
    const cJSON *list =
        cJSON_GetObjectItemCaseSensitive(obj, closed ? "polygon" : "polyline");
    if (!cJSON_IsArray(list)) {
        return fail(msg, size, closed ? "%s objects must be polygons"
                                      : "%s objects must be polylines", kind, 0);
    }
    veli_contour *c = &map->contours[map->contour_count];
    *c = (veli_contour){.closed = closed};
    const char *error = parse_points(c, list, obj, conv, closed, msg, size);
    if (error) {
        return error;
    }

    double samples = VELI_TILED_DEFAULT_SAMPLES;
    const cJSON *value = property(obj, "samples");
    if (value && (!number(value, &samples) || samples < 1 ||
                  samples > VELI_SPLINE_MAX_SAMPLES || samples != floor(samples))) {
        return fail(msg, size, "samples must be an integer from 1 to %s%d", "", VELI_SPLINE_MAX_SAMPLES);
    }
    c->samples = (int)samples;
    error = parse_corners(c, property(obj, "corners"), msg, size);
    if (error) {
        return error;
    }

    bool roof = false;
    if (closed) {
        // Chains keep solid on their right, which is clockwise for rock
        // and counter-clockwise around a hollow.
        bool want_clockwise = strcmp(kind, "rock") == 0;
        double area = signed_area(c->points, c->count);
        if (area == 0) {
            return fail(msg, size, "%s polygon has zero area", kind, 0);
        }
        if ((area < 0) != want_clockwise) {
            reverse_contour(c);
        }
        c->solid = VELI_SOLID_RIGHT;
    } else if (strcmp(kind, "wall") == 0) {
        const cJSON *solid = property(obj, "solid");
        c->solid = VELI_SOLID_RIGHT;
        if (solid) {
            if (!cJSON_IsString(solid) || (strcmp(solid->valuestring, "left") != 0 &&
                                           strcmp(solid->valuestring, "right") != 0)) {
                return fail(msg, size, "solid must be \"left\" or \"right\"%s", "", 0);
            }
            c->solid = strcmp(solid->valuestring, "left") == 0 ? VELI_SOLID_LEFT
                                                               : VELI_SOLID_RIGHT;
        }
    } else {
        // Floors and ceilings run left to right, whichever way they were drawn.
        if (c->points[0].x == c->points[c->count - 1].x) {
            return fail(msg, size, "%s needs different start and end x", kind, 0);
        }
        if (c->points[0].x > c->points[c->count - 1].x) {
            reverse_contour(c);
        }
        bool ceiling = strcmp(kind, "ceiling") == 0;
        c->solid = ceiling ? VELI_SOLID_LEFT : VELI_SOLID_RIGHT;
        roof = ceiling;
        flags->has_floor |= !ceiling;
    }
    value = property(obj, "roof");
    if (value) {
        if (!cJSON_IsBool(value)) {
            return fail(msg, size, "roof must be true or false%s", "", 0);
        }
        roof = cJSON_IsTrue(value);
    }
    c->roof = roof;
    flags->has_floor |= closed || strcmp(kind, "wall") == 0;
    map->contour_count++;
    return NULL;
}

static const char *parse_point_object(veli_map *map, const cJSON *obj, const char *kind,
                                      const converter *conv, kind_flags *flags,
                                      char *msg, size_t size)
{
    double x, y;
    if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(obj, "point")) ||
        !number(cJSON_GetObjectItemCaseSensitive(obj, "x"), &x) ||
        !number(cJSON_GetObjectItemCaseSensitive(obj, "y"), &y)) {
        return fail(msg, size, "%s objects must be points", kind, 0);
    }
    b2Vec2 p = convert(conv, x, y);
    if (!in_range(p)) {
        return fail(msg, size, "%s outside +-100 km", kind, 0);
    }
    if (strcmp(kind, "evil_start") == 0) {
        if (flags->seen_evil) {
            return fail(msg, size, "more than one %s point", kind, 0);
        }
        flags->seen_evil = true;
        map->has_evil_start = true;
        map->evil_start_x = p.x;
    } else if (strcmp(kind, "spawn") == 0 || strcmp(kind, "jump_spawn") == 0 ||
        strcmp(kind, "turnaround") == 0) {
        bool *seen = kind[0] == 's' ? &flags->seen_spawn
                   : kind[0] == 'j' ? &flags->seen_jump : &flags->seen_turn;
        if (*seen) {
            return fail(msg, size, "more than one %s point", kind, 0);
        }
        *seen = true;
        if (kind[0] == 's') {
            map->spawn = p;
        } else if (kind[0] == 'j') {
            map->jump_spawn = p;
        } else {
            map->turnaround_x = p.x;
            map->turnaround_y = p.y;
        }
    } else {
        if (map->stations.count == 32) {
            return fail(msg, size, "too many fuel stations (limit 32)%s", "", 0);
        }
        map->stations.points[map->stations.count++] = p;
    }
    return NULL;
}

static bool in_course(float x, float min_x, float max_x)
{
    return x >= min_x && x <= max_x;
}

const char *veli_tiled_parse(veli_map *map, const cJSON *root, char *msg, size_t msg_size)
{
    const cJSON *layers = cJSON_GetObjectItemCaseSensitive(root, "layers");
    if (!cJSON_IsArray(layers)) {
        return fail(msg, msg_size, "not a Tiled map%s", "", 0);
    }
    if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "infinite"))) {
        return fail(msg, msg_size, "infinite Tiled maps are not supported%s", "", 0);
    }
    double w, h, tw, th;
    if (!number(cJSON_GetObjectItemCaseSensitive(root, "width"), &w) ||
        !number(cJSON_GetObjectItemCaseSensitive(root, "height"), &h) ||
        !number(cJSON_GetObjectItemCaseSensitive(root, "tilewidth"), &tw) ||
        !number(cJSON_GetObjectItemCaseSensitive(root, "tileheight"), &th) ||
        w < 1 || h < 1 || tw < 1 || th < 1 || w * tw > MAX_PIXELS || h * th > MAX_PIXELS) {
        return fail(msg, msg_size, "map needs positive width, height, tilewidth and tileheight%s", "", 0);
    }
    converter conv = {.ppm = VELI_TILED_DEFAULT_PPM, .height_px = h * th};
    const cJSON *ppm = property(root, "pixels_per_metre");
    if (ppm && (!number(ppm, &conv.ppm) || conv.ppm < 1 || conv.ppm > 1000)) {
        return fail(msg, msg_size, "pixels_per_metre must be from 1 to 1000%s", "", 0);
    }

    memset(map, 0, sizeof *map);
    const cJSON *tank = property(root, "tank_seconds");
    if (tank) {
        double seconds;
        if (!number(tank, &seconds) || seconds < 0.01 || seconds > 86400) {
            return "tank_seconds must be between 0.01 and 86400";
        }
        map->tank_seconds = (float)seconds;
    }
    const cJSON *rival = property(root, "rival_speed");
    if (rival) {
        double speed;
        if (!number(rival, &speed) || speed < 1 || speed > 100) {
            return "rival_speed must be between 1 and 100 m/s";
        }
        map->rival_speed = (float)speed;
    }
    kind_flags flags = {0};
    const cJSON *layer;
    cJSON_ArrayForEach(layer, layers) {
        const cJSON *type = cJSON_GetObjectItemCaseSensitive(layer, "type");
        if (cJSON_IsString(type) && strcmp(type->valuestring, "group") == 0) {
            return "Tiled group layers are unsupported";
        }
        // Decorative layers may have their own offsets and parallax. Neither
        // changes world coordinates or requires loading art for simulation.
        if (!cJSON_IsString(type) || strcmp(type->valuestring, "objectgroup") != 0) {
            continue;
        }
        const cJSON *dx = cJSON_GetObjectItemCaseSensitive(layer, "offsetx");
        const cJSON *dy = cJSON_GetObjectItemCaseSensitive(layer, "offsety");
        if ((dx && (!cJSON_IsNumber(dx) || dx->valuedouble != 0)) ||
            (dy && (!cJSON_IsNumber(dy) || dy->valuedouble != 0))) {
            return "Tiled object layer offsetx and offsety must be zero";
        }
        const cJSON *obj;
        cJSON_ArrayForEach(obj, cJSON_GetObjectItemCaseSensitive(layer, "objects")) {
            const cJSON *k = cJSON_GetObjectItemCaseSensitive(obj, "class");
            if (!cJSON_IsString(k)) {
                k = cJSON_GetObjectItemCaseSensitive(obj, "type");
            }
            if (!cJSON_IsString(k) || !k->valuestring[0]) {
                continue;
            }
            const char *kind = k->valuestring;
            const cJSON *rotation = cJSON_GetObjectItemCaseSensitive(obj, "rotation");
            if (cJSON_IsNumber(rotation) && rotation->valuedouble != 0) {
                return fail(msg, msg_size, "rotated %s objects are not supported", kind, 0);
            }
            const char *error;
            if (!strcmp(kind, "floor") || !strcmp(kind, "ceiling") || !strcmp(kind, "wall") ||
                !strcmp(kind, "rock") || !strcmp(kind, "hollow")) {
                error = parse_contour(map, obj, kind, &conv, &flags, msg, msg_size);
            } else if (!strcmp(kind, "spawn") || !strcmp(kind, "jump_spawn") ||
                       !strcmp(kind, "turnaround") || !strcmp(kind, "evil_start") ||
                       !strcmp(kind, "fuel_station")) {
                error = parse_point_object(map, obj, kind, &conv, &flags, msg, msg_size);
            } else {
                return fail(msg, msg_size, "unknown object class \"%s\"", kind, 0);
            }
            if (error) {
                return error;
            }
        }
    }

    if (!flags.has_floor) {
        return fail(msg, msg_size, "map needs at least one floor, wall or rock%s", "", 0);
    }
    if (!flags.seen_spawn || !flags.seen_turn) {
        return fail(msg, msg_size, "map needs a spawn and a turnaround point%s", "", 0);
    }
    if (!flags.seen_jump) {
        map->jump_spawn = map->spawn;
    }
    float min_x = map->contours[0].points[0].x, max_x = min_x;
    for (int i = 0; i < map->contour_count; i++) {
        for (int j = 0; j < map->contours[i].count; j++) {
            min_x = fminf(min_x, map->contours[i].points[j].x);
            max_x = fmaxf(max_x, map->contours[i].points[j].x);
        }
    }
    bool inside = in_course(map->spawn.x, min_x, max_x) &&
                  in_course(map->jump_spawn.x, min_x, max_x) &&
                  in_course(map->turnaround_x, min_x, max_x);
    for (int i = 0; i < map->stations.count; i++) {
        inside &= in_course(map->stations.points[i].x, min_x, max_x);
    }
    if (!inside) {
        return fail(msg, msg_size, "spawn points, turnaround and fuel stations must lie within the course%s", "", 0);
    }
    if (map->turnaround_x <= map->spawn.x) {
        return fail(msg, msg_size, "turnaround must be to the right of spawn%s", "", 0);
    }
    if (map->has_evil_start &&
        (!in_course(map->evil_start_x, min_x, max_x) || map->evil_start_x <= map->spawn.x ||
         map->evil_start_x >= map->turnaround_x)) {
        return fail(msg, msg_size, "evil_start must lie between spawn and turnaround%s", "", 0);
    }
    if (!veli_map_sample(map)) {
        return fail(msg, msg_size, "map geometry is invalid or too large%s", "", 0);
    }
    return NULL;
}
