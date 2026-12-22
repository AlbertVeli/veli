// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "bike.h"
#include "game.h"
#include "sim.h"
#include "terrain.h"

#define PIXELS_PER_METER 40.0f
#define MAX_FRAME_TIME 0.25

typedef struct options {
    const char *config_path;
    const char *map_path;
    long frames; // 0 means run until quit
} options;

#define TITLE_MORPH_SECONDS 1.4f
#define BANNER_SECONDS 3.5f
static const char *const titles[] = {"VELI", "EVIL", "LIVE"};

typedef struct view {
    SDL_Renderer *renderer;
    int width;
    int height;
    b2Vec2 camera;
} view;

static SDL_FPoint to_screen(const view *v, b2Vec2 p)
{
    return (SDL_FPoint){
        v->width * 0.5f + (p.x - v->camera.x) * PIXELS_PER_METER,
        v->height * 0.6f - (p.y - v->camera.y) * PIXELS_PER_METER};
}

static void draw_line(const view *v, b2Vec2 a, b2Vec2 b)
{
    SDL_FPoint pa = to_screen(v, a);
    SDL_FPoint pb = to_screen(v, b);
    SDL_RenderDrawLineF(v->renderer, pa.x, pa.y, pb.x, pb.y);
}

static void draw_circle(const view *v, b2Vec2 c, float radius)
{
    enum { SEGMENTS = 24 };
    b2Vec2 prev = b2Add(c, (b2Vec2){radius, 0.0f});
    for (int i = 1; i <= SEGMENTS; i++) {
        float a = 2.0f * 3.14159265f * (float)i / SEGMENTS;
        b2Vec2 next = b2Add(
            c, (b2Vec2){radius * cosf(a), radius * sinf(a)});
        draw_line(v, prev, next);
        prev = next;
    }
}

static void draw_wheel(const view *v, b2BodyId body, float radius)
{
    b2Vec2 c = b2Body_GetPosition(body);
    b2Rot q = b2Body_GetRotation(body);
    draw_circle(v, c, radius);
    // A spoke makes the wheel rotation visible.
    draw_line(v, c, b2Add(c, b2RotateVector(q, (b2Vec2){radius, 0.0f})));
}

static void draw_rider(const view *v, const veli_sim *sim, b2Vec2 grip, float lean)
{
    float front = sim->direction * sim->params.chassis_half_width;
    float seat = sim->params.chassis_half_height;
    b2Transform bike = b2Body_GetTransform(sim->chassis);
    // Positive lean raises the nose, so shift the shoulders back.
    float x = (0.08f - 0.25f * lean) * front;
    float y = seat + 0.51f - 0.08f * fabsf(lean);
    b2Vec2 hip = b2TransformPoint(bike, (b2Vec2){-0.42f * front, seat});
    b2Vec2 knee = b2TransformPoint(bike, (b2Vec2){0.22f * front, seat - 0.06f});
    b2Vec2 boot = b2TransformPoint(bike, (b2Vec2){-0.1f * front, -seat});
    b2Vec2 shoulder = b2TransformPoint(bike, (b2Vec2){x, y});
    b2Vec2 elbow = b2TransformPoint(bike, (b2Vec2){x, y - 0.22f});
    b2Circle helmet = veli_helmet(sim, lean);
    float head = helmet.center.x;

    SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    draw_line(v, boot, b2TransformPoint(bike, (b2Vec2){0.14f * front, -seat}));
    draw_line(v, boot, knee);
    draw_line(v, knee, hip);
    draw_line(v, hip, shoulder);
    draw_line(v, shoulder, elbow);
    draw_line(v, elbow, grip);
    draw_line(v, shoulder, b2TransformPoint(bike, (b2Vec2){head, y + 0.08f}));
    draw_circle(v, b2TransformPoint(bike, helmet.center), helmet.radius);
    // Visor
    draw_line(v, b2TransformPoint(bike, (b2Vec2){head, y + 0.22f}),
              b2TransformPoint(bike, (b2Vec2){head + sim->direction * 0.14f,
                                              y + 0.22f}));
}

// Follow the axles vertically so suspension movement shows up as chassis
// movement. Remove the nominal axle offset even when the bike is rotating.
static b2Vec2 bike_camera(const veli_sim *sim)
{
    b2Vec2 camera = b2Body_GetPosition(sim->chassis);
    b2Vec2 front = b2Body_GetPosition(sim->wheel_front);
    b2Vec2 rear = b2Body_GetPosition(sim->wheel_rear);
    float up = b2Body_GetRotation(sim->chassis).c;
    camera.y = (front.y + rear.y) * 0.5f - sim->params.wheel_anchor_y * up;
    return camera;
}

