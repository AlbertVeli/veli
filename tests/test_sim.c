// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bike.h"
#include "game.h"
#include "sim.h"
#include "terrain.h"

static veli_map demo;

static int failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,  \
                    #cond);                                                   \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static const float pi = 3.14159265f;

static void run(veli_sim *sim, float seconds, veli_input in)
{
    int steps = (int)(seconds * sim->params.physics_hz);
    for (int i = 0; i < steps; i++) {
        veli_sim_step(sim, &in);
    }
}

static const b2Vec2 *demo_ground(int *count)
{
    return veli_map_points(&demo, 0, count);
}

static b2Segment demo_roof(void)
{
    int n;
    const b2Vec2 *p = veli_map_points(&demo, 1, &n);
    return (b2Segment){p[0], p[1]};
}

static void make_sim(veli_sim *sim, const veli_params *params, b2Vec2 spawn,
                     float angle)
{
    int n;
    const b2Vec2 *ground = demo_ground(&n);
    CHECK(veli_sim_init(sim, params, ground, n, spawn, angle));
}

static void test_demo_contours(void)
{
    CHECK(demo.contour_count == 2);
    int n;
    const b2Vec2 *ground = demo_ground(&n);
    CHECK(n == demo.contours[0].count && n >= 2);
    CHECK(ground[0].x < ground[n - 1].x);
    CHECK(demo.contours[0].solid == VELI_SOLID_RIGHT);
    CHECK(demo.contours[1].solid == VELI_SOLID_LEFT);

    // Sampling a smoothed closed contour adds points and keeps the others.
    veli_map map = demo;
    veli_contour *rock = &map.contours[map.contour_count++];
    *rock = (veli_contour){.count = 4, .closed = true, .samples = 5};
    rock->points[0] = (b2Vec2){0, 0};
    rock->points[1] = (b2Vec2){4, 0};
    rock->points[2] = (b2Vec2){4, 4};
    rock->points[3] = (b2Vec2){0, 4};
    CHECK(veli_map_sample(&map));
    int rock_n;
    veli_map_points(&map, 2, &rock_n);
    CHECK(rock_n == 20);
    veli_map_points(&map, 0, &n);
    CHECK(n == demo.contours[0].count);
    rock->count = 2;
    CHECK(!veli_map_sample(&map));
}

static void test_params(void)
{
    veli_params p;
    veli_params_defaults(&p);
    CHECK(p.physics_hz == 120.0f);
    CHECK(veli_params_set(&p, "gravity", "3.5") && p.gravity == 3.5f);
    CHECK(!veli_params_set(&p, "no_such_key", "1"));
    CHECK(!veli_params_set(&p, "gravity", "abc"));
    CHECK(!veli_params_set(&p, "gravity", "nan"));
    char err[128];
    CHECK(!veli_params_load(&p, "/nonexistent/veli.conf", err, sizeof err));
}

static void test_invalid_params(void)
{
    veli_params p;
    veli_params_defaults(&p);
    CHECK(veli_params_valid(&p));
    CHECK(!veli_params_set(&p, "substeps", "2.5"));
    CHECK(!veli_params_set(&p, "wheel_radius", "-1"));
    CHECK(!veli_params_set(&p, "motor_speed", "1e30"));
    CHECK(!veli_params_set(&p, "physics_hz", "inf"));
    CHECK(!veli_params_set(&p, "glide_strength", "1.1"));
    CHECK(p.substeps == 4 && p.wheel_radius == 0.35f);

    // Direct callers bypass the text parser.
    veli_sim sim;
    p.gravity = NAN;
    int n;
    const b2Vec2 *ground = demo_ground(&n);
    CHECK(!veli_sim_init(&sim, &p, ground, n, demo.spawn, 0));
    p.gravity = 10;
    p.fork_lower = p.fork_upper + 1;
    CHECK(!veli_sim_init(&sim, &p, ground, n, demo.spawn, 0));
}

static void test_file_errors(void)
{
    const char *path = "veli-test-invalid.tmp";
    const char *inputs[] = {
        "gravity = 6\nsubsteps = 1.5\n",
        "gravity = 6\nshock_lower = 1\n",
        "{bad",
        "{\"version\":1,\"ground\":[[0,0],[10,0]]}",
        NULL // overlong comment
    };
    for (size_t i = 0; i < sizeof inputs / sizeof *inputs; i++) {
        FILE *file = fopen(path, "wx");
        CHECK(file != NULL);
        if (!file) {
            return;
        }
        if (inputs[i]) {
            fputs(inputs[i], file);
        } else {
            fprintf(file, "gravity = 6\n#%300s\n", "");
        }
        CHECK(fclose(file) == 0);
        char err[256];
        if (inputs[i] && inputs[i][0] == '{') {
            veli_map map = demo;
            CHECK(!veli_map_load(&map, path, err, sizeof err));
            CHECK(map.spawn.x == demo.spawn.x && map.contour_count == demo.contour_count);
        } else {
            veli_params p;
            veli_params_defaults(&p);
            CHECK(!veli_params_load(&p, path, err, sizeof err));
            CHECK(p.gravity == 10);
        }
        CHECK(remove(path) == 0);
    }
}

static void test_recovery_clearance(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 flat[] = {{-10, 0}, {10, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 0.3f}, pi));
    veli_sim_add_roof(&sim, (b2Segment){{-10, 1.2f}, {10, 1.2f}});
    run(&sim, 5, (veli_input){0});
    CHECK(b2Body_GetRotation(sim.chassis).c < 0);
    CHECK(sim.health == 75);
    veli_sim_destroy(&sim);

    b2Vec2 slope[] = {{-20, -14}, {20, 14}};
    p.ground_friction = 4;
    CHECK(veli_sim_init(&sim, &p, slope, 2, (b2Vec2){0, 0.3f}, pi + atanf(0.7f)));
    run(&sim, 3, (veli_input){.brake = 1});
    b2Vec2 pos = b2Body_GetPosition(sim.chassis);
    CHECK(b2Body_GetRotation(sim.chassis).c > 0.5f);
    CHECK(pos.y - 0.7f * pos.x > 0 && pos.y - 0.7f * pos.x < 1);
    veli_sim_destroy(&sim);
}

static void add_contour(veli_map *map, const b2Vec2 *pts, int n, bool closed,
                        veli_solid_side solid, bool roof, bool corners)
{
    veli_contour *c = &map->contours[map->contour_count++];
    *c = (veli_contour){.count = n, .closed = closed, .solid = solid,
                        .roof = roof, .samples = corners ? 4 : 1};
    for (int i = 0; i < n; i++) {
        c->points[i] = pts[i];
        c->corner[i] = corners;
    }
}

static void test_chain_geometry(void)
{
    b2Vec2 short_edge[] = {{0, 0}, {0.005f, 0}};
    b2Vec2 cross[] = {{0, 0}, {2, 2}, {0, 2}, {2, 0}};
    b2Vec2 reverse[] = {{0, 0}, {2, 0}, {1, 0}};
    b2Vec2 overlap[] = {{0, 0}, {3, 0}, {3, 1}, {1, 1}, {1, 0}, {2, 0}};
    b2Vec2 seam[] = {{0, 0}, {2, 0}, {1, 1}, {0, 0.004f}};
    CHECK(!veli_chain_valid(short_edge, 2, false));
    CHECK(!veli_chain_valid(cross, 4, false));
    CHECK(!veli_chain_valid(reverse, 3, false));
    CHECK(!veli_chain_valid(overlap, 6, false));
    CHECK(veli_chain_valid(seam, 4, false));
    CHECK(!veli_chain_valid(seam, 4, true));
    seam[3].y = 1;
    CHECK(veli_chain_valid(seam, 4, true));
}

