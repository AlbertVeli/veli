// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "params.h"
#include "sim.h"
#include "terrain.h"

static int failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,  \
                    #cond);                                                   \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static const char *path = "veli-test-tiled.tmp";

// A 640x320 px map (10 m x 5 m at 32 px/m) wrapped around the given objects.
static char *document(const char *objects, const char *props)
{
    static char text[8192];
    snprintf(text, sizeof text,
             "{\"type\":\"map\",\"width\":20,\"height\":10,\"tilewidth\":32,"
             "\"tileheight\":32,\"infinite\":false,\"properties\":[%s],"
             "\"layers\":[{\"type\":\"tilelayer\",\"data\":[]},"
             "{\"type\":\"objectgroup\",\"objects\":[%s{}]}]}",
             props, objects);
    return text;
}

static bool load(veli_map *map, const char *text, char *err)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        return false;
    }
    fputs(text, file);
    fclose(file);
    bool ok = veli_map_load(map, path, err, 256);
    if (!ok && getenv("VELI_TEST_VERBOSE")) {
        fprintf(stderr, "%s\n", err);
    }
    remove(path);
    return ok;
}

#define POINT(id, cls, x, y) \
    "{\"id\":" #id ",\"class\":\"" cls "\",\"point\":true,\"x\":" #x ",\"y\":" #y "},"
#define FLOOR_LTR \
    "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":" \
    "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},"
#define BASIC POINT(1, "spawn", 96, 256) POINT(2, "turnaround", 288, 256)

static veli_map *new_map(void)
{
    veli_map *map = calloc(1, sizeof *map);
    if (!map) {
        abort();
    }
    return map;
}

static void test_conversion(void)
{
    veli_map *map = new_map();
    char err[256];
    CHECK(load(map, document(BASIC
        "{\"id\":10,\"class\":\"floor\",\"x\":64,\"y\":160,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":32}]},", ""), err));
    // 64 px = 2 m; y = (320 - 160) / 32 = 5 m with Y pointing up.
    CHECK(map->contour_count == 1);
    CHECK(fabsf(map->contours[0].points[0].x - 2.0f) < 1e-5f);
    CHECK(fabsf(map->contours[0].points[0].y - 5.0f) < 1e-5f);
    // Offsets are relative to the object: (64 + 320) / 32 = 12, 4 m.
    CHECK(fabsf(map->contours[0].points[1].x - 12.0f) < 1e-5f);
    CHECK(fabsf(map->contours[0].points[1].y - 4.0f) < 1e-5f);
    CHECK(fabsf(map->spawn.x - 3.0f) < 1e-5f && fabsf(map->spawn.y - 2.0f) < 1e-5f);
    CHECK(map->jump_spawn.x == map->spawn.x);
    CHECK(fabsf(map->turnaround_x - 9.0f) < 1e-5f);
    // Default smoothing is 8 samples per segment.
    CHECK(map->contours[0].sampled_count == 9);
    CHECK(map->contours[0].samples == 8);

    // The scale is configurable.
    CHECK(load(map, document(BASIC FLOOR_LTR,
        "{\"name\":\"pixels_per_metre\",\"type\":\"float\",\"value\":64}"), err));
    CHECK(fabsf(map->spawn.x - 1.5f) < 1e-5f);
    free(map);
}

static void test_parallax_layers(void)
{
    veli_map *map = new_map();
    char err[256];
    const char *text =
        "{\"type\":\"map\",\"width\":20,\"height\":10,\"tilewidth\":32,\"tileheight\":32,"
        "\"parallaxoriginx\":64,\"parallaxoriginy\":96,\"layers\":["
        "{\"type\":\"imagelayer\",\"image\":\"distant.bmp\",\"offsetx\":-32,"
        "\"parallaxx\":0.15,\"parallaxy\":0.2},"
        "{\"type\":\"tilelayer\",\"offsety\":8,\"parallaxx\":0.65,\"data\":[]},"
        "{\"type\":\"objectgroup\",\"objects\":[" BASIC FLOOR_LTR "{}]}]}";
    CHECK(load(map, text, err));
    CHECK(map->contour_count == 1 && map->contours[0].sampled_count == 9);
    CHECK(map->sampled[0].x == 0 && map->sampled[0].y == 1);
    CHECK(map->sampled[8].x == 10 && map->sampled[8].y == 1);
    CHECK(map->spawn.x == 3 && map->spawn.y == 2 && map->turnaround_x == 9);
    free(map);
}