static void draw_suspension(const view *v, const veli_sim *sim, b2Vec2 stem)
{
    b2Vec2 axle = b2Body_GetPosition(sim->wheel_front);
    b2Vec2 axis = b2Normalize(b2Sub(axle, stem));
    b2Vec2 side = b2MulSV(1.0f / PIXELS_PER_METER, b2LeftPerp(axis));
    // The chrome slider disappears into a fixed-length blue sleeve.
    float length = fminf(0.23f, b2Distance(axle, stem));
    b2Vec2 end = b2MulAdd(stem, length, axis);
    SDL_SetRenderDrawColor(v->renderer, 225, 238, 255, 255);
    draw_line(v, end, axle);
    SDL_SetRenderDrawColor(v->renderer, 78, 177, 235, 255);
    draw_line(v, stem, end);
    draw_line(v, b2Add(stem, side), b2Add(end, side));
    draw_line(v, b2Sub(stem, side), b2Sub(end, side));

    // The swingarm pivots below the seat. The coil shortens with the shock.
    float front = sim->direction * sim->params.chassis_half_width;
    float seat = sim->params.chassis_half_height;
    b2Vec2 pivot = b2Body_GetWorldPoint(sim->chassis, (b2Vec2){0, -seat});
    b2Vec2 top = b2Body_GetWorldPoint(sim->chassis, (b2Vec2){-0.58f * front, seat});
    b2Vec2 rear = b2Body_GetPosition(sim->wheel_rear);
    SDL_SetRenderDrawColor(v->renderer, 190, 202, 220, 255);
    draw_line(v, pivot, rear);
    b2Vec2 bottom = b2Lerp(pivot, rear, 0.85f);
    side = b2MulSV(0.055f, b2LeftPerp(b2Normalize(b2Sub(bottom, top))));
    SDL_SetRenderDrawColor(v->renderer, 255, 108, 72, 255);
    b2Vec2 previous = top;
    for (int i = 1; i <= 8; i++) {
        b2Vec2 point = b2Lerp(top, bottom, i / 8.0f);
        if (i < 8) {
            point = b2MulAdd(point, i % 2 ? 1.0f : -1.0f, side);
        }
        draw_line(v, previous, point);
        previous = point;
    }
}

static void draw_chassis(const view *v, const veli_sim *sim, float lean)
{
    b2Vec2 c = b2Body_GetPosition(sim->chassis);
    b2Rot q = b2Body_GetRotation(sim->chassis);
    float hw = sim->params.chassis_half_width;
    float hh = sim->params.chassis_half_height;
    const b2Vec2 corners[4] = {{-hw, -hh}, {hw, -hh}, {hw, hh}, {-hw, hh}};
    for (int i = 0; i < 4; i++) {
        draw_line(v, b2Add(c, b2RotateVector(q, corners[i])),
                  b2Add(c, b2RotateVector(q, corners[(i + 1) % 4])));
    }
    // The fork follows the axle while the handlebar stays on the chassis.
    float front = hw * sim->direction;
    b2Vec2 stem = b2Body_GetWorldPoint(sim->chassis, (b2Vec2){0.72f * front, hh});
    b2Vec2 bar = b2Body_GetWorldPoint(sim->chassis,
                                      (b2Vec2){0.85f * front, hh + 0.25f});
    b2Vec2 grip = b2Body_GetWorldPoint(sim->chassis,
                                       (b2Vec2){0.55f * front, hh + 0.25f});
    draw_line(v, stem, bar);
    draw_line(v, bar, grip);
    draw_suspension(v, sim, stem);
    draw_rider(v, sim, grip, lean);
}

// Five-bit rows for the HUD and game-over lettering. Space is blank.
static int text_width(const char *text, int scale)
{
    return (6 * (int)strlen(text) - 1) * scale;
}

static void draw_text(const view *v, const char *text, int x, int y, int scale)
{
    static const Uint8 glyphs[128][7] = {
        ['+'] = {0, 4, 4, 31, 4, 4, 0},
        ['/'] = {1, 1, 2, 4, 8, 16, 16},
        ['0'] = {14, 17, 19, 21, 25, 17, 14},
        ['1'] = {4, 12, 4, 4, 4, 4, 14},
        ['2'] = {14, 17, 1, 2, 4, 8, 31},
        ['3'] = {30, 1, 1, 14, 1, 1, 30},
        ['4'] = {2, 6, 10, 18, 31, 2, 2},
        ['5'] = {31, 16, 16, 30, 1, 1, 30},
        ['6'] = {14, 16, 16, 30, 17, 17, 14},
        ['7'] = {31, 1, 2, 4, 8, 8, 8},
        ['8'] = {14, 17, 17, 14, 17, 17, 14},
        ['9'] = {14, 17, 17, 15, 1, 1, 14},
        ['C'] = {14, 17, 16, 16, 16, 17, 14},
        ['A'] = {14, 17, 17, 31, 17, 17, 17},
        ['B'] = {30, 17, 17, 30, 17, 17, 30},
        ['D'] = {30, 17, 17, 17, 17, 17, 30},
        ['E'] = {31, 16, 16, 30, 16, 16, 31},
        ['F'] = {31, 16, 16, 30, 16, 16, 16},
        ['H'] = {17, 17, 17, 31, 17, 17, 17},
        ['K'] = {17, 18, 20, 24, 20, 18, 17},
        ['G'] = {14, 17, 16, 23, 17, 17, 14},
        ['I'] = {31, 4, 4, 4, 4, 4, 31},
        ['J'] = {7, 2, 2, 2, 2, 18, 12},
        ['L'] = {16, 16, 16, 16, 16, 16, 31},
        ['M'] = {17, 27, 21, 21, 17, 17, 17},
        ['N'] = {17, 25, 25, 21, 19, 19, 17},
        ['O'] = {14, 17, 17, 17, 17, 17, 14},
        ['P'] = {30, 17, 17, 30, 16, 16, 16},
        ['Q'] = {14, 17, 17, 17, 21, 18, 13},
        ['R'] = {30, 17, 17, 30, 20, 18, 17},
        ['S'] = {15, 16, 16, 14, 1, 1, 30},
        ['T'] = {31, 4, 4, 4, 4, 4, 4},
        ['U'] = {17, 17, 17, 17, 17, 17, 14},
        ['V'] = {17, 17, 17, 17, 17, 10, 4},
        ['W'] = {17, 17, 17, 21, 21, 21, 10},
        ['Z'] = {31, 1, 2, 4, 8, 16, 31},
        ['Y'] = {17, 17, 10, 4, 4, 4, 4},
    };
    for (; *text; text++, x += 6 * scale) {
        if ((unsigned char)*text >= 128) {
            continue;
        }
        const Uint8 *rows = glyphs[(unsigned char)*text];
        for (int i = 0; i < 7; i++) {
            for (int j = 0; j < 5; j++) {
                if (rows[i] & (16 >> j)) {
                    SDL_Rect pixel = {x + j * scale, y + i * scale, scale, scale};
                    SDL_RenderFillRect(v->renderer, &pixel);
                }
            }
        }
    }
}