static void test_long_roof(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_map map = {.spawn = {2, 5}, .turnaround_x = 95};
    b2Vec2 floor[] = {{0, 0}, {100, 0}};
    b2Vec2 roof[6];
    for (int i = 0; i < 6; i++) {
        roof[i] = (b2Vec2){20.0f * i, 1.2f};
    }
    add_contour(&map, floor, 2, false, VELI_SOLID_RIGHT, false, false);
    add_contour(&map, roof, 6, false, VELI_SOLID_LEFT, true, false);
    map.contours[1].samples = 64;
    CHECK(veli_map_sample(&map));
    CHECK(map.contours[1].sampled_count == 321);
    for (int x = 10; x <= 90; x += 80) {
        veli_sim sim;
        // Upside down so the wheels, not the helmet, hit the ceiling.
        CHECK(veli_sim_init_map(&sim, &p, &map, (b2Vec2){(float)x, 0.3f}, pi));
        CHECK(sim.game.start_x == map.spawn.x);
        CHECK(sim.game.turnaround_x == map.turnaround_x);
        run(&sim, 5, (veli_input){0});
        CHECK(sim.health == 75);
        veli_sim_destroy(&sim);
    }
}

static void test_map_collisions(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_map *map = calloc(1, sizeof *map);
    CHECK(map != NULL);
    if (!map) {
        return;
    }
    b2Vec2 floor[] = {{-20, 0}, {20, 0}};
    b2Vec2 low[] = {{-20, 1.2f}, {20, 1.2f}};
    add_contour(map, floor, 2, false, VELI_SOLID_RIGHT, false, false);
    add_contour(map, low, 2, false, VELI_SOLID_LEFT, true, false);
    CHECK(veli_map_sample(map));

    // A roof contour hurts and is solid from below.
    veli_sim sim;
    CHECK(veli_sim_init_map(&sim, &p, map, (b2Vec2){0, 0.3f}, pi));
    run(&sim, 5, (veli_input){0});
    CHECK(b2Body_GetRotation(sim.chassis).c < 0);
    CHECK(sim.health == 75);
    veli_sim_destroy(&sim);

    // Seen from above, the same ceiling is open and the floor still holds.
    CHECK(veli_sim_init_map(&sim, &p, map, (b2Vec2){0, 4}, 0));
    run(&sim, 4, (veli_input){0});
    CHECK(b2Body_GetPosition(sim.chassis).y < 1.0f);
    CHECK(b2Body_GetPosition(sim.chassis).y > 0.3f);
    veli_sim_destroy(&sim);

    // A closed clockwise contour with its solid side on the right is rock.
    map->contour_count = 1;
    b2Vec2 rock[] = {{0, 0}, {0, 2}, {4, 2}, {4, 0}};
    add_contour(map, rock, 4, true, VELI_SOLID_RIGHT, false, true);
    CHECK(veli_map_sample(map));
    CHECK(veli_sim_init_map(&sim, &p, map, (b2Vec2){2, 4}, 0));
    run(&sim, 4, (veli_input){0});
    CHECK(b2Body_GetPosition(sim.chassis).y > 2.3f);
    veli_sim_destroy(&sim);

    // Nudging the wall under light power is harmless.
    CHECK(veli_sim_init_map(&sim, &p, map, (b2Vec2){-2, 0.6f}, 0));
    run(&sim, 3, (veli_input){.throttle = 0.1f});
    CHECK(b2Body_GetPosition(sim.chassis).x > -1);
    CHECK(sim.health == VELI_MAX_HEALTH);
    veli_sim_destroy(&sim);

    CHECK(veli_sim_init_map(&sim, &p, map, (b2Vec2){-8, 0.6f}, 0));
    run(&sim, 8, (veli_input){.throttle = 1});
    CHECK(b2Body_GetPosition(sim.chassis).x < 0.0f);
    CHECK(b2Body_GetPosition(sim.chassis).x > -3.0f);
    CHECK(sim.health == VELI_MAX_HEALTH - VELI_DAMAGE);
    veli_sim_destroy(&sim);
    free(map);
}

static void test_speculative_contacts(void)
{
    veli_params p;
    veli_params_defaults(&p);
    p.gravity = 0;
    veli_sim sim;
    // Leave a 1 cm gap under both tyres and above the helmet.
    make_sim(&sim, &p, (b2Vec2){0, 0.61f}, 0);
    veli_sim_add_roof(&sim, (b2Segment){{-5, 1.68f}, {5, 1.68f}});
    run(&sim, 0.1f, (veli_input){0});
    CHECK(veli_sim_is_airborne(&sim));
    CHECK(sim.health == VELI_MAX_HEALTH);
    veli_sim_destroy(&sim);
}

static void test_glide_factor(void)
{
    CHECK(veli_glide_lift_factor(b2MakeRot(pi), -1) == 0);
    CHECK(veli_glide_lift_factor(b2MakeRot(pi), 2) == 1);
    const float s = 0.95f;
    CHECK(veli_glide_lift_factor(b2MakeRot(0.0f), s) == 0.0f);
    CHECK(veli_glide_lift_factor(b2MakeRot(0.5f * pi), s) < 1e-6f);
    CHECK(veli_glide_lift_factor(b2MakeRot(-0.5f * pi), s) < 1e-6f);
    CHECK(fabsf(veli_glide_lift_factor(b2MakeRot(pi), s) - s) < 1e-6f);
    for (float a = -pi; a <= pi; a += 0.05f) {
        float f = veli_glide_lift_factor(b2MakeRot(a), s);
        CHECK(f >= 0.0f && f <= s + 1e-6f);
    }
}

// Positive travel means the axle moved up relative to the chassis.
static float compression(const veli_sim *sim, b2BodyId wheel)
{
    b2Vec2 local = b2Body_GetLocalPoint(sim->chassis, b2Body_GetPosition(wheel));
    return local.y - sim->params.wheel_anchor_y;
}

static float peak_compression(veli_sim *sim, b2BodyId wheel, veli_input input)
{
    float peak = 0;
    for (int i = 0; i < 2 * sim->params.physics_hz; i++) {
        veli_sim_step(sim, &input);
        peak = fmaxf(peak, compression(sim, wheel));
    }
    return peak;
}

