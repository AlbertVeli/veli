// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

// Rides across every phase line of each map with the real simulation, from
// the normal spawn and from the jump marker, in both the tunnel flow and the
// older line-trigger flow. Usage: test_phases <map.tmj>...

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "sim.h"
#include "terrain.h"

static int failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s (%s)\n", __FILE__,       \
                    __LINE__, #cond, label);                                  \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static const char *label = "";

// Place the bike on the ground at x, rolling at speed in its direction.
static void place(veli_sim *sim, float x, float speed)
{
    b2RayResult hit = b2World_CastRayClosest(sim->world, (b2Vec2){x, 80},
                                             (b2Vec2){0, -160}, b2DefaultQueryFilter());
    CHECK(hit.hit);
    b2Vec2 shift = {x - b2Body_GetPosition(sim->chassis).x,
                    hit.point.y + 1 - b2Body_GetPosition(sim->chassis).y};
    b2BodyId bodies[] = {sim->chassis, sim->wheel_front, sim->wheel_rear};
    for (int i = 0; i < 3; i++) {
        b2Body_SetTransform(bodies[i], b2Add(b2Body_GetPosition(bodies[i]), shift),
                            b2Body_GetRotation(bodies[i]));
        b2Body_SetLinearVelocity(bodies[i], (b2Vec2){speed * sim->direction, 0});
        b2Body_SetAngularVelocity(bodies[i], 0);
        b2Body_SetAwake(bodies[i], true);
    }
}

// Ride from the line's near side until stop() is true or time runs out.
static void ride(veli_sim *sim, float seconds, bool (*stop)(const veli_sim *))
{
    veli_input in = {.throttle = 0.5f};
    int steps = (int)(seconds * sim->params.physics_hz);
    for (int i = 0; i < steps && !stop(sim); i++) {
        veli_sim_step(sim, &in);
    }
}

// Roll with no input, so only momentum carries the bike over a line.
static void coast(veli_sim *sim, float seconds)
{
    veli_input in = {0};
    for (int i = 0; i < (int)(seconds * sim->params.physics_hz); i++) {
        veli_sim_step(sim, &in);
    }
}

static bool is_evil(const veli_sim *sim) { return sim->game.phase == VELI_RETURN_TRIP; }
static bool is_live(const veli_sim *sim) { return sim->game.phase == VELI_ESCAPED; }
static bool is_won(const veli_sim *sim) { return sim->game.won; }
static bool intro_started(const veli_sim *sim) { return sim->game.intro_age >= 0; }

static void run_case(const veli_params *params, const veli_map *source, b2Vec2 start,
                     bool tunnel, bool empty)
{
    veli_map *map = malloc(sizeof *map);
    *map = *source;
    map->has_evil_start = tunnel && source->has_evil_start;
    veli_sim sim;
    CHECK(veli_sim_init_map(&sim, params, map, start, 0));
    CHECK(sim.game.phase == VELI_EXPLORE);
    CHECK(sim.game.start_x == map->spawn.x && sim.game.turnaround_x == map->turnaround_x);

    // Negative checks first: nothing fires before its line is crossed forward.
    place(&sim, map->has_evil_start ? map->evil_start_x - 6 : map->turnaround_x - 6, 0);
    coast(&sim, 1);
    CHECK(sim.game.phase == VELI_EXPLORE && !intro_started(&sim));
    if (map->has_evil_start) {
        // Backwards over the entrance, and the far end before the entrance.
        veli_sim_switch_direction(&sim);
        place(&sim, map->evil_start_x + 4, 8);
        coast(&sim, 1.5f);
        CHECK(sim.game.phase == VELI_EXPLORE);
        veli_sim_switch_direction(&sim);
        place(&sim, map->turnaround_x - 6, 8);
        coast(&sim, 1.5f);
        CHECK(sim.game.phase == VELI_EXPLORE && !intro_started(&sim));
    }
    CHECK(!sim.game.won);

    // Outward: VELI becomes EVIL at the entrance, or at the turnaround without one.
    if (map->has_evil_start) {
        place(&sim, map->evil_start_x - 6, 8);
        ride(&sim, 5, is_evil);
        CHECK(is_evil(&sim) && !intro_started(&sim));
        CHECK(sim.game.turnaround_x > b2Body_GetPosition(sim.chassis).x);
        // Riding back over the start before the race begins wins nothing.
        veli_sim_switch_direction(&sim);
        place(&sim, map->spawn.x + 6, 8);
        coast(&sim, 2);
        CHECK(is_evil(&sim) && !sim.game.won);
        veli_sim_switch_direction(&sim);
        place(&sim, map->turnaround_x - 6, 8);
        ride(&sim, 5, intro_started);
        CHECK(is_evil(&sim) && intro_started(&sim));
        double fuel = sim.fuel;
        CHECK(b2Body_GetPosition(sim.chassis).x == map->turnaround_x);
        CHECK(sim.direction == -1);
        veli_sim_switch_direction(&sim);
        CHECK(sim.direction == -1);
        for (int count = 3; count > 0; count--) {
            CHECK(veli_game_countdown(&sim.game) == count);
            CHECK(veli_game_rival_visible(&sim.game));
            CHECK(b2Body_GetPosition(sim.chassis).x + VELI_RIVAL_START_GAP == sim.game.rival_x);
            CHECK(sim.fuel == fuel && is_evil(&sim));
            ride(&sim, 1, is_live);
        }
        CHECK(is_live(&sim) && !sim.game.won);
        CHECK(sim.direction == -1 && sim.fuel == fuel);
        CHECK(b2Body_GetPosition(sim.chassis).x + VELI_RIVAL_START_GAP == sim.game.rival_x);
        CHECK(veli_game_rival_visible(&sim.game));
        b2BodyId bodies[] = {sim.chassis, sim.wheel_front, sim.wheel_rear};
        for (int i = 0; i < 3; i++) {
            CHECK(b2LengthSquared(b2Body_GetLinearVelocity(bodies[i])) == 0);
            CHECK(b2Body_GetAngularVelocity(bodies[i]) == 0);
        }
    } else {
        place(&sim, map->turnaround_x - 6, 8);
        ride(&sim, 5, is_evil);
        CHECK(is_evil(&sim) && !sim.game.won);
    }

    // Return: crossing the original start wins in the tunnel flow, or
    // starts LIVE in the older flow.
    sim.fuel = empty ? 0 : 0.5;
    if (!map->has_evil_start) {
        veli_sim_switch_direction(&sim);
    }
    place(&sim, map->spawn.x + 6, 8);
    ride(&sim, 5, map->has_evil_start ? is_won : is_live);
    CHECK(map->has_evil_start ? sim.game.won && is_live(&sim)
                              : is_live(&sim) && !sim.game.won);
    CHECK(!veli_game_rival_visible(&sim.game));
    if (map->has_evil_start) {
        // One win only: the empty-tank bonus is paid once, and only when empty.
        CHECK(sim.bonus_count == (empty ? 1u : 0u));
        veli_sim_switch_direction(&sim);
        place(&sim, map->spawn.x - 4, 8);
        coast(&sim, 1);
        veli_sim_switch_direction(&sim);
        place(&sim, map->spawn.x + 6, 8);
        coast(&sim, 2);
        CHECK(sim.bonus_count == (empty ? 1u : 0u));
    }
    veli_sim_destroy(&sim);
    free(map);
}