static void draw_centered_text(const view *v, const char *text, int y, int scale)
{
    draw_text(v, text, (v->width - text_width(text, scale)) / 2, y, scale);
}

// Move each letter from its slot in `previous` to its slot in `word`,
// passing above or below its partner. Both strings are anagrams.
static void draw_morph_text(const view *v, const char *previous, const char *word,
                            int left, int y, int scale, float t)
{
    int length = (int)strlen(word);
    bool used[32] = {false};
    float progress = t * t * (3 - 2 * t);
    for (int i = 0; i < length && i < 32; i++) {
        int from = i;
        for (int j = 0; j < length; j++) {
            if (!used[j] && previous[j] == word[i]) {
                from = j;
                break;
            }
        }
        used[from] = true;
        int x = left + lroundf(6 * scale * (from + (i - from) * progress));
        int offset = lroundf(3 * scale * sinf(3.14159265f * t)) * (i > from ? 1 : -1);
        char letter[] = {word[i], 0};
        draw_text(v, letter, x, y + offset, scale);
    }
}

static void draw_title_bar(const view *v, const veli_game *game)
{
    static const SDL_Color colors[] = {
        {113, 215, 255, 255}, {255, 80, 90, 255}, {105, 235, 155, 255}};
    SDL_Color color = game->won ? (SDL_Color){255, 215, 90, 255} : colors[game->phase];
    int y = 14;
    int left = 20;
    SDL_Rect bar = {0, 0, v->width, y + 42};
    SDL_SetRenderDrawColor(v->renderer, 24, 25, 38, 255);
    SDL_RenderFillRect(v->renderer, &bar);
    SDL_SetRenderDrawColor(v->renderer, 61, 64, 85, 255);
    SDL_RenderDrawLine(v->renderer, 0, bar.h, v->width, bar.h);
    SDL_SetRenderDrawColor(v->renderer, color.r, color.g, color.b, 255);
    const char *word = game->won ? "VICTORY" : titles[game->phase];
    if (game->won || game->phase == VELI_EXPLORE || game->phase_age >= TITLE_MORPH_SECONDS) {
        draw_text(v, word, left, y, 4);
        return;
    }

    draw_morph_text(v, titles[game->phase - 1], word, left, y, 4,
                    game->phase_age / TITLE_MORPH_SECONDS);
}

static void draw_race_banner(const view *v, const veli_game *game)
{
    int count = veli_game_countdown(game);
    if (!count && (!game->has_evil_start || game->phase != VELI_ESCAPED ||
                   game->phase_age >= BANNER_SECONDS || game->won || game->lost)) {
        return;
    }
    char digit[] = {(char)('0' + count), 0};
    const char *text = count ? digit : "THE RACE IS ON";
    int scale = v->width < 560 || v->height < 400 ? 2 : 4;
    if (count) {
        scale *= 2;
    }
    int y = v->height - 100 - 7 * scale;
    if (v->height < 400) {
        y = v->height - 40 - 7 * scale;
    }
    float fade = count ? 1 : SDL_min(1.0f, (BANNER_SECONDS - game->phase_age) / 0.5f);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer, 255, 80, 90, (Uint8)(255 * fade));
    draw_centered_text(v, text, y, scale);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);
}

// A tiny, dim sneer under the title bar right after VELI turns into EVIL.
static void draw_evil_taunt(const view *v, const veli_game *game)
{
    float start = TITLE_MORPH_SECONDS, end = start + 5.0f;
    if (game->won || game->phase != VELI_RETURN_TRIP || game->phase_age < start ||
        game->phase_age >= end) {
        return;
    }
    float fade = SDL_min(1.0f, (end - game->phase_age) / 0.5f);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer, 150, 60, 70, (Uint8)(120 * fade));
    draw_text(v, "EVIL VELI DONT YOU PLAY YOUR GAMES WITH ME", 22, 62, 1);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);
}

static void draw_race_won(const view *v, const veli_game *game)
{
    if (!game->won || game->won_age >= BANNER_SECONDS) {
        return;
    }

    int scale = v->width < 560 ? 2 : 4;
    float fade = SDL_min(1.0f, (BANNER_SECONDS - game->won_age) / 0.5f);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer, 105, 235, 155, (Uint8)(255 * fade));
    int y = v->height - 100 - 7 * scale;
    draw_centered_text(v, "THE RACE IS WON", y, scale);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);
}

