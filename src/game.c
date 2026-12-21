// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "game.h"

void veli_game_reset(veli_game *game, float start_x, float turnaround_x)
{
    *game = (veli_game){.phase = VELI_EXPLORE, .start_x = start_x,
                        .turnaround_x = turnaround_x};
}

void veli_game_update(veli_game *game, float previous_x, float x, float dt)
{
    if ((game->phase == VELI_EXPLORE && previous_x < game->turnaround_x &&
         x >= game->turnaround_x) ||
        (game->phase == VELI_RETURN_TRIP && previous_x > game->start_x &&
         x <= game->start_x)) {
        game->phase++;
        game->phase_age = 0;
    } else {
        game->phase_age += dt;
    }
}