static void test_suspension(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_params previous = p;
    previous.fork_hertz = previous.shock_hertz = 9;
    previous.fork_damping = previous.shock_damping = 0.5f;
    previous.fork_lower = previous.shock_lower = -0.3f;
    previous.fork_upper = previous.shock_upper = 0.15f;

    float landing[2], squat[2], dive[2];
    b2Vec2 flat[] = {{-100, 0}, {200, 0}};
    for (int i = 0; i < 2; i++) {
        veli_sim sim;
        CHECK(veli_sim_init(&sim, i ? &p : &previous, flat, 2, (b2Vec2){0, 2.6f}, 0));
        landing[i] = peak_compression(&sim, sim.wheel_front, (veli_input){0});
        float rest = compression(&sim, sim.wheel_front);
        CHECK(fabsf(b2Body_GetLinearVelocity(sim.chassis).y) < 0.01f);
        CHECK(fabsf(rest - compression(&sim, sim.wheel_rear)) < 0.005f);
        CHECK(rest > 0 && rest < sim.params.fork_upper * 0.5f);
        squat[i] = peak_compression(&sim, sim.wheel_rear, (veli_input){.throttle = 1}) - rest;
        dive[i] = peak_compression(&sim, sim.wheel_front, (veli_input){.brake = 1}) - rest;
        veli_sim_destroy(&sim);
    }
    CHECK(landing[1] > landing[0] + 0.03f);
    CHECK(squat[1] > squat[0] + 0.01f);
    CHECK(dive[1] > dive[0] + 0.02f);
}

static void test_settles_on_ground(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0.0f, 1.0f}, 0.0f);
    run(&sim, 3.0f, (veli_input){0});
    b2Vec2 pos = b2Body_GetPosition(sim.chassis);
    b2Vec2 vel = b2Body_GetLinearVelocity(sim.chassis);
    CHECK(!veli_sim_is_airborne(&sim));
    CHECK(pos.y > 0.4f && pos.y < 1.0f);
    CHECK(fabsf(vel.x) < 0.1f && fabsf(vel.y) < 0.1f);
    CHECK(fabsf(b2Rot_GetAngle(b2Body_GetRotation(sim.chassis))) < 0.1f);
    // Starting after the bike has gone to sleep must still work.
    run(&sim, 2.0f, (veli_input){.throttle = 1.0f});
    CHECK(b2Body_GetPosition(sim.chassis).x > 5.0f);
    veli_sim_destroy(&sim);
}

static void test_throttle_and_brake(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0.0f, 1.0f}, 0.0f);
    run(&sim, 2.0f, (veli_input){.throttle = 1.0f});
    CHECK(b2Body_GetPosition(sim.chassis).x > 5.0f);
    float speed = b2Body_GetLinearVelocity(sim.chassis).x;
    CHECK(speed > 3.0f);
    run(&sim, 4.0f, (veli_input){.brake = 1.0f});
    CHECK(b2Body_GetPosition(sim.chassis).x < 29.0f); // stopped before the ramp
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x < 0.5f);
    veli_sim_destroy(&sim);
}

static void test_stopping_distance(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 flat[] = {{-10, 0}, {100, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    run(&sim, 1, (veli_input){0});
    run(&sim, 3.125f, (veli_input){.throttle = 1});
    float distance = b2Body_GetPosition(sim.chassis).x;
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x > 19);
    run(&sim, 3, (veli_input){.brake = 1});
    CHECK(fabsf(b2Body_GetLinearVelocity(sim.chassis).x) < 0.1f);
    CHECK(b2Body_GetPosition(sim.chassis).x - distance < distance);
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);
}

static void test_ground_lean(int direction, bool stoppie, float run_up)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 flat[] = {{-100, 0}, {100, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    if (direction < 0) {
        veli_sim_switch_direction(&sim);
    }
    run(&sim, 1, (veli_input){0});
    if (stoppie) {
        // Leaning forward at rest must not lift the rear wheel.
        run(&sim, 1, (veli_input){.brake = 1, .lean = -1});
        CHECK(b2Body_GetPosition(sim.wheel_rear).y < p.wheel_radius + 0.02f);
    }
    if (run_up > 0) {
        run(&sim, run_up, (veli_input){.throttle = 1});
        CHECK(direction * b2Body_GetLinearVelocity(sim.chassis).x > 8);
    }

    veli_input stunt = stoppie ? (veli_input){.brake = 1, .lean = -1}
                               : (veli_input){.throttle = 1, .lean = 1};
    b2BodyId lifted = stoppie ? sim.wheel_rear : sim.wheel_front;
    b2BodyId planted = stoppie ? sim.wheel_front : sim.wheel_rear;
    run(&sim, 0.75f, stunt);
    for (int i = 0; i < 3; i++) {
        run(&sim, 0.25f, stunt);
        CHECK(b2Body_GetPosition(lifted).y > p.wheel_radius + 0.2f);
        CHECK(fabsf(b2Body_GetPosition(planted).y - p.wheel_radius) < 0.02f);
        CHECK(direction * b2Body_GetLinearVelocity(sim.chassis).x > 1);
    }
    run(&sim, 1, (veli_input){0});
    CHECK(fabsf(b2Body_GetPosition(lifted).y - p.wheel_radius) < 0.02f);
    CHECK(fabsf(b2Body_GetPosition(planted).y - p.wheel_radius) < 0.02f);
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);
}

// A violent pitch-up while holding the wheelie must be caught, not flip the bike.
static void test_wheelie_catch(int direction)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 flat[] = {{-300, 0}, {300, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    if (direction < 0) {
        veli_sim_switch_direction(&sim);
    }
    run(&sim, 1, (veli_input){0});
    run(&sim, 2, (veli_input){.throttle = 1});
    veli_input stunt = {.throttle = 1, .lean = 1};
    run(&sim, 1, stunt);
    b2Body_SetAngularVelocity(sim.chassis, direction * 12.0f);
    for (int i = 0; i < 180; i++) {
        run(&sim, 1.0f / 60, stunt);
        CHECK(b2Body_GetRotation(sim.chassis).c > 0.3f);
    }
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    CHECK(sim.flips == 0);
    veli_sim_destroy(&sim);
}

// Holding a wheelie at speed over rough ground must never loop the bike.
static void test_wheelie_bumps(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 bumps[301];
    for (int i = 0; i <= 300; i++) {
        bumps[i] = (b2Vec2){-300.0f + 2 * i, i % 2 ? 0.1f : -0.1f};
    }
    CHECK(veli_sim_init(&sim, &p, bumps, 301, (b2Vec2){0, 1}, 0));
    run(&sim, 1, (veli_input){0});
    run(&sim, 3, (veli_input){.throttle = 1});
    veli_input stunt = {.throttle = 1, .lean = 1};
    for (int i = 0; i < 600; i++) {
        run(&sim, 1.0f / 60, stunt);
        CHECK(b2Body_GetRotation(sim.chassis).c > 0);
    }
    CHECK(sim.flips == 0 && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);
}

// Full throttle towards the end of the course stops short of it, upright.
static void test_edge_brake(int direction, bool wall)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    // The wall variant ends in a wall 50 m before the end of the terrain.
    b2Vec2 flat[] = {{-150, 0}, {150, 0}};
    b2Vec2 walled[] = {{-150, 0}, {100, 0}, {100, 20}, {150, 20}};
    CHECK(wall ? veli_sim_init(&sim, &p, walled, 4, (b2Vec2){0, 1}, 0)
               : veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    if (wall) {
        veli_game_set_evil_start(&sim.game, 10, 12);
    }
    if (direction < 0) {
        veli_sim_switch_direction(&sim);
    }
    float fastest = 0;
    for (int i = 0; i < 40 * 60; i++) {
        run(&sim, 1.0f / 60, (veli_input){.throttle = 1});
        fastest = fmaxf(fastest, direction * b2Body_GetLinearVelocity(sim.chassis).x);
        CHECK(b2Body_GetRotation(sim.chassis).c > 0.5f);
    }
    float x = direction * b2Body_GetPosition(sim.chassis).x;
    CHECK(fastest > 15);
    float end = wall ? 100 : 150;
    CHECK(x > end - 30 && x + p.chassis_half_width < end - 1);
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    if (!wall && direction > 0) {
        CHECK(sim.game.phase == VELI_RETURN_TRIP);
    }
    // Turning around and riding away is unaffected.
    veli_sim_switch_direction(&sim);
    run(&sim, 2, (veli_input){.throttle = 1});
    CHECK(direction * b2Body_GetLinearVelocity(sim.chassis).x < -3);
    veli_sim_destroy(&sim);
}

// Both markers sit inside the normal stopping gap.
static void test_edge_markers(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 flat[] = {{-20, 0}, {20, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    veli_game_reset(&sim.game, -18.5f, 18.5f);
    run(&sim, 10, (veli_input){.throttle = 1});
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    veli_sim_switch_direction(&sim);
    run(&sim, 12, (veli_input){.throttle = 1});
    CHECK(sim.game.phase == VELI_ESCAPED);
    CHECK(sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);
}

static void test_switch_direction(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0.0f, 1.0f}, 0.0f);
    run(&sim, 3.0f, (veli_input){0});
    veli_sim_switch_direction(&sim);
    run(&sim, 1.5f, (veli_input){.throttle = 1.0f});
    CHECK(b2Body_GetPosition(sim.chassis).x < -3.0f);
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x < -3.0f);
    run(&sim, 3.0f, (veli_input){.brake = 1.0f});
    CHECK(fabsf(b2Body_GetLinearVelocity(sim.chassis).x) < 0.5f);
    veli_sim_switch_direction(&sim);
    run(&sim, 1.5f, (veli_input){.throttle = 1.0f});
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x > 3.0f);
    veli_sim_destroy(&sim);
}