// Floating bonus popup shared by every bonus kind: the amount in red with a
// shadow, scattered like damage numbers, ringed by a few comic-style rays.
static void draw_bonus(const view *v, const veli_sim *sim)
{
    float age = (sim->steps - sim->last_bonus_step) / sim->params.physics_hz;
    if (!sim->bonus_count || !sim->health || age >= 0.9f) {
        return;
    }

    char bonus[16];
    snprintf(bonus, sizeof bonus, "+%u", veli_bonus_points(sim->last_bonus));
    // The hash keeps the scatter and ray lengths stable across frames.
    unsigned int hash = sim->bonus_count * 2654435761u;
    int scale = 3;
    int text_w = text_width(bonus, scale);
    SDL_FPoint center = to_screen(v, b2Body_GetPosition(sim->chassis));
    float cx = v->width / 2.0f + (int)((hash >> 8) % 121) - 60;
    // Hop and settle like Undertale damage numbers, then hold and fade.
    float hop = 28 * expf(-4 * age) * fabsf(cosf(9 * age));
    float cy = center.y - 92 - hop + (int)((hash >> 20) % 41) - 20;
    Uint8 alpha = (Uint8)(255 * fminf(1, (0.9f - age) / 0.3f));
    float t = fminf(1, age / 0.3f);
    float ray_alpha = alpha * (1 - t);

    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    enum { RAYS = 5 };
    for (int i = 0; i < RAYS; i++) {
        unsigned int h = (hash + i * 40503u) * 2246822519u;
        float angle = i * (2 * 3.14159265f / RAYS) + (h & 255) / 255.0f * 0.4f;
        float length = 6 + (h >> 8 & 15) * 1.0f;
        float dx = cosf(angle), dy = sinf(angle);
        float inner = 1.0f + 0.4f * t;
        float rx = (text_w / 2 + 14) * inner, ry = 22 * inner;
        SDL_FPoint from = {cx + rx * dx, cy + ry * dy};
        SDL_SetRenderDrawColor(v->renderer, 255, 218, 90, (Uint8)ray_alpha);
        SDL_RenderDrawLineF(v->renderer, from.x, from.y, from.x + length * dx,
                            from.y + length * dy);
    }

    int x = (int)cx - text_w / 2;
    int y = (int)cy - 10;
    SDL_SetRenderDrawColor(v->renderer, 24, 25, 38, alpha);
    draw_text(v, bonus, x + 3, y + 3, scale);
    SDL_SetRenderDrawColor(v->renderer, 230, 40, 55, alpha);
    draw_text(v, bonus, x, y, scale);
    if (sim->last_bonus == VELI_BONUS_EMPTY_TANK) {
        SDL_SetRenderDrawColor(v->renderer, 255, 218, 90, alpha);
        draw_text(v, "EMPTY TANK", (int)cx - text_width("EMPTY TANK", 2) / 2, y + 30, 2);
    }
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);
}

static float speed_kmh(const veli_sim *sim)
{
    b2Vec2 velocity = b2Body_GetLinearVelocity(sim->chassis);
    return hypotf(velocity.x, velocity.y) * 3.6f;
}

static void draw_motorcycle_icon(const view *v, int x, int y, int scale)
{
    static const char bike[10][18] = {
        "         ###     ",
        "           #     ",
        " ##    #### #    ",
        "  #####  ####    ",
        "    #######  #   ",
        " ### ######  ### ",
        "#   ## ###  # # #",
        "# ### ##### # # #",
        "#   #       #   #",
        " ###         ### ",
    };
    for (int row = 0; row < 10; row++) {
        for (int col = 0; col < 17; col++) {
            if (bike[row][col] == '#') {
                SDL_Rect pixel = {x + col * scale, y + row * scale, scale, scale};
                SDL_RenderFillRect(v->renderer, &pixel);
            }
        }
    }
}

static void draw_start_screen(const view *v)
{
    static const char *const controls[][2] = {
        {"UP / W", "THROTTLE"}, {"DOWN / S", "BRAKE"},
        {"LEFT / A", "ROTATE LEFT"}, {"RIGHT / D", "ROTATE RIGHT"},
        {"SPACE", "TURN AROUND"}, {"R", "RESTART"},
        {"J", "BIG JUMP"}, {"ESC", "QUIT"},
    };
    SDL_SetRenderDrawColor(v->renderer, 16, 16, 24, 255);
    SDL_RenderClear(v->renderer);

    int scale = SDL_max(1, SDL_min(v->width / 320, v->height / 170));
    int center = v->width / 2;
    int top = (v->height - 150 * scale) / 2;
    SDL_SetRenderDrawColor(v->renderer, 113, 215, 255, 255);
    draw_centered_text(v, "VELI", top, 4 * scale);
    SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    draw_motorcycle_icon(v, center - 76 * scale, top + 8 * scale, scale);
    draw_motorcycle_icon(v, center + 59 * scale, top + 8 * scale, scale);

    for (int i = 0; i < 8; i++) {
        int x = center + (i < 4 ? -148 : 12) * scale;
        int y = top + (43 + 18 * (i % 4)) * scale;
        SDL_Rect key = {x, y, 61 * scale, 13 * scale};
        SDL_SetRenderDrawColor(v->renderer, 34, 48, 65, 255);
        SDL_RenderFillRect(v->renderer, &key);
        SDL_SetRenderDrawColor(v->renderer, 113, 215, 255, 255);
        draw_text(v, controls[i][0], x + (key.w - text_width(controls[i][0], scale)) / 2,
                  y + 3 * scale, scale);
        SDL_SetRenderDrawColor(v->renderer, 240, 240, 245, 255);
        draw_text(v, controls[i][1], x + 67 * scale, y + 3 * scale, scale);
    }

    draw_centered_text(v, "FACING RIGHT   WA WHEELIE   SD STOPPIE", top + 114 * scale, scale);
    SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    SDL_Rect start = {center - 74 * scale, top + 130 * scale, 148 * scale, 20 * scale};
    SDL_RenderFillRect(v->renderer, &start);
    SDL_SetRenderDrawColor(v->renderer, 16, 16, 24, 255);
    draw_centered_text(v, "PRESS ENTER TO START", start.y + 6 * scale, scale);
    SDL_RenderPresent(v->renderer);
}