// Approach at top speed with the throttle held, including during the stop.
static void test_finish_braking(const veli_params *params, const veli_map *map)
{
    veli_sim sim;
    CHECK(veli_sim_init_map(&sim, params, map, map->spawn, 0));
    sim.game.phase = VELI_ESCAPED;
    sim.game.intro_age = VELI_RACE_INTRO_SECONDS;
    veli_sim_switch_direction(&sim);
    place(&sim, map->spawn.x + 12, 24);
    b2Body_SetAngularVelocity(sim.wheel_front, 24 / params->wheel_radius);
    b2Body_SetAngularVelocity(sim.wheel_rear, 24 / params->wheel_radius);
    veli_input full = {.throttle = 1};
    for (int i = 0; i < params->physics_hz && !sim.game.won; i++) {
        veli_sim_step(&sim, &full);
        CHECK(!b2WheelJoint_IsMotorEnabled(sim.joint_front));
    }
    CHECK(sim.game.won);
    CHECK(b2Body_GetLinearVelocity(sim.chassis).x < -22);
    double fuel = sim.fuel;
    veli_sim_step(&sim, &full);
    CHECK(b2WheelJoint_IsMotorEnabled(sim.joint_front));
    float max_lift = 0;
    for (int i = 0; i < 6 * params->physics_hz; i++) {
        veli_sim_step(&sim, &full);
        float lift = b2Body_GetPosition(sim.wheel_rear).y - b2Body_GetPosition(sim.wheel_front).y;
        max_lift = fmaxf(max_lift, lift);
    }
    CHECK(max_lift < 0.1f);
    float clearance = b2Body_GetPosition(sim.chassis).x - (sim.bounds_min_x + VELI_BOUNDS_MARGIN);
    printf("%s: stopped %.2f m from the wall, rear lift %.3f m\n", label, clearance, max_lift);
    CHECK(clearance > 2 && clearance < 20);
    CHECK(fabsf(b2Body_GetLinearVelocity(sim.chassis).x) < 0.1f);
    CHECK(sim.fuel == fuel && sim.health == VELI_MAX_HEALTH && sim.lives == VELI_MAX_LIVES);
    veli_sim_destroy(&sim);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s map.tmj...\n", argv[0]);
        return 2;
    }
    veli_params params;
    veli_params_defaults(&params);
    for (int i = 1; i < argc; i++) {
        veli_map *map = calloc(1, sizeof *map);
        char err[256];
        if (!map || !veli_map_load(map, argv[i], err, sizeof err)) {
            fprintf(stderr, "%s: %s\n", argv[i], map ? err : "out of memory");
            return 1;
        }
        CHECK(map->has_evil_start && map->evil_start_x < map->turnaround_x);
        label = argv[i];
        test_finish_braking(&params, map);
        for (int jump = 0; jump < 2; jump++) {
            for (int tunnel = 0; tunnel < 2; tunnel++) {
                static char name[300];
                snprintf(name, sizeof name, "%s %s %s", argv[i], jump ? "jump" : "spawn",
                         tunnel ? "tunnel" : "lines");
                label = name;
                run_case(&params, map, jump ? map->jump_spawn : map->spawn, tunnel, jump);
            }
        }
        free(map);
    }
    printf("phase lines: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
