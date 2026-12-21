// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include <math.h>

#include "game.h"

void veli_game_reset(veli_game *game, float start_x, float turnaround_x)
{
    *game = (veli_game){.phase = VELI_EXPLORE, .start_x = start_x,
                        .turnaround_x = turnaround_x, .intro_age = -1};
}

void veli_game_set_evil_start(veli_game *game, float evil_start_x, float rival_cruise)
{
    game->rival_cruise = rival_cruise;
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
    if (game->phase == VELI_ESCAPED) {
        game->rival_x = game->turnaround_x;
    }
}

// Fraction of the step at which x1 -> x2 reaches the line, or 2 if it does not.
static float crossing(float x1, float x2, float line)
{
    return x1 > line && x2 <= line ? (x1 - line) / (x1 - x2) : 2.0f;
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
        } else if (!game->lost) {
            float rival_before = game->rival_x;
            game->rival_speed = fminf(game->rival_cruise,
                                      game->rival_speed + VELI_RIVAL_ACCEL * dt);
            game->rival_x -= game->rival_speed * dt;
            float player = crossing(previous_x, x, game->start_x);
            float rival = crossing(rival_before, game->rival_x, game->start_x);
            // An exact tie goes to the player.
            game->won = player <= rival && player <= 1;
            game->lost = !game->won && rival <= 1;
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