static void draw_dashboard(const view *v, const veli_sim *sim)
{
    int scale = v->width < 560 ? 1 : 2;
    int margin = 10 * scale;
    int y = v->height - 28;
    SDL_Rect panel = {0, y - 28, v->width, 56};
    SDL_SetRenderDrawColor(v->renderer, 24, 25, 38, 255);
    SDL_RenderFillRect(v->renderer, &panel);
    SDL_SetRenderDrawColor(v->renderer, 61, 64, 85, 255);
    SDL_RenderDrawLine(v->renderer, 0, panel.y, v->width, panel.y);

    float fuel = (float)sim->fuel;
    int width = SDL_min(164, v->width / 5);
    SDL_Rect track = {margin + 28 * scale, y - 8, width, 16};
    SDL_SetRenderDrawColor(v->renderer, 75, 76, 91, 255);
    SDL_RenderFillRect(v->renderer, &track);
    SDL_Rect fill = {track.x + 2, track.y + 2, (int)lroundf((width - 4) * fuel), 12};
    if (sim->refueling) {
        SDL_SetRenderDrawColor(v->renderer, 105, 235, 155, 255);
    } else if (fuel < 0.15f) {
        SDL_SetRenderDrawColor(v->renderer, 255, 80, 90, 255);
    } else {
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    }
    draw_text(v, "FUEL", margin, y - 7 * scale / 2, scale);
    SDL_RenderFillRect(v->renderer, &fill);

    char speed[16];
    snprintf(speed, sizeof speed, "%.0f", speed_kmh(sim));
    int digits = text_width(speed, scale * 2);
    int gap = 5 * scale;
    int x = (v->width - digits - gap - text_width("KM/H", scale)) / 2;
    SDL_SetRenderDrawColor(v->renderer, 240, 240, 245, 255);
    draw_text(v, speed, x, y - 7 * scale, scale * 2);
    SDL_SetRenderDrawColor(v->renderer, 113, 215, 255, 255);
    draw_text(v, "KM/H", x + digits + gap, y, scale);

    int group_width = (VELI_MAX_LIVES * 21 - 4) * scale;
    int group_x = v->width - margin - group_width;
    for (int i = 0; i < VELI_MAX_LIVES; i++) {
        if (i < sim->lives) {
            SDL_SetRenderDrawColor(v->renderer, 113, 215, 255, 255);
        } else {
            SDL_SetRenderDrawColor(v->renderer, 75, 76, 91, 255);
        }
        draw_motorcycle_icon(v, group_x + i * 21 * scale, y - 9 * scale, scale);
    }

    // Each segment represents one hit on the current life.
    const int hits = VELI_MAX_HEALTH / VELI_DAMAGE;
    float health = sim->health <= VELI_DAMAGE ? 0 : (float)sim->health / VELI_MAX_HEALTH;
    Uint8 red = (Uint8)(255 - 190 * fmaxf(0, 2 * health - 1));
    Uint8 green = (Uint8)(65 + 165 * fminf(1, 2 * health));
    SDL_SetRenderDrawColor(v->renderer, red, green, 75, 255);
    draw_text(v, "HP", group_x, y + 3 * scale, scale);
    int start = group_x + 14 * scale;
    int span = group_width - 13 * scale;
    for (int i = 0; i < hits; i++) {
        if (i * VELI_DAMAGE >= sim->health) {
            SDL_SetRenderDrawColor(v->renderer, 75, 76, 91, 255);
        }
        int offset = i * span / hits;
        SDL_Rect segment = {start + offset, y + 4 * scale,
                            (i + 1) * span / hits - offset - scale, 5 * scale};
        SDL_RenderFillRect(v->renderer, &segment);
    }
}

static void draw_game_over(const view *v, const char *score, bool race_lost)
{
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(v->renderer, 8, 8, 16, 210);
    SDL_RenderFillRect(v->renderer, NULL);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);

    int scale = SDL_clamp(SDL_min(v->width / 150, v->height / 65), 1, 4);
    int middle = v->height / 2;
    SDL_SetRenderDrawColor(v->renderer, 255, 65, 75, 255);
    draw_centered_text(v, race_lost ? "RACE LOST" : "GAME OVER", middle - 21 * scale, 2 * scale);
    SDL_SetRenderDrawColor(v->renderer, 240, 240, 245, 255);
    draw_centered_text(v, score, middle - scale, scale);
    SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    draw_centered_text(v, "R  RESTART   J  BIG JUMP", middle + 13 * scale, scale);
}