static void test_demo_jump(float start, float lip, float end, float min_airtime)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){start, 1.0f}, 0.0f);

    // Ignore the initial drop from spawn and brief contact loss on bumps.
    veli_sim_add_roof(&sim, demo_roof());
    int flight_steps = 0;
    bool landed = false;
    for (int i = 0; i < 15 * p.physics_hz; i++) {
        veli_sim_step(&sim, &(veli_input){.throttle = 1.0f});
        b2Vec2 pos = b2Body_GetPosition(sim.chassis);
        if (pos.x < lip) {
            continue;
        }
        if (pos.x > end) {
            break;
        }
        if (veli_sim_is_airborne(&sim)) {
            flight_steps++;
        } else if (flight_steps >= min_airtime * p.physics_hz) {
            landed = b2Body_GetRotation(sim.chassis).c > 0.0f;
            break;
        } else {
            flight_steps = 0;
        }
    }
    CHECK(sim.health == VELI_MAX_HEALTH);
    CHECK(landed);
    veli_sim_destroy(&sim);
}

static void test_air_control_and_glide(void)
{
    veli_params p;
    veli_params_defaults(&p);

    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0.0f, 60.0f}, 0.0f);
    run(&sim, 0.5f, (veli_input){.lean = 1.0f});
    CHECK(veli_sim_is_airborne(&sim));
    CHECK(b2Body_GetAngularVelocity(sim.chassis) > 0.1f);
    veli_sim_destroy(&sim);

    make_sim(&sim, &p, (b2Vec2){0.0f, 60.0f}, 0.0f);
    veli_sim_switch_direction(&sim);
    run(&sim, 0.5f, (veli_input){.lean = 1.0f});
    CHECK(b2Body_GetAngularVelocity(sim.chassis) < -0.1f);
    veli_sim_destroy(&sim);

    make_sim(&sim, &p, (b2Vec2){0, 60}, 0);
    b2BodyId rear = sim.wheel_rear;
    for (int i = 0; i < 20; i++) {
        run(&sim, 0.05f, (veli_input){.throttle = 1, .lean = 1});
        b2Vec2 velocity = b2Body_GetLinearVelocity(sim.chassis);
        veli_sim_switch_direction(&sim);
        CHECK(b2DistanceSquared(velocity, b2Body_GetLinearVelocity(sim.chassis)) == 0);
    }
    CHECK(veli_sim_is_airborne(&sim) && sim.direction == 1);
    CHECK(B2_ID_EQUALS(rear, sim.wheel_rear));
    veli_sim_destroy(&sim);

    // Upside down the bike must fall much slower than with glide disabled.
    float fall[2];
    for (int i = 0; i < 2; i++) {
        veli_params q = p;
        q.glide_strength = i ? 0.0f : 0.95f;
        make_sim(&sim, &q, (b2Vec2){0.0f, 60.0f}, pi);
        run(&sim, 1.0f, (veli_input){0});
        fall[i] = -b2Body_GetLinearVelocity(sim.chassis).y;
        veli_sim_destroy(&sim);
    }
    CHECK(fall[1] > 9.0f);
    CHECK(fall[0] > 0.0f && fall[0] < 0.2f * fall[1]);
}

static void test_inverted_landing(void)
{
    veli_params p;
    veli_params_defaults(&p);
    b2Vec2 flat[] = {{-50, 0}, {50, 0}};
    for (int direction = -1; direction <= 1; direction += 2) {
        veli_sim sim;
        CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){10, 0.45f}, pi));
        if (direction < 0) {
            veli_sim_switch_direction(&sim);
        }
        run(&sim, 1.2f, (veli_input){0});
        CHECK(!veli_sim_is_airborne(&sim));
        CHECK(b2Body_GetRotation(sim.chassis).c < 0);
        CHECK(sim.health == 75);
        run(&sim, 1.6f, (veli_input){0});
        CHECK(b2Body_GetRotation(sim.chassis).c < 0);
        CHECK(sim.health == 75);
        run(&sim, 1.0f, (veli_input){0});
        CHECK(sim.health == 75);
        CHECK(b2Body_GetRotation(sim.chassis).c > 0.95f);
        CHECK(fabsf(b2Body_GetPosition(sim.chassis).x - 10) < 0.1f);
        run(&sim, 1.0f, (veli_input){.throttle = 1});
        CHECK(direction * (b2Body_GetPosition(sim.chassis).x - 10) > 1);
        veli_sim_destroy(&sim);
    }
}