static void test_orientation(void)
{
    veli_map *map = new_map();
    char err[256];
    // A floor drawn right to left is reversed to run left to right.
    CHECK(load(map, document(BASIC
        "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":320,\"y\":0},{\"x\":160,\"y\":-32},{\"x\":0,\"y\":0}]},", ""), err));
    CHECK(map->contours[0].points[0].x < map->contours[0].points[2].x);
    CHECK(map->contours[0].points[1].y > map->contours[0].points[0].y);
    CHECK(map->contours[0].solid == VELI_SOLID_RIGHT && !map->contours[0].roof);

    // Ceilings have rock above and count as roof hits.
    CHECK(load(map, document(BASIC FLOOR_LTR
        "{\"id\":11,\"class\":\"ceiling\",\"x\":0,\"y\":32,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},", ""), err));
    CHECK(map->contour_count == 2);
    CHECK(map->contours[1].solid == VELI_SOLID_LEFT && map->contours[1].roof);

    // Rock and hollow polygons are wound so solid ends up on the chain's
    // right, whichever way they were drawn in Tiled.
    const char *square = "\"polygon\":[{\"x\":0,\"y\":0},{\"x\":64,\"y\":0},"
                         "{\"x\":64,\"y\":64},{\"x\":0,\"y\":64}]";
    const char *kinds[] = {"rock", "hollow"};
    for (int k = 0; k < 2; k++) {
        char objects[1024];
        snprintf(objects, sizeof objects, BASIC FLOOR_LTR
                 "{\"id\":12,\"class\":\"%s\",\"x\":128,\"y\":128,%s},", kinds[k], square);
        CHECK(load(map, document(objects, ""), err));
        const veli_contour *c = &map->contours[1];
        float area = 0;
        for (int i = 0; i < c->count; i++) {
            b2Vec2 a = c->points[i], b = c->points[(i + 1) % c->count];
            area += a.x * b.y - b.x * a.y;
        }
        CHECK(c->closed && c->solid == VELI_SOLID_RIGHT);
        CHECK(k == 0 ? area < 0 : area > 0);
    }

    // Corner flags follow their points through reversal.
    CHECK(load(map, document(BASIC
        "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":320,\"y\":0},{\"x\":160,\"y\":-32},{\"x\":0,\"y\":0}],"
        "\"properties\":[{\"name\":\"corners\",\"type\":\"string\",\"value\":\"1\"},"
        "{\"name\":\"samples\",\"type\":\"int\",\"value\":4}]},", ""), err));
    CHECK(!map->contours[0].corner[0] && map->contours[0].corner[1] &&
          !map->contours[0].corner[2]);
    CHECK(map->contours[0].sampled_count == 9);
    free(map);
}