static void draw_start_finish_flag(const view *v, const veli_sim *sim, b2Vec2 start)
{
    SDL_FPoint p = to_screen(v, start);
    if (p.x < -40 || p.x > v->width) {
        return;
    }
    start.y = veli_pump_ground(sim, start, start.x);
    p = to_screen(v, start);
    int x = (int)lroundf(p.x), y = (int)lroundf(p.y);
    SDL_SetRenderDrawColor(v->renderer, 255, 215, 90, 255);
    SDL_RenderDrawLine(v->renderer, x, y, x, y - 110);
    if (sim->game.phase != VELI_ESCAPED) {
        SDL_Rect flag = {x + 1, y - 110, 36, 24};
        SDL_SetRenderDrawColor(v->renderer, 50, 220, 105, 255);
        SDL_RenderFillRect(v->renderer, &flag);
        return;
    }
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 6; col++) {
            Uint8 shade = (row + col) % 2 ? 40 : 245;
            SDL_SetRenderDrawColor(v->renderer, shade, shade, shade, 255);
            SDL_Rect tile = {x + 1 + col * 6, y - 110 + row * 6, 6, 6};
            SDL_RenderFillRect(v->renderer, &tile);
        }
    }
}

static void draw_stations(const view *v, const veli_sim *sim)
{
    float nearest = INFINITY;
    for (int i = 0; i < sim->stations.count; i++) {
        b2Vec2 pump = sim->stations.points[i];
        float ahead = (pump.x - v->camera.x) * sim->direction;
        // A pump in the tunnel can be directly below the upper road.
        if (ahead > VELI_PUMP_RADIUS ||
            (ahead >= -VELI_PUMP_RADIUS &&
             fabsf(pump.y - v->camera.y) <= VELI_PUMP_HEIGHT_TOLERANCE)) {
            nearest = fminf(nearest, ahead);
        }
        // Lay the zone and pole on the actual ground, which may be curved.
        SDL_FPoint p = to_screen(v, (b2Vec2){pump.x, veli_pump_ground(sim, pump, pump.x)});
        int x = (int)p.x, y = (int)p.y;
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
        b2Vec2 previous = {0};
        for (int step = 0; step <= 8; step++) {
            b2Vec2 edge = {pump.x + (step - 4) * VELI_PUMP_RADIUS / 4, 0};
            edge.y = veli_pump_ground(sim, pump, edge.x);
            if (step) {
                for (int dy = 0; dy < 3; dy++) {
                    SDL_FPoint from = to_screen(v, previous), to = to_screen(v, edge);
                    SDL_RenderDrawLineF(v->renderer, from.x, from.y + dy, to.x, to.y + dy);
                }
            }
            previous = edge;
        }
        SDL_SetRenderDrawColor(v->renderer, 88, 71, 54, 255);
        SDL_RenderDrawLine(v->renderer, x, y, x, y - 82);
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
        SDL_Rect sign = {x - 30, y - 108, 60, 26};
        SDL_RenderFillRect(v->renderer, &sign);
        SDL_SetRenderDrawColor(v->renderer, 16, 16, 24, 255);
        draw_text(v, "FUEL", x - 23, y - 102, 2);
    }

    char distance[24];
    const char *message = NULL;
    if (sim->refueling) {
        message = sim->fuel >= 1 ? "TANK FULL" : "REFUELING";
        SDL_SetRenderDrawColor(v->renderer, 105, 235, 155, 255);
    } else if (nearest <= VELI_PUMP_RADIUS) {
        message = "STOP TO REFUEL";
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    } else if (nearest <= 70 && sim->fuel > 0) {
        snprintf(distance, sizeof distance, "FUEL %.0f M", nearest);
        message = distance;
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
    } else if (sim->fuel <= 0) {
        message = "NO FUEL   R RESTART";
        SDL_SetRenderDrawColor(v->renderer, 255, 80, 90, 255);
    }
    if (message) {
        draw_centered_text(v, message, v->height - 82, 2);
    }
}