static void test_inverted_bounce(void)
{
    veli_params p;
    veli_params_defaults(&p);
    b2Vec2 flat[] = {{-50, 0}, {50, 0}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){10, 0.45f}, pi));
    run(&sim, 1.2f, (veli_input){0});
    CHECK(sim.health == 75 && sim.inverted_steps > 0);
    // A brief bounce loses contact but is still the same crash.
    for (int i = 0; i < 3; i++) {
        b2BodyId body = i == 0 ? sim.chassis : i == 1 ? sim.wheel_front : sim.wheel_rear;
        b2Body_SetTransform(body, b2Add(b2Body_GetPosition(body), (b2Vec2){0, 0.3f}),
                            b2Body_GetRotation(body));
    }
    veli_input none = {0};
    for (int i = 0; i < (int)p.physics_hz && !veli_sim_is_airborne(&sim); i++) {
        veli_sim_step(&sim, &none);
    }
    CHECK(veli_sim_is_airborne(&sim));
    CHECK(sim.inverted_steps == 0);
    // Recovery still needs two seconds of continuous contact.
    unsigned long start = sim.steps;
    while (b2Body_GetRotation(sim.chassis).c < 0.5f && sim.steps - start < 5 * p.physics_hz) {
        veli_sim_step(&sim, &none);
    }
    CHECK(b2Body_GetRotation(sim.chassis).c > 0.95f);
    CHECK(sim.steps - start >= 2.0f * p.physics_hz - p.physics_hz / 4);
    CHECK(sim.health == 75);
    // A genuinely new crash costs HP again.
    run(&sim, 1.0f, none);
    b2Vec2 c = b2Body_GetPosition(sim.chassis);
    for (int i = 0; i < 3; i++) {
        b2BodyId body = i == 0 ? sim.chassis : i == 1 ? sim.wheel_front : sim.wheel_rear;
        b2Vec2 d = b2Sub(b2Body_GetPosition(body), c);
        b2Body_SetAwake(body, true);
        b2Body_SetTransform(body, (b2Vec2){c.x - d.x, c.y - d.y + 0.2f},
                            b2MulRot(b2MakeRot(pi), b2Body_GetRotation(body)));
    }
    run(&sim, 2.0f, none);
    CHECK(sim.health == 50);
    veli_sim_destroy(&sim);
}

static void test_fuel(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, demo.spawn, 0);
    run(&sim, 2, (veli_input){.throttle = 0.5f});
    double remaining = sim.fuel;
    CHECK(fabs(remaining - (1.0 - 1.0 / p.tank_seconds)) < 1e-6);
    run(&sim, 2, (veli_input){0});
    run(&sim, 2, (veli_input){.throttle = 1, .brake = 1});
    CHECK(sim.fuel == remaining);
    sim.fuel = 0;
    veli_sim_step(&sim, &(veli_input){.throttle = 1});
    CHECK(!b2WheelJoint_IsMotorEnabled(sim.joint_rear));
    veli_sim_destroy(&sim);

    CHECK(demo.stations.count == 2);
    for (int i = 0; i < demo.stations.count; i++) {
        b2Vec2 pump = demo.stations.points[i];
        make_sim(&sim, &p, (b2Vec2){pump.x, pump.y + 1}, 0);
        sim.stations = demo.stations;
        sim.fuel = 0;
        run(&sim, 1, (veli_input){.brake = 1});
        CHECK(sim.refueling && sim.fuel > 0 && sim.fuel < 1);
        run(&sim, p.refuel_time, (veli_input){0});
        CHECK(sim.fuel == 1);
        veli_sim_step(&sim, &(veli_input){.throttle = 1});
        CHECK(!sim.refueling && sim.fuel < 1);
        veli_sim_destroy(&sim);
    }
}

// A pump on a slope refuels across its whole radius, but a plateau above it
// does not count.
static void test_pump_slope(void)
{
    veli_params p;
    veli_params_defaults(&p);
    const float slope = 0.466f; // about 25 degrees
    b2Vec2 hill[] = {{-50, -50 * slope}, {50, 50 * slope}};
    for (int edge = -1; edge <= 1; edge += 2) {
        veli_sim sim;
        float x = edge * (VELI_PUMP_RADIUS - 0.4f);
        CHECK(veli_sim_init(&sim, &p, hill, 2, (b2Vec2){x, x * slope + 1}, atanf(slope)));
        sim.stations.count = 1;
        sim.stations.points[0] = (b2Vec2){0, 0};
        sim.fuel = 0.2;
        run(&sim, 2, (veli_input){.brake = 1});
        CHECK(sim.refueling && sim.fuel > 0.2);
        veli_sim_destroy(&sim);
    }

    b2Vec2 step[] = {{-50, 0}, {-10, 0}, {-10, 6}, {50, 6}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, step, 4, (b2Vec2){0, 7}, 0));
    sim.stations.count = 1;
    sim.stations.points[0] = (b2Vec2){0, 0};
    sim.fuel = 0.2;
    run(&sim, 2, (veli_input){.brake = 1});
    CHECK(!sim.refueling && sim.fuel <= 0.2);
    veli_sim_destroy(&sim);
}

static void test_lives(void)
{
    veli_params p;
    veli_params_defaults(&p);
    for (int lives = VELI_MAX_LIVES; lives > 0; lives--) {
        veli_sim sim;
        make_sim(&sim, &p, (b2Vec2){0, 0.45f}, pi);
        CHECK(sim.lives == VELI_MAX_LIVES);
        sim.lives = lives;
        sim.health = VELI_DAMAGE;
        sim.bonus_points = VELI_FLIP_BONUS;
        run(&sim, 1.5f, (veli_input){0});
        CHECK(sim.lives == lives - 1);
        CHECK(sim.health == (lives > 1 ? VELI_MAX_HEALTH : 0));
        CHECK(veli_sim_score(&sim) >= VELI_FLIP_BONUS);
        unsigned long steps = sim.steps;
        run(&sim, 0.25f, (veli_input){0});
        CHECK((sim.steps == steps) == (lives == 1));
        veli_sim_destroy(&sim);
    }
}

static void test_out_of_bounds(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    b2Vec2 spawn = {0, 0.61f};
    make_sim(&sim, &p, spawn, 0);
    b2Body_SetTransform(sim.chassis, (b2Vec2){10, sim.bounds_min_y - 1}, b2Rot_identity);
    veli_sim_step(&sim, &(veli_input){0});
    CHECK(sim.lives == VELI_MAX_LIVES - 1);
    CHECK(sim.health == VELI_MAX_HEALTH);
    b2Vec2 pos = b2Body_GetPosition(sim.chassis);
    CHECK(fabsf(pos.x - spawn.x) < 0.1f && fabsf(pos.y - spawn.y) < 0.1f);

    sim.lives = 1;
    sim.bounds_max_x = spawn.x - 1;
    veli_sim_step(&sim, &(veli_input){0});
    CHECK(sim.lives == 0 && sim.health == 0);
    veli_sim_destroy(&sim);
}

static void test_game_phases(void)
{
    veli_game g;
    veli_game_reset(&g, 0, 100);
    veli_game_update(&g, 0, 5, 0.5f);
    CHECK(g.phase == VELI_EXPLORE && g.phase_age == 0.5f);
    veli_game_update(&g, 5, 100, 0.5f);
    CHECK(g.phase == VELI_RETURN_TRIP && g.phase_age == 0);
    veli_game_update(&g, 0, 0, 0.5f);
    veli_game_update(&g, -1, 1, 0.5f);
    CHECK(g.phase == VELI_RETURN_TRIP);
    veli_game_update(&g, 1, 0, 0.5f);
    CHECK(g.phase == VELI_ESCAPED);
}

