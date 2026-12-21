// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

// Rides out through the tunnel, wakes the race at its end, then returns
// to the start to win. Replays scripted rides over both routes of the test cave with the real
// map setup and default physics. Usage: test_route <map.tmj> upper|lower

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

typedef struct ride {
    bool upper;
    bool turned;
    bool refueled, stopping, in_stop;
    int stops;
    int hp, lives;
} ride;

static float forward_speed(const veli_sim *sim)
{
    return b2Body_GetLinearVelocity(sim->chassis).x * sim->direction;
}

static veli_input drive(ride *r, veli_sim *sim, const veli_map *map, unsigned long step)
{
    veli_input in = {0};
    float x = b2Body_GetPosition(sim->chassis).x;
    float v = forward_speed(sim);
    if (!r->turned) {
        if (r->upper) {
            bool brake = step >= 5 * 120 && step < 5.125f * 120;
            in.throttle = !brake && (x < 65 || (x > 77 && x < 90) || (x > 114 && v < (x > 225 ? 4 : 8)));
            in.brake = brake;
        } else {
            in.throttle = (step % 120) < 15 && x < 120;
            if (x >= 120) {
                in.throttle = v < (x > 225 ? 4 : 8);
            }
        }
        if (x > 225 && v > 4) {
            in.brake = 1;
        }
        if (sim->game.intro_age >= 0) {
            in.throttle = 0;
            in.brake = 1;
            if (fabsf(v) < 0.3f) {
                veli_sim_switch_direction(sim);
                r->turned = true;
            }
        }
        return in;
    }
    // Return: hold a cruising speed and stop once at the pump on the way.
    float pump = map->stations.points[1].x;
    float gap = x - pump;
    in.throttle = v < 12;
    if (!r->refueled && sim->fuel < 0.9 && gap < 25) {
        r->stopping = true;
    }
    if (r->stopping && !r->refueled) {
        in.throttle = 0;
        in.brake = (v > 4 + gap / 5) || gap < 2 ? 1.0f : 0.0f;
        if (gap < 14 && v < 3 && gap > 2) {
            in.throttle = 0.3f;
        }
        if (sim->refueling) {
            r->stops += r->stops == 0 || !r->in_stop;
            r->in_stop = true;
            if (sim->fuel > 0.999) {
                r->refueled = true;
            }
        }
    }
    return in;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s map.tmj upper|lower\n", argv[0]);
        return 2;
    }
    veli_map *map = calloc(1, sizeof *map);
    char err[256];
    if (!map || !veli_map_load(map, argv[1], err, sizeof err)) {
        fprintf(stderr, "%s\n", map ? err : "out of memory");
        return 1;
    }
    veli_params params;
    veli_params_defaults(&params);
    veli_sim sim;
    CHECK(veli_sim_init_map(&sim, &params, map, map->spawn, 0));
    ride r = {.upper = strcmp(argv[2], "upper") == 0};
    r.hp = sim.health;
    r.lives = sim.lives;
    int phases_seen = 1;
    int steps_taken = 0;
    bool high_at_100 = false, low_at_100 = false;
    unsigned long limit = (unsigned long)(120 * params.physics_hz);
    for (unsigned long i = 0; i < limit && !sim.game.won; i++) {
        b2Vec2 pos = b2Body_GetPosition(sim.chassis);
        veli_input in = drive(&r, &sim, map, i);
        veli_phase before = sim.game.phase;
        veli_sim_step(&sim, &in);
        steps_taken++;
        if (sim.game.phase != before) {
            phases_seen++;
            printf("t=%.2f x=%.1f phase %d -> %d fuel=%.0f%% lives=%d HP=%d\n",
                   i / params.physics_hz, pos.x, before, sim.game.phase,
                   100 * sim.fuel, sim.lives, sim.health);
        }
        if (pos.x >= 100 && pos.x < 100.5f && !r.turned) {
            high_at_100 = pos.y > 16;
            low_at_100 = pos.y < 12;
        }
        if (sim.health != r.hp) {
            printf("t=%.2f x=%.1f y=%.1f damage: HP %d -> %d, lives %d\n",
                   i / params.physics_hz, pos.x, pos.y, r.hp, sim.health, sim.lives);
            r.hp = sim.health;
        }
        if (sim.lives != r.lives) {
            r.lives = sim.lives;
        }
    }
    printf("%s route: %.1f s, phase %d, %d fuel stop(s), %d lives, HP %d, fuel %.0f%%\n",
           argv[2], steps_taken / params.physics_hz, sim.game.phase, r.stops, sim.lives,
           sim.health, 100 * sim.fuel);
    // Phase order is VELI -> EVIL -> LIVE; no exact time or fuel is required.
    CHECK(phases_seen == 3 && sim.game.phase == VELI_ESCAPED && sim.game.won);
    CHECK(r.stops == 1);
    CHECK(sim.lives == VELI_MAX_LIVES);
    CHECK(sim.fuel > 0);
    CHECK(r.upper ? high_at_100 : low_at_100);
    veli_sim_destroy(&sim);
    free(map);
    return failures ? 1 : 0;
}