// The Ghost Rider ignores the terrain: he glides on a straight line between
// the turnaround and the start, trailing blue flames.
static void draw_rival(const view *v, const veli_sim *sim)
{
    const veli_game *game = &sim->game;
    if (!veli_game_rival_visible(game)) {
        return;
    }
    float wheel = VELI_RIVAL_WHEEL_RADIUS;
    b2Vec2 base = veli_rival_position(sim);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_BLEND);
    bool asleep = game->intro_age < 0;
    for (int i = 0; !asleep && i < 6; i++) {
        float age = i / 6.0f;
        float flicker = 0.12f * sinf(14 * game->phase_age + 2.1f * i);
        SDL_SetRenderDrawColor(v->renderer, 90, 170, 255, (Uint8)(200 * (1 - age)));
        draw_line(v, (b2Vec2){base.x + 1.0f + 0.9f * i, base.y + 0.5f + flicker},
                  (b2Vec2){base.x + 1.6f + 0.9f * i, base.y + 0.5f - flicker});
    }
    SDL_SetRenderDrawColor(v->renderer, 150, 215, 255, asleep ? 160 : 255);
    draw_circle(v, (b2Vec2){base.x - VELI_RIVAL_HALF_BASE, base.y}, wheel);
    draw_circle(v, (b2Vec2){base.x + VELI_RIVAL_HALF_BASE, base.y}, wheel);
    draw_line(v, (b2Vec2){base.x - VELI_RIVAL_HALF_BASE, base.y}, (b2Vec2){base.x, base.y + 0.3f});
    draw_line(v, (b2Vec2){base.x, base.y + 0.3f}, (b2Vec2){base.x + VELI_RIVAL_HALF_BASE, base.y});
    b2Vec2 head = {base.x + 0.1f, base.y + 1.25f};
    if (asleep) {
        head.x -= 0.65f;
        head.y -= 0.45f;
        SDL_FPoint p = to_screen(v, head);
        int bob = (int)(3 * sinf(3 * game->phase_age));
        draw_text(v, "Z", (int)p.x + 6, (int)p.y - 26 + bob, 1);
        draw_text(v, "Z", (int)p.x + 16, (int)p.y - 43 + bob, 2);
    }
    draw_line(v, (b2Vec2){base.x, base.y + 0.3f}, (b2Vec2){head.x, head.y - 0.2f});
    draw_circle(v, head, 0.2f);
    SDL_SetRenderDrawBlendMode(v->renderer, SDL_BLENDMODE_NONE);
}

static void render(view *v, const veli_sim *sim, const veli_map *map,
                   float lean)
{
    SDL_SetRenderDrawColor(v->renderer, 16, 16, 24, 255);
    SDL_RenderClear(v->renderer);

    SDL_SetRenderDrawColor(v->renderer, 150, 120, 90, 255);
    for (int c = 0; c < map->contour_count; c++) {
        int n;
        const b2Vec2 *p = veli_map_points(map, c, &n);
        for (int i = 0; i + 1 < n; i++) {
            draw_line(v, p[i], p[i + 1]);
        }
        if (map->contours[c].closed) {
            draw_line(v, p[n - 1], p[0]);
        }
    }

    draw_start_finish_flag(v, sim, map->spawn);
    draw_stations(v, sim);
    SDL_SetRenderDrawColor(v->renderer, 230, 230, 230, 255);
    draw_wheel(v, sim->wheel_rear, sim->params.wheel_radius);
    draw_wheel(v, sim->wheel_front, sim->params.wheel_radius);
    draw_chassis(v, sim, lean);
    draw_rival(v, sim);
    draw_bonus(v, sim);
    draw_title_bar(v, &sim->game);
    draw_evil_taunt(v, &sim->game);
    draw_race_banner(v, &sim->game);
    draw_race_won(v, &sim->game);
    draw_dashboard(v, sim);
    char score[24];
    snprintf(score, sizeof score, "SCORE %06u", veli_sim_score(sim));
    if (sim->health) {
        SDL_SetRenderDrawColor(v->renderer, 255, 181, 78, 255);
        int scale = v->width < 300 ? 1 : 2;
        draw_text(v, score, v->width - text_width(score, scale) - 20,
                  28 - 7 * scale / 2, scale);
    } else {
        draw_game_over(v, score, sim->game.lost);
    }
    SDL_RenderPresent(v->renderer);
}

static veli_input read_input(int direction)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    veli_input in = {0};
    in.throttle = k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W];
    in.brake = k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S];
    bool left = k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A];
    bool right = k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D];
    // Convert screen rotation to rider-relative lean.
    in.lean = direction * (left - right);
    return in;
}

// Returns -1 to continue, otherwise the exit code.
static int parse_options(int argc, char **argv, options *opt)
{
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            opt->config_path = argv[++i];
        } else if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            opt->map_path = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            char *end;
            errno = 0;
            long n = strtol(argv[++i], &end, 10);
            if (errno || end == argv[i] || *end || n < 0 || n > INT_MAX) {
                fprintf(stderr, "veli: invalid --frames value '%s'\n", argv[i]);
                return 1;
            }
            opt->frames = (int)n;
        } else {
            printf("Usage: veli [--map FILE] [--config FILE] [--frames N]\n"
                   "Keys: Enter start, Up/W throttle, Down/S brake, "
                   "Left/A and Right/D rotate, "
                   "Space switch direction, J jump run-up, R reset, Esc quit\n"
                   "--frames N runs N frames on a fixed 60 fps clock and "
                   "exits (for tests).\n");
            return strcmp(argv[i], "--help") == 0 ? 0 : 1;
        }
    }
    return -1;
}

static bool in_build_dir(char *base)
{
#ifdef _WIN32
    // CMake uses forward slashes even on Windows.
    for (char *p = base; *p; ++p) {
        if (*p == '\\') {
            *p = '/';
        }
    }
    return SDL_strcasecmp(base, VELI_BUILD_DIR) == 0;
#else
    return strcmp(base, VELI_BUILD_DIR) == 0;
#endif
}