static void test_tunnel_flow(void)
{
    veli_game g;
    veli_game_reset(&g, 0, 100);
    veli_game_set_evil_start(&g, 60, 12);
    CHECK(veli_game_rival_visible(&g) && g.rival_x == 102.5f && g.rival_speed == 0);
    CHECK(veli_game_countdown(&g) == 0);
    veli_game_update(&g, 50, 99, 0.1f);
    CHECK(g.phase == VELI_RETURN_TRIP && g.intro_age < 0);
    CHECK(veli_game_rival_visible(&g) && g.rival_x == 102.5f);
    veli_game_update(&g, 99, 100, 0.1f);
    for (int digit = 3; digit > 0; digit--) {
        CHECK(veli_game_countdown(&g) == digit);
        veli_game_update(&g, 100, 100, 0.75f);
        CHECK(veli_game_countdown(&g) == digit && g.rival_x == 102.5f);
        veli_game_update(&g, 100, 100, 0.25f);
    }
    CHECK(veli_game_countdown(&g) == 0);
    CHECK(g.phase == VELI_ESCAPED && !g.won);
    veli_game_update(&g, 1, 0, 0.1f);
    CHECK(g.won);
}

static veli_game racing_game(void)
{
    veli_game g;
    veli_game_reset(&g, 0, 100);
    veli_game_set_evil_start(&g, 60, 10);
    veli_game_update(&g, 50, 100, 0.1f);
    CHECK(veli_game_countdown(&g) == 3); // Both markers crossed in one step.
    veli_game_update(&g, 101, 101, VELI_RACE_INTRO_SECONDS);
    return g;
}

static void test_rival(void)
{
    // The rival speeds up from rest and never outruns his cruising speed.
    veli_game g = racing_game();
    CHECK(g.phase == VELI_ESCAPED && g.rival_x == 102.5f && g.rival_speed == 0);
    veli_game_update(&g, 101, 101, 1);
    CHECK(fabsf(g.rival_speed - VELI_RIVAL_ACCEL) < 1e-4f && g.rival_x < 102.5f);
    for (int i = 0; i < 2; i++) {
        veli_game_update(&g, 101, 101, 1);
    }
    CHECK(g.rival_speed == 10 && !g.lost && !g.won);

    // Parked player: the rival reaches the start and the race is lost, once.
    for (int i = 0; i < 20 && !g.lost; i++) {
        veli_game_update(&g, 101, 101, 1);
    }
    CHECK(g.lost && !g.won && g.rival_x <= 0);

    // Negative: a player who arrives first wins and the rival never takes it.
    g = racing_game();
    veli_game_update(&g, 1, -1, 0.1f);
    CHECK(g.won && !g.lost);
    for (int i = 0; i < 40; i++) {
        veli_game_update(&g, -1, -1, 1);
    }
    CHECK(g.won && !g.lost);

    // Both cross inside one step: the earlier crossing wins, a tie goes to the player.
    g = racing_game();
    g.rival_x = 0.5f;
    g.rival_speed = 10;
    veli_game_update(&g, 1, -3, 0.1f);
    CHECK(g.won && !g.lost);
    g = racing_game();
    g.rival_x = 0.5f;
    g.rival_speed = 10;
    veli_game_update(&g, 2, -1, 0.1f);
    CHECK(g.lost && !g.won);
    g = racing_game();
    g.rival_x = 0.5f;
    g.rival_speed = 10;
    veli_game_update(&g, 0.5f, -0.5f, 0.1f);
    CHECK(g.won && !g.lost);
}

static void test_rival_damage(float hz)
{
    veli_params p;
    veli_params_defaults(&p);
    p.physics_hz = hz;
    veli_sim sim;
    b2Vec2 flat[] = {{-50, 0}, {50, 0}};
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){10, 1}, 0));
    veli_input idle = {0};
    run(&sim, 1, idle);
    // Hold the ghost stationary to control contact duration exactly.
    sim.game = racing_game();
    sim.game.rival_cruise = 0;
    sim.game.rival_x = 10;
    sim.game.phase = VELI_RETURN_TRIP;
    sim.game.intro_age = 0;
    run(&sim, 3, idle);
    CHECK(sim.health == 100 && sim.game.phase == VELI_ESCAPED);
    run(&sim, 4, idle);
    CHECK(sim.health == 75 && sim.lives == VELI_MAX_LIVES);

    int clear_steps = (int)ceilf(hz * 0.1f);
    for (int repeat = 0; repeat < 2; repeat++) {
        sim.game.rival_x = 15;
        for (int i = 1; i < clear_steps; i++) {
            veli_sim_step(&sim, &idle);
        }
        sim.game.rival_x = 10;
        veli_sim_step(&sim, &idle);
        CHECK(sim.health == 75);
    }
    // Same x but a different passage is also separation.
    sim.rival_start_y = sim.rival_finish_y = 5;
    for (int i = 0; i < clear_steps; i++) {
        veli_sim_step(&sim, &idle);
    }
    sim.rival_start_y = sim.rival_finish_y = 0;
    veli_sim_step(&sim, &idle);
    CHECK(sim.health == 50);
    run(&sim, 1, idle);
    CHECK(sim.health == 50);
    sim.game.won = true;
    sim.rival_clear_steps_left = 0;
    run(&sim, 1, idle);
    CHECK(sim.health == 50);
    veli_sim_destroy(&sim);
}

static void drop_bike(veli_sim *sim)
{
    b2BodyId bodies[] = {sim->chassis, sim->wheel_front, sim->wheel_rear};
    for (int i = 0; i < 3; i++) {
        b2Vec2 pos = b2Body_GetPosition(bodies[i]);
        pos.y -= 50;
        b2Body_SetTransform(bodies[i], pos, b2Body_GetRotation(bodies[i]));
    }
}

static void test_checkpoint(void)
{
    veli_params p;
    veli_params_defaults(&p);
    b2Vec2 flat[] = {{-50, 0}, {50, 0}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){0, 1}, 0));
    veli_game_reset(&sim.game, 0, 3);
    run(&sim, 1.5f, (veli_input){.throttle = 1});
    run(&sim, 2, (veli_input){.brake = 1});
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    b2Vec2 safe = b2Body_GetPosition(sim.chassis);
    CHECK(safe.x > 3 && b2Distance(safe, sim.checkpoint.chassis.p) < 0.01f);
    double fuel = sim.fuel;
    unsigned score = veli_sim_score(&sim);
    veli_sim_switch_direction(&sim);
    drop_bike(&sim);
    veli_sim_advance(&sim, 1.0 / 30, &(veli_input){0});
    CHECK(sim.lives == VELI_MAX_LIVES - 1 && sim.health == VELI_MAX_HEALTH);
    CHECK(sim.direction == -1 && sim.fuel == fuel && veli_sim_score(&sim) == score);
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    CHECK(b2Distance(b2Body_GetPosition(sim.chassis), safe) < 0.05f);
    CHECK(b2Body_GetPosition(sim.wheel_front).x < safe.x);
    CHECK(b2Body_GetPosition(sim.wheel_rear).x > safe.x);
    run(&sim, 2.5f, (veli_input){.throttle = 1});
    CHECK(sim.game.phase == VELI_ESCAPED);
    veli_sim_destroy(&sim);
}