static void test_validation(void)
{
    veli_map *map = new_map();
    char err[256];
    const char *layers[] = {
        "\"type\":\"objectgroup\",\"offsetx\":1",
        "\"type\":\"objectgroup\",\"offsety\":-2",
        "\"type\":\"group\",\"layers\":[]",
        "\"type\":\"objectgroup\",\"offsetx\":0,\"offsety\":0"
    };
    for (int i = 0; i < 4; i++) {
        char text[8192];
        snprintf(text, sizeof text,
                 "{\"type\":\"map\",\"width\":20,\"height\":10,\"tilewidth\":32,"
                 "\"tileheight\":32,\"layers\":[{%s,\"objects\":[" BASIC FLOOR_LTR "{}]}]}",
                 layers[i]);
        bool ok = load(map, text, err);
        CHECK(ok == (i == 3));
        if (!ok) {
            CHECK(strstr(err, i == 2 ? "group" : "offset") != NULL);
        }
    }
    const char *bad[] = {
        // no spawn
        POINT(2, "turnaround", 288, 256) FLOOR_LTR,
        // A 2 cm span is valid before sampling but too short for 64 subdivisions.
        BASIC "{\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":["
        "{\"x\":0,\"y\":0},{\"x\":32,\"y\":0},{\"x\":32.64,\"y\":0},{\"x\":320,\"y\":0}],"
        "\"properties\":[{\"name\":\"samples\",\"type\":\"int\",\"value\":64}]},",
        BASIC FLOOR_LTR POINT(3, "fuel_station", 352, 288),
        // no floor
        BASIC,
        // turnaround left of spawn
        POINT(1, "spawn", 288, 256) POINT(2, "turnaround", 96, 256) FLOOR_LTR,
        // spawn outside the course
        POINT(1, "spawn", 900, 256) POINT(2, "turnaround", 288, 256) FLOOR_LTR,
        // duplicate spawn
        BASIC POINT(3, "spawn", 100, 256) FLOOR_LTR,
        // unknown class
        BASIC FLOOR_LTR "{\"id\":9,\"class\":\"lava\",\"x\":0,\"y\":0},",
        // rotated object
        BASIC "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"rotation\":10,"
        "\"polyline\":[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},",
        // floor drawn as a polygon
        BASIC "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polygon\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0},{\"x\":0,\"y\":10}]},",
        // points closer than 1 cm
        BASIC "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":0.1,\"y\":0},{\"x\":320,\"y\":0}]},",
        // Collinear vertices enclose no area.
        BASIC FLOOR_LTR "{\"id\":10,\"class\":\"rock\",\"x\":0,\"y\":100,\"polygon\":"
        "[{\"x\":0,\"y\":0},{\"x\":64,\"y\":32},{\"x\":128,\"y\":64}]},",
        // self-crossing rock
        BASIC FLOOR_LTR "{\"id\":10,\"class\":\"rock\",\"x\":0,\"y\":100,\"polygon\":"
        "[{\"x\":0,\"y\":0},{\"x\":64,\"y\":64},{\"x\":64,\"y\":0},{\"x\":0,\"y\":64}]},",
        // corner index out of range
        BASIC "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}],\"properties\":"
        "[{\"name\":\"corners\",\"type\":\"string\",\"value\":\"2\"}]},",
        // samples out of range
        BASIC "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}],\"properties\":"
        "[{\"name\":\"samples\",\"type\":\"int\",\"value\":65}]},",
        // point object that isn't a point
        "{\"id\":1,\"class\":\"spawn\",\"x\":96,\"y\":256}," POINT(2, "turnaround", 288, 256) FLOOR_LTR,
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        err[0] = 0;
        CHECK(!load(map, document(bad[i], ""), err));
        CHECK(strstr(err, path) != NULL);
        if (err[0] == 0 || !strstr(err, path)) {
            fprintf(stderr, "case %zu\n", i);
        }
    }

    // Too many contours.
    char *many = malloc(8192);
    many[0] = 0;
    strcat(many, BASIC);
    for (int i = 0; i < 17; i++) {
        strcat(many, "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
                     "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},");
    }
    CHECK(!load(map, document(many, ""), err));
    free(many);

    CHECK(!load(map, document(BASIC FLOOR_LTR,
        "{\"name\":\"pixels_per_metre\",\"type\":\"float\",\"value\":0}"), err));
    CHECK(!load(map, document(BASIC FLOOR_LTR,
        "{\"name\":\"tank_seconds\",\"value\":0}"), err));
    CHECK(!load(map, document(BASIC FLOOR_LTR,
        "{\"name\":\"tank_seconds\",\"value\":\"12\"}"), err));
    char infinite[8192];
    snprintf(infinite, sizeof infinite, "%s", document(BASIC FLOOR_LTR, ""));
    char *flag = strstr(infinite, "\"infinite\":false");
    memcpy(flag + 11, "true ", 5);
    CHECK(!load(map, infinite, err));

    // A failed load leaves the previous map intact.
    CHECK(load(map, document(BASIC FLOOR_LTR, ""), err));
    float spawn_x = map->spawn.x;
    CHECK(!load(map, document(BASIC, ""), err));
    CHECK(map->spawn.x == spawn_x && map->contour_count == 1);
    free(map);
}

static void test_bike_rides_loaded_map(void)
{
    veli_map *map = new_map();
    char err[256];
    // A closed hollow with a floor: the bike should settle on the floor
    // that sits 1 m above the bottom edge, proving Y is flipped.
    CHECK(load(map, document(BASIC
        "{\"id\":10,\"class\":\"floor\",\"x\":0,\"y\":288,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},"
        "{\"id\":11,\"class\":\"ceiling\",\"x\":0,\"y\":64,\"polyline\":"
        "[{\"x\":0,\"y\":0},{\"x\":320,\"y\":0}]},", ""), err));
    veli_params params;
    veli_params_defaults(&params);
    veli_sim sim;
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    CHECK(sim.params.tank_seconds == params.tank_seconds);
    veli_input in = {0};
    for (int i = 0; i < 4 * (int)params.physics_hz; i++) {
        veli_sim_step(&sim, &in);
    }
    float y = b2Body_GetPosition(sim.chassis).y;
    CHECK(y > 1.0f + 0.3f && y < 1.0f + 0.9f);
    CHECK(sim.health == VELI_MAX_HEALTH);
    veli_sim_destroy(&sim);
    free(map);
}

static void run_for(veli_sim *sim, float seconds, veli_input in)
{
    int steps = (int)(seconds * sim->params.physics_hz);
    for (int i = 0; i < steps; i++) {
        veli_sim_step(sim, &in);
    }
}

static void test_cave_map(const char *map_path)
{
    veli_map *map = new_map();
    char err[256];
    CHECK(veli_map_load(map, map_path, err, sizeof err));
    CHECK(map->contour_count == 7 && map->stations.count == 2);
    CHECK(map->spawn.x < map->jump_spawn.x && map->jump_spawn.x < map->turnaround_x);
    veli_params params;
    veli_params_defaults(&params);
    veli_sim sim;

    // The map overrides only this run. One second at full throttle uses 1/12.
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    CHECK(sim.params.tank_seconds == 12 && params.tank_seconds == 29);
    run_for(&sim, 1, (veli_input){.throttle = 1});
    CHECK(fabs(sim.fuel - 11.0 / 12) < 1e-6);
    veli_sim_destroy(&sim);

    // Refuel on the tunnel floor.
    CHECK(veli_sim_init_map(&sim, &params, map, (b2Vec2){81, 9}, 0));
    sim.fuel = 0;
    run_for(&sim, 5, (veli_input){.brake = 1});
    CHECK(sim.refueling && sim.fuel == 1);
    veli_sim_destroy(&sim);

    // Spawn on the upper road and stay put.
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    run_for(&sim, 3, (veli_input){0});
    b2Vec2 pos = b2Body_GetPosition(sim.chassis);
    CHECK(fabsf(pos.x - map->spawn.x) < 1.0f && pos.y > 20 && pos.y < 21.5f);
    veli_sim_destroy(&sim);

    // The slab is safe to ride on, but its underside is the tunnel roof.
    CHECK(veli_sim_init_map(&sim, &params, map, map->jump_spawn, 0));
    run_for(&sim, 2, (veli_input){0});
    CHECK(b2Body_GetPosition(sim.chassis).y > 20);
    CHECK(sim.health == VELI_MAX_HEALTH);
    veli_sim_destroy(&sim);

    // At x = 80 the slab underside is at 10.6 m. Only the helmet reaches it.
    CHECK(veli_sim_init_map(&sim, &params, map, (b2Vec2){80, 9.4f}, 0));
    b2Body_SetLinearVelocity(sim.chassis, (b2Vec2){0, 4});
    run_for(&sim, 0.25f, (veli_input){0});
    CHECK(sim.health == VELI_MAX_HEALTH - VELI_DAMAGE);
    veli_sim_destroy(&sim);

    // Tap the throttle for 1/8 second each second to take the lower route.
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    for (int i = 0; i < 16; i++) {
        run_for(&sim, 0.125f, (veli_input){.throttle = 1});
        run_for(&sim, 0.875f, (veli_input){0});
        if (i == 11) {
            CHECK(b2Body_GetPosition(sim.chassis).y < 10);
        }
    }
    pos = b2Body_GetPosition(sim.chassis);
    CHECK(pos.x > 120 && pos.y < 10);
    CHECK(sim.health == VELI_MAX_HEALTH);
    CHECK(sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);

    // Brake briefly between jumps, then coast under the low ceiling.
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    for (int i = 0; i < 8 * (int)params.physics_hz; i++) {
        float x = b2Body_GetPosition(sim.chassis).x;
        bool brake = i >= 5 * params.physics_hz && i < 5.125f * params.physics_hz;
        veli_input in = {.throttle = !brake && (x < 65 || (x > 77 && x < 90)),
                         .brake = brake};
        veli_sim_step(&sim, &in);
        if (x >= 45 && x < 114) {
            CHECK(b2Body_GetPosition(sim.chassis).y > 16);
        }
    }
    CHECK(b2Body_GetPosition(sim.chassis).x > 114);
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);

    // A short jump hits the vertical face at x = 96 several times in
    // quick succession. It should cost one hit before the bike falls.
    CHECK(veli_sim_init_map(&sim, &params, map, map->jump_spawn, 0));
    run_for(&sim, 1.5f, (veli_input){.throttle = 1});
    run_for(&sim, 2, (veli_input){0});
    pos = b2Body_GetPosition(sim.chassis);
    CHECK(pos.x > 93 && pos.x < 96 && pos.y > 10);
    CHECK(sim.health == VELI_MAX_HEALTH - VELI_DAMAGE);
    CHECK(sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);

    // J starts on the first slab with a short run-up to the second gap.
    CHECK(veli_sim_init_map(&sim, &params, map, map->jump_spawn, 0));
    run_for(&sim, 12, (veli_input){.throttle = 1});
    pos = b2Body_GetPosition(sim.chassis);
    CHECK(pos.x > 112 && pos.y < 10);
    veli_sim_destroy(&sim);
    free(map);
}

int main(int argc, char **argv)
{
    test_conversion();
    test_parallax_layers();
    test_orientation();
    test_validation();
    test_bike_rides_loaded_map();
    if (argc > 1) {
        test_cave_map(argv[1]);
    }
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("tiled: all checks passed");
    return 0;
}