// Locates a bundled asset: the source tree during development, otherwise
// the install location relative to the executable. Free with SDL_free.
static char *asset_path(const char *name)
{
    char *path = NULL;
    char *base = SDL_GetBasePath();
    if (!base) {
        // Some systems cannot query the executable location.
        SDL_asprintf(&path, "%s/%s", VELI_DEFAULT_ASSETS, name);
        FILE *file = path ? fopen(path, "rb") : NULL;
        if (file) {
            fclose(file);
            return path;
        }
        SDL_free(path);
        SDL_asprintf(&path, "%s/%s", VELI_SOURCE_ASSETS, name);
    } else if (in_build_dir(base)) {
        SDL_asprintf(&path, "%s/%s", VELI_SOURCE_ASSETS, name);
    } else {
        SDL_asprintf(&path, "%s%s/%s", base, VELI_INSTALLED_ASSETS, name);
    }
    SDL_free(base);
    return path;
}

int main(int argc, char **argv)
{
    SDL_SetMainReady();
    options opt = {0};
    int rc = parse_options(argc, argv, &opt);
    if (rc >= 0) {
        return rc;
    }

    veli_params params;
    veli_params_defaults(&params);
    char err[256];
    // The default bike comes first so --config can still override it.
    char *bike_path = asset_path("bikes/" VELI_DEFAULT_BIKE ".json");
    if (!bike_path || !veli_bike_load(&params, bike_path, err, sizeof err)) {
        fprintf(stderr, "veli: %s\n", bike_path ? err : "out of memory");
        SDL_free(bike_path);
        return 1;
    }
    SDL_free(bike_path);
    if (opt.config_path &&
        !veli_params_load(&params, opt.config_path, err, sizeof err)) {
        fprintf(stderr, "veli: %s\n", err);
        return 1;
    }

    veli_map map;
    char *map_path = opt.map_path ? NULL : asset_path("maps/test-cave.tmj");
    if (!opt.map_path && !map_path) {
        return 1;
    }
    bool loaded = veli_map_load(&map, opt.map_path ? opt.map_path : map_path, err, sizeof err);
    SDL_free(map_path);
    if (!loaded) {
        fprintf(stderr, "veli: %s\n", err);
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "veli: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    view v = {.width = 1280, .height = 720};
    SDL_Window *window = SDL_CreateWindow(
        "VELI", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, v.width,
        v.height, SDL_WINDOW_RESIZABLE);
    if (window) {
        SDL_SetWindowMinimumSize(window, 320, 240);
        v.renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
        if (!v.renderer) {
            v.renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
    }
    if (!v.renderer) {
        fprintf(stderr, "veli: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    veli_sim sim;
    if (!veli_sim_init_map(&sim, &params, &map, map.spawn, 0.0f)) {
        fprintf(stderr, "veli: invalid configuration\n");
        SDL_Quit();
        return 1;
    }

    Uint64 last = SDL_GetPerformanceCounter();
    double title_timer = 0.0;
    // Fixed-frame runs exercise gameplay without waiting for keyboard input.
    bool at_start = opt.frames == 0;
    bool running = true;
    for (long frame = 0; running && (opt.frames == 0 || frame < opt.frames);
         frame++) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT ||
                (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)) {
                running = false;
            } else if (at_start) {
                if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                    (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER)) {
                    at_start = false;
                    last = SDL_GetPerformanceCounter();
                }
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                       sim.health && e.key.keysym.sym == SDLK_SPACE) {
                veli_sim_switch_direction(&sim);
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                       (e.key.keysym.sym == SDLK_r || e.key.keysym.sym == SDLK_j)) {
                b2Vec2 start = e.key.keysym.sym == SDLK_j ? map.jump_spawn : map.spawn;
                veli_sim_destroy(&sim);
                if (!veli_sim_init_map(&sim, &params, &map, start, 0.0f)) {
                    fprintf(stderr, "veli: could not restart simulation\n");
                    SDL_Quit();
                    return 1;
                }
            }
        }

        SDL_GetRendererOutputSize(v.renderer, &v.width, &v.height);
        if (at_start) {
            draw_start_screen(&v);
            SDL_Delay(16);
            continue;
        }

        double dt;
        if (opt.frames) {
            dt = 1.0 / 60.0;
        } else {
            Uint64 now = SDL_GetPerformanceCounter();
            dt = (double)(now - last) / (double)SDL_GetPerformanceFrequency();
            last = now;
            if (dt > MAX_FRAME_TIME) {
                dt = MAX_FRAME_TIME;
            }
        }

        veli_input in = read_input(sim.direction);
        veli_sim_advance(&sim, dt, &in);

        b2Vec2 chassis = b2Body_GetPosition(sim.chassis);
        v.camera = bike_camera(&sim);
        render(&v, &sim, &map, sim.health && !veli_game_in_intro(&sim.game) ? in.lean : 0.0f);

        title_timer += dt;
        if (title_timer >= 0.25) {
            title_timer = 0.0;
            char title[96];
            snprintf(title, sizeof title, "%s  x=%.1f m  %.0f km/h%s",
                     titles[sim.game.phase], chassis.x, speed_kmh(&sim),
                     veli_sim_is_airborne(&sim) ? "  airborne" : "");
            if (!sim.health) {
                snprintf(title, sizeof title, "%s  Game over - R or J to restart",
                         titles[sim.game.phase]);
            }
            SDL_SetWindowTitle(window, title);
        }
    }

    veli_sim_destroy(&sim);
    SDL_DestroyRenderer(v.renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