static void test_empty_finish(void)
{
    veli_params p;
    veli_params_defaults(&p);
    b2Vec2 flat[] = {{-50, 0}, {50, 0}};
    for (int empty = 0; empty < 2; empty++) {
        veli_sim sim;
        CHECK(veli_sim_init(&sim, &p, flat, 2, (b2Vec2){10, 1}, 0));
        veli_game_reset(&sim.game, 5, 30);
        veli_game_set_evil_start(&sim.game, 20, 12);
        sim.game.phase = VELI_ESCAPED;
        sim.fuel = empty ? 0 : 0.5;
        unsigned before = veli_sim_score(&sim);
        b2Body_SetLinearVelocity(sim.chassis, (b2Vec2){-8, 0});
        run(&sim, 2, (veli_input){0});
        CHECK(sim.game.won);
        CHECK(sim.bonus_count == (empty ? 1u : 0u));
        CHECK(!empty || sim.last_bonus == VELI_BONUS_EMPTY_TANK);
        CHECK((veli_sim_score(&sim) >= before + (empty ? VELI_EMPTY_FINISH_BONUS : 0)));
        veli_sim_destroy(&sim);
    }
}

static void test_slope_checkpoint(void)
{
    veli_params p;
    veli_params_defaults(&p);
    b2Vec2 hill[] = {{-10, -3}, {10, 3}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, hill, 2, (b2Vec2){0, 1}, 0));
    run(&sim, 2, (veli_input){.brake = 1});
    b2Transform safe = b2Body_GetTransform(sim.chassis);
    CHECK(safe.q.s > 0.2f);
    drop_bike(&sim);
    veli_sim_step(&sim, &(veli_input){0});
    b2Transform restored = b2Body_GetTransform(sim.chassis);
    CHECK(fabsf(b2RelativeAngle(safe.q, restored.q)) < 0.01f);
    CHECK(b2Distance(safe.p, restored.p) < 0.05f);
    CHECK(b2LengthSquared(b2Body_GetLinearVelocity(sim.chassis)) == 0);
    run(&sim, 1, (veli_input){.brake = 1});
    CHECK(!veli_sim_is_airborne(&sim) && sim.lives == VELI_MAX_LIVES - 1);
    veli_sim_destroy(&sim);
}

static void test_respawn_at_finish(void)
{
    // Cross the turnaround while airborne, before any grounded checkpoint.
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0, 10}, 0);
    veli_game_reset(&sim.game, 0, 1);
    b2Vec2 velocity = {5, 0};
    b2Body_SetLinearVelocity(sim.chassis, velocity);
    b2Body_SetLinearVelocity(sim.wheel_front, velocity);
    b2Body_SetLinearVelocity(sim.wheel_rear, velocity);
    run(&sim, 0.5f, (veli_input){0});
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    drop_bike(&sim);
    veli_sim_step(&sim, &(veli_input){0});
    CHECK(b2Body_GetPosition(sim.chassis).x == 0);
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    veli_sim_advance(&sim, 1.0 / 30, &(veli_input){0});
    CHECK(sim.game.phase == VELI_RETURN_TRIP);
    veli_sim_destroy(&sim);
}

static void test_roof(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0, 5}, 0);
    veli_sim_add_roof(&sim, (b2Segment){{-10, 6.2f}, {10, 6.2f}});
    b2Body_SetLinearVelocity(sim.chassis, (b2Vec2){0, 4});
    run(&sim, 0.25f, (veli_input){0});
    CHECK(sim.health == 75);
    veli_sim_destroy(&sim);
}

static void test_wall_spin(float speed, bool severe)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    p.air_drag = 0; // Keep the prescribed speed until impact.
    b2Vec2 lane[] = {{-100, 0}, {0, 0}, {0, 100}};
    CHECK(veli_sim_init(&sim, &p, lane, 3, (b2Vec2){-0.9f - speed * 0.13f, 45}, 0));
    b2Vec2 velocity = {speed, 0};
    b2Body_SetLinearVelocity(sim.chassis, velocity);
    b2Body_SetLinearVelocity(sim.wheel_front, velocity);
    b2Body_SetLinearVelocity(sim.wheel_rear, velocity);
    run(&sim, 2.6f, (veli_input){0});
    CHECK(veli_sim_is_airborne(&sim));
    CHECK(sim.health < VELI_MAX_HEALTH);
    CHECK(sim.flips_blocked == severe);
    if (severe) {
        CHECK(sim.flips == 0 && sim.air_rotation == 0);
    } else {
        CHECK(sim.flips > 0);
    }
    run(&sim, 10, (veli_input){0});
    CHECK(!sim.flips_blocked);
    veli_sim_destroy(&sim);
}

static void test_score(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){100, 1}, 0);
    CHECK(veli_sim_score(&sim) == 0);
    run(&sim, 1.5f, (veli_input){.throttle = 1});
    unsigned int score = veli_sim_score(&sim);
    CHECK(score > 0);
    CHECK(score == (unsigned int)((sim.max_x - sim.min_x) * 10));
    veli_sim_switch_direction(&sim);
    CHECK(veli_sim_score(&sim) == score);
    veli_sim_destroy(&sim);

    for (int sign = -1; sign <= 1; sign += 2) {
        make_sim(&sim, &p, (b2Vec2){0, 200}, 0);
        CHECK(veli_sim_score(&sim) == 0);
        veli_input lean = {.lean = sign};
        run(&sim, 0.5f, lean);
        CHECK(veli_sim_score(&sim) < 500);
        run(&sim, 4, lean);
        CHECK(sim.flips >= 2);
        CHECK(veli_sim_score(&sim) >= 1000);
        veli_sim_destroy(&sim);
    }
}

static void test_determinism(void)
{
    veli_params p;
    veli_params_defaults(&p);
    float x[2];
    for (int i = 0; i < 2; i++) {
        veli_sim sim;
        make_sim(&sim, &p, (b2Vec2){0.0f, 1.0f}, 0.0f);
        run(&sim, 2.0f, (veli_input){.throttle = 1.0f});
        x[i] = b2Body_GetPosition(sim.chassis).x;
        veli_sim_destroy(&sim);
    }
    CHECK(x[0] == x[1]);
}

static void test_fixed_timestep(void)
{
    veli_params p;
    veli_params_defaults(&p);
    veli_sim sim;
    make_sim(&sim, &p, (b2Vec2){0.0f, 1.0f}, 0.0f);
    veli_input none = {0};
    int steps = 0;
    for (int i = 0; i < 60; i++) {
        steps += veli_sim_advance(&sim, 1.0 / 60.0, &none);
    }
    CHECK(steps >= 119 && steps <= 120);
    CHECK(veli_sim_advance(&sim, 0.001, &none) == 0);
    CHECK(veli_sim_advance(&sim, INFINITY, &none) == 0);
    CHECK(veli_sim_advance(&sim, -1.0, &none) == 0);
    CHECK(veli_sim_advance(&sim, NAN, &none) == 0);
    veli_sim_destroy(&sim);
}

