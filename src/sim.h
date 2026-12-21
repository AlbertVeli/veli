// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_SIM_H
#define VELI_SIM_H

#include <stdbool.h>

#include "box2d/box2d.h"

#include "game.h"
#include "params.h"
#include "terrain.h"

// The simulation knows nothing about SDL, so it can run headless in tests.
typedef struct veli_input {
    float throttle; // 0..1
    float brake;    // 0..1
    float lean;     // -1..1, positive pitches the nose up
} veli_input;

enum { VELI_MAX_LIVES = 3, VELI_MAX_HEALTH = 100, VELI_DAMAGE = 25, VELI_FLIP_BONUS = 500 };

#define VELI_PUMP_RADIUS 3.5f
#define VELI_PUMP_HEIGHT_TOLERANCE 1.5f
// Distance beyond the terrain extents before the bike counts as lost.
#define VELI_BOUNDS_MARGIN 20.0f

typedef struct veli_checkpoint {
    b2Transform chassis;
    b2Vec2 rear, front;
} veli_checkpoint;

typedef struct veli_sim {
    veli_game game;
    veli_checkpoint checkpoint;
    veli_stations stations;
    double fuel; // fraction of a tank
    bool refueling;
    int lives;
    int health;
    float min_x, max_x;
    // Falling outside this box costs a life and restores the checkpoint.
    float bounds_min_x, bounds_max_x, bounds_min_y;
    bool flips_blocked; // A crash ends stunt scoring until a safe landing.
    float air_rotation;
    unsigned int flips;
    unsigned long last_flip_step;
    bool touching_roof;
    unsigned long last_wall_hit_step;
    b2ShapeId helmet;
    veli_params params;
    b2WorldId world;
    b2BodyId ground;
    b2BodyId chassis;
    b2BodyId wheel_rear;
    b2BodyId wheel_front;
    b2JointId joint_rear;
    b2JointId joint_front;
    int direction; // +1 right, -1 left, independent of chassis rotation
    unsigned int inverted_steps;
    bool inverted_damaged; // This inverted crash has already cost HP.
    double accumulator;
    unsigned long steps;
} veli_sim;

#define VELI_ROOF_CATEGORY 2u
#define VELI_UNDERSIDE_CATEGORY 4u

// Terrain is an open polyline, left to right. spawn_angle is in radians.
bool veli_sim_init(veli_sim *sim, const veli_params *params,
                   const b2Vec2 *terrain, int terrain_count, b2Vec2 spawn,
                   float spawn_angle);
// Builds collision for every contour of the map from its sampled points.
// Contours marked roof cost health on contact.
bool veli_sim_init_map(veli_sim *sim, const veli_params *params,
                       const veli_map *map, b2Vec2 spawn, float spawn_angle);
void veli_sim_destroy(veli_sim *sim);

void veli_sim_add_roof(veli_sim *sim, b2Segment roof);
b2Circle veli_helmet(const veli_sim *sim, float lean);

// Swap the wheel roles without changing position or momentum.
void veli_sim_switch_direction(veli_sim *sim);

unsigned int veli_sim_score(const veli_sim *sim);

// One fixed physics step.
void veli_sim_step(veli_sim *sim, const veli_input *input);

// Feeds elapsed real time, runs as many fixed steps as fit and returns the
// number run.
int veli_sim_advance(veli_sim *sim, double dt, const veli_input *input);

// True when the wheels and chassis are all clear of the ground.
bool veli_sim_is_airborne(const veli_sim *sim);

// Upward force as a fraction of weight: 0 within +-90 degrees of upright,
// rising to strength at 180 degrees. Strength is clamped to [0, 1].
float veli_glide_lift_factor(b2Rot chassis_rotation, float strength);

#endif
