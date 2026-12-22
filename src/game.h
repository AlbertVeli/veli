// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_GAME_H
#define VELI_GAME_H

#include <stdbool.h>

// Competition state kept apart from SDL so it can be tested headless.
typedef enum { VELI_EXPLORE, VELI_RETURN_TRIP, VELI_ESCAPED } veli_phase;

enum { VELI_RACE_INTRO_SECONDS = 3 }; // One second per countdown digit
#define VELI_RIVAL_START_GAP 2.5f // metres to the right of the player
#define VELI_RIVAL_DEFAULT_SPEED 8.0f // m/s
#define VELI_RIVAL_ACCEL 6.0f          // m/s^2, from rest to cruising speed

typedef struct veli_game {
    veli_phase phase;
    float start_x, turnaround_x;
    float phase_age; // seconds since the phase began
    // Maps with an evil_start marker: EVIL begins there, the countdown starts at
    // the turnaround, LIVE after the intro, and the race is won at the start.
    bool has_evil_start;
    float evil_start_x;
    double intro_age; // negative until the turnaround is reached
    bool won;
    float won_age;
    // The Ghost Rider leaves the turnaround at LIVE and heads for the start.
    float rival_cruise, rival_speed, rival_x;
    bool lost;
} veli_game;

static inline bool veli_game_in_intro(const veli_game *game)
{
    return game->phase == VELI_RETURN_TRIP && game->intro_age >= 0;
}

static inline int veli_game_countdown(const veli_game *game)
{
    return veli_game_in_intro(game) ? VELI_RACE_INTRO_SECONDS - (int)game->intro_age : 0;
}

static inline bool veli_game_rival_visible(const veli_game *game)
{
    return game->has_evil_start && !game->won;
}

void veli_game_reset(veli_game *game, float start_x, float turnaround_x);

// Switch to the tunnel flow. Call right after veli_game_reset.
void veli_game_set_evil_start(veli_game *game, float evil_start_x, float rival_cruise);

// Only pass the movement of one physics step, excluding teleports.
void veli_game_update(veli_game *game, float previous_x, float x, float dt);

#endif
