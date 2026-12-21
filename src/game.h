// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_GAME_H
#define VELI_GAME_H

// Competition state kept apart from SDL so it can be tested headless.
typedef enum { VELI_EXPLORE, VELI_RETURN_TRIP, VELI_ESCAPED } veli_phase;

typedef struct veli_game {
    veli_phase phase;
    float start_x, turnaround_x;
    float phase_age; // seconds since the phase began
} veli_game;

void veli_game_reset(veli_game *game, float start_x, float turnaround_x);

// Only pass the movement of one physics step, excluding teleports.
void veli_game_update(veli_game *game, float previous_x, float x, float dt);

#endif
