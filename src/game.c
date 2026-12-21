// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "game.h"

void veli_game_reset(veli_game *game, float start_x, float turnaround_x)
{
    *game = (veli_game){.phase = VELI_EXPLORE, .start_x = start_x,
                        .turnaround_x = turnaround_x, .intro_age = -1};
}

void veli_game_set_evil_start(veli_game *game, float evil_start_x)
{
    game->has_evil_start = true;
    game->evil_start_x = evil_start_x;
}

static bool crossed_right(float previous_x, float x, float line)
{
    return previous_x < line && x >= line;
}

static void advance(veli_game *game)
{
    game->phase++;
    game->phase_age = 0;
}

static void update_tunnel_flow(veli_game *game, float previous_x, float x, float dt)
{
    game->phase_age += dt;
    if (game->phase == VELI_EXPLORE && crossed_right(previous_x, x, game->evil_start_x)) {
        advance(game);
    } else if (game->phase == VELI_RETURN_TRIP) {
        if (game->intro_age < 0 && crossed_right(previous_x, x, game->turnaround_x)) {
            game->intro_age = 0;
        } else if (game->intro_age >= 0) {
            game->intro_age += dt;
        }
        if (game->intro_age >= VELI_RACE_INTRO_SECONDS) {
            advance(game);
        }
    } else if (game->phase == VELI_ESCAPED) {
        game->intro_age += dt;
        if (game->won) {
            game->won_age += dt;
        } else if (previous_x > game->start_x && x <= game->start_x) {
            game->won = true;
        }
    }
}

void veli_game_update(veli_game *game, float previous_x, float x, float dt)
{
    if (game->has_evil_start) {
        update_tunnel_flow(game, previous_x, x, dt);
    } else if ((game->phase == VELI_EXPLORE && crossed_right(previous_x, x, game->turnaround_x)) ||
               (game->phase == VELI_RETURN_TRIP && previous_x > game->start_x &&
                x <= game->start_x)) {
        advance(game);
    } else {
        game->phase_age += dt;
    }
}