static float coast_test(veli_params p, float speed, bool airborne, float seconds)
{
    b2Vec2 lane[] = {{-500, 0}, {500, 0}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, lane, 2, (b2Vec2){0, airborne ? 40 : 0.6f}, 0));
    if (!airborne) {
        run(&sim, 1, (veli_input){0});
    }
    b2Vec2 velocity = {speed, 0};
    b2Body_SetLinearVelocity(sim.chassis, velocity);
    b2Body_SetLinearVelocity(sim.wheel_front, velocity);
    b2Body_SetLinearVelocity(sim.wheel_rear, velocity);
    b2Body_SetAngularVelocity(sim.wheel_front, -speed / p.wheel_radius);
    b2Body_SetAngularVelocity(sim.wheel_rear, -speed / p.wheel_radius);
    for (int i = 0; i < (int)(seconds * p.physics_hz); i++) {
        veli_sim_step(&sim, &(veli_input){0});
        CHECK(speed * b2Body_GetLinearVelocity(sim.chassis).x >= -0.001f);
    }
    CHECK(veli_sim_is_airborne(&sim) == airborne);
    CHECK(sim.fuel == 1.0);
    float result = b2Body_GetLinearVelocity(sim.chassis).x;
    veli_sim_destroy(&sim);
    return fabsf(result);
}

static float jump_range(veli_params p, int sign)
{
    b2Vec2 lane[] = {{-100, 0}, {100, 0}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &p, lane, 2, (b2Vec2){0, 1}, 0));
    b2Vec2 launch = {sign * 20, 6};
    b2Body_SetLinearVelocity(sim.chassis, launch);
    b2Body_SetLinearVelocity(sim.wheel_front, launch);
    b2Body_SetLinearVelocity(sim.wheel_rear, launch);
    for (int i = 0; i < 3 * p.physics_hz && veli_sim_is_airborne(&sim); i++) {
        veli_sim_step(&sim, &(veli_input){0});
    }
    CHECK(!veli_sim_is_airborne(&sim));
    float range = sign * b2Body_GetPosition(sim.chassis).x;
    veli_sim_destroy(&sim);
    return range;
}

static void test_coasting(void)
{
    veli_params defaults;
    veli_params_defaults(&defaults);
    veli_params baseline = defaults, drag = defaults, rolling = defaults;
    baseline.air_drag = rolling.air_drag = 0;
    baseline.rolling_resistance = drag.rolling_resistance = 0;

    for (int sign = -1; sign <= 1; sign += 2) {
        CHECK(fabsf(coast_test(baseline, sign * 10, false, 2) - 10) < 0.01f);
        CHECK(coast_test(drag, sign * 10, false, 2) < 9.9f);
        CHECK(coast_test(rolling, sign * 1, false, 18) < 0.01f);
        CHECK(fabsf(coast_test(rolling, sign * 10, true, 1) - 10) < 0.001f);
        CHECK(coast_test(drag, sign * 10, true, 1) < 9.95f);
        float range = jump_range(baseline, sign);
        CHECK(range > 24 && range < 26);
        CHECK(jump_range(drag, sign) < range);
        CHECK(fabsf(jump_range(rolling, sign) - range) < 0.01f);
    }

    float dt = 1 / drag.physics_hz;
    float slow = 10 - coast_test(drag, 10, true, dt);
    float fast = 20 - coast_test(drag, 20, true, dt);
    CHECK(slow > 0 && fabsf(fast / slow - 4) < 0.05f);

    b2Vec2 slope[] = {{-50, 10}, {50, -10}};
    veli_sim sim;
    CHECK(veli_sim_init(&sim, &defaults, slope, 2, (b2Vec2){0, 0.65f}, -atanf(0.2f)));
    run(&sim, 2, (veli_input){0});
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x > 2);
    CHECK(sim.fuel == 1.0);
    run(&sim, 1, (veli_input){.throttle = 1});
    CHECK(fabs(sim.fuel - (1 - 1.0 / defaults.tank_seconds)) < 1e-6);
    veli_sim_destroy(&sim);
}

// The built-in defaults and the default bike file must describe the same bike.
static void test_default_bike(const char *path)
{
    veli_params defaults, bike;
    veli_params_defaults(&defaults);
    veli_params_defaults(&bike);
    // Start from other values so every key in the file must be applied.
    bike.fork_hertz = bike.shock_hertz = 1;
    bike.fork_damping = bike.shock_damping = 1;
    bike.fork_lower = bike.shock_lower = -1;
    bike.fork_upper = bike.shock_upper = 1;
    bike.brake_torque_front = bike.brake_torque_rear = 1;
    bike.catch_angle = bike.catch_stiffness = bike.catch_damping = bike.catch_max_torque = 0;
    bike.motor_speed = bike.motor_torque = bike.tank_seconds = 1;
    char err[256];
    CHECK(veli_bike_load(&bike, path, err, sizeof err));
    CHECK(memcmp(&bike, &defaults, sizeof bike) == 0);

    // Bad files are rejected and leave the parameters unchanged.
    const char *bad[] = {
        "{bad",
        "[]",
        "{\"engine\": {\"speed\": \"fast\"}}",
        "{\"engine\": {\"horsepower\": 5}}",
        "{\"wings\": {}}",
        "{\"fork\": {\"lower\": 1, \"upper\": 0}}",
        "{\"brakes\": {\"front\": -1}}",
    };
    const char *tmp = "veli-test-bike.tmp";
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        FILE *f = fopen(tmp, "wb");
        CHECK(f != NULL);
        if (f) {
            fputs(bad[i], f);
            fclose(f);
        }
        veli_params p = defaults;
        CHECK(!veli_bike_load(&p, tmp, err, sizeof err));
        CHECK(memcmp(&p, &defaults, sizeof p) == 0);
    }
    remove(tmp);
    CHECK(!veli_bike_load(&bike, "no-such-bike.json", err, sizeof err));
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--bike") == 0) {
        test_default_bike(argv[2]);
        return failures ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--coasting") == 0) {
        test_coasting();
        return failures ? 1 : 0;
    }
    char err[256];
    if (!veli_map_load(&demo, argc > 1 ? argv[1] : "assets/maps/demo.tmj", err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        return 1;
    }
    test_demo_contours();
    test_params();
    test_invalid_params();
    test_file_errors();
    test_recovery_clearance();
    test_chain_geometry();
    test_long_roof();
    test_map_collisions();
    test_speculative_contacts();
    test_glide_factor();
    test_suspension();
    test_settles_on_ground();
    test_throttle_and_brake();
    test_stopping_distance();
    for (int direction = -1; direction <= 1; direction += 2) {
        test_ground_lean(direction, false, 0);
        test_ground_lean(direction, false, 1.5f);
        test_ground_lean(direction, true, 2.5f);
        test_wheelie_catch(direction);
        test_edge_brake(direction, false);
    }
    test_edge_brake(1, true);
    test_edge_markers();
    test_switch_direction();
    test_demo_jump(0, 34, 72, 0.5f);
    test_demo_jump(0, 178, 246, 2.0f);
    test_demo_jump(100, 178, 246, 2.0f);
    test_air_control_and_glide();
    test_inverted_landing();
    test_inverted_bounce();
    test_fuel();
    test_pump_slope();
    test_lives();
    test_out_of_bounds();
    test_game_phases();
    test_tunnel_flow();
    test_rival();
    test_rival_damage(60);
    test_rival_damage(120);
    test_wheelie_bumps();
    test_empty_finish();
    test_checkpoint();
    test_slope_checkpoint();
    test_respawn_at_finish();
    test_roof();
    test_wall_spin(11, false);
    test_wall_spin(12, true);
    test_wall_spin(24, true);
    test_score();
    test_determinism();
    test_fixed_timestep();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    puts("all checks passed");
    return 0;
}
