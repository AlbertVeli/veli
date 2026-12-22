// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_PARAMS_H
#define VELI_PARAMS_H

#include <stdbool.h>
#include <stddef.h>

// X(name, default, minimum, maximum, description). SI units, positive Y is up.
// Adding a line here adds a field, a default and a config file key.
#define VELI_PARAM_LIST(X)                                                             \
    X(gravity, 10.0f, 0, 1000, "gravity magnitude, m/s^2")                             \
    X(physics_hz, 120.0f, 1, 2000, "fixed physics steps per second")                   \
    X(substeps, 4.0f, 1, 64, "Box2D substeps per physics step")                        \
    X(chassis_half_width, 0.6f, 0.01, 10, "chassis half length, m")                    \
    X(chassis_half_height, 0.2f, 0.01, 10, "chassis half height, m")                   \
    X(chassis_density, 300.0f, 0.01, 10000, "chassis density, kg/m^2")                 \
    X(wheel_radius, 0.35f, 0.01, 10, "wheel radius, m")                                \
    X(wheel_density, 50.0f, 0.01, 10000, "wheel density, kg/m^2")                      \
    X(air_drag, 0.001f, 0, 1, "quadratic drag acceleration coefficient, 1/m")         \
    X(rolling_resistance, 0.008f, 0, 1, "tyre rolling resistance coefficient")         \
    X(wheel_friction, 1.0f, 0, 100, "tyre friction coefficient")                       \
    X(wheel_base_half, 0.55f, 0.01, 10, "wheel axle x offset from chassis centre, m")  \
    X(wheel_anchor_y, -0.25f, -10, 10, "suspension anchor y offset from chassis, m")   \
    X(fork_hertz, 5.5f, 0, 1000, "front fork spring frequency, Hz")                    \
    X(fork_damping, 0.7f, 0, 100, "front fork damping ratio")                          \
    X(fork_lower, -0.4f, -10, 10, "front fork extension limit, m")                     \
    X(fork_upper, 0.2f, -10, 10, "front fork compression limit, m")                    \
    X(shock_hertz, 5.5f, 0, 1000, "rear shock spring frequency, Hz")                   \
    X(shock_damping, 0.7f, 0, 100, "rear shock damping ratio")                         \
    X(shock_lower, -0.4f, -10, 10, "rear shock extension limit, m")                    \
    X(shock_upper, 0.2f, -10, 10, "rear shock compression limit, m")                   \
    X(tank_seconds, 29.0f, 0.01, 86400, "seconds of full throttle per tank")           \
    X(refuel_time, 3.0f, 0.01, 3600, "seconds to fill an empty tank")                  \
    X(motor_speed, 70.0f, 0, 10000, "rear wheel top angular speed, rad/s")             \
    X(motor_torque, 450.0f, 0, 100000, "rear wheel maximum motor torque, N*m")         \
    X(brake_torque_front, 450.0f, 0, 100000, "maximum front brake torque, N*m")        \
    X(brake_torque_rear, 450.0f, 0, 100000, "maximum rear brake torque, N*m")          \
    X(catch_angle, 1.0f, 0, 3.141593, "balance catch engagement angle, rad")           \
    X(catch_stiffness, 5200.0f, 0, 100000, "balance catch restoring torque, N*m/rad")  \
    X(catch_damping, 680.0f, 0, 100000, "balance catch damping, N*m*s/rad")            \
    X(catch_max_torque, 2700.0f, 0, 100000, "balance catch maximum torque, N*m")       \
    X(air_torque, 90.0f, 0, 100000, "chassis torque from lean input in the air, N*m")  \
    X(severe_impact_speed, 12.0f, 4.01, 1000, "flip cutoff for impacts, m/s")         \
    X(glide_strength, 0.95f, 0, 1, "fraction of gravity cancelled upside down")        \
    X(ground_friction, 0.9f, 0, 100, "terrain friction coefficient")

typedef struct veli_params {
#define X(name, def, low, high, desc) float name;
    VELI_PARAM_LIST(X)
#undef X
} veli_params;

void veli_params_defaults(veli_params *p);
bool veli_params_valid(const veli_params *p);

// Sets one parameter by name. Returns false for an unknown key or bad value.
bool veli_params_set(veli_params *p, const char *key, const char *value);

// Sets one parameter from a number, with the same checks.
bool veli_params_set_number(veli_params *p, const char *key, float value);

// Loads "key = value" lines; '#' starts a comment. On failure returns false
// and writes a message to err, leaving p unchanged.
bool veli_params_load(veli_params *p, const char *path, char *err,
                      size_t err_size);

#endif
