// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include <math.h>
#include <stdio.h>

#include "spline.h"

static int failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__,  \
                    #cond);                                                   \
            failures++;                                                       \
        }                                                                     \
    } while (0)

static bool near(b2Vec2 a, b2Vec2 b)
{
    return b2Distance(a, b) < 1e-4f;
}

static void test_counts_and_validation(void)
{
    CHECK(veli_spline_count(4, false, 8) == 25);
    CHECK(veli_spline_count(4, true, 8) == 32);
    CHECK(veli_spline_count(1, false, 8) == 0);
    CHECK(veli_spline_count(2, true, 8) == 0);
    CHECK(veli_spline_count(4, false, 0) == 0);
    CHECK(veli_spline_count(4, false, VELI_SPLINE_MAX_SAMPLES + 1) == 0);

    b2Vec2 pts[3] = {{0, 0}, {1, 0}, {1.0001f, 0}};
    b2Vec2 out[64];
    CHECK(veli_spline_sample(pts, NULL, 3, false, 4, out, 64) == 0);
    pts[2] = (b2Vec2){2, 1};
    CHECK(veli_spline_sample(pts, NULL, 3, false, 4, out, 8) == 0);
    CHECK(veli_spline_sample(pts, NULL, 3, false, 4, out, 9) == 9);
}

static void test_open_interpolates(void)
{
    b2Vec2 pts[4] = {{0, 0}, {2, 1}, {5, -1}, {6, 2}};
    b2Vec2 out[32];
    int n = veli_spline_sample(pts, NULL, 4, false, 8, out, 32);
    CHECK(n == 25);
    for (int i = 0; i < 4; i++) {
        CHECK(near(out[i * 8], pts[i]));
    }
}

static void test_straight_line_stays_straight(void)
{
    b2Vec2 pts[4] = {{0, 1}, {1, 1}, {4, 1}, {10, 1}};
    b2Vec2 out[32];
    int n = veli_spline_sample(pts, NULL, 4, false, 8, out, 32);
    CHECK(n == 25);
    for (int i = 0; i < n; i++) {
        CHECK(fabsf(out[i].y - 1.0f) < 1e-4f);
        CHECK(i == 0 || out[i].x > out[i - 1].x);
    }
}

static void test_no_overshoot_with_uneven_spacing(void)
{
    // Centripetal parameterisation keeps a short segment next to long ones
    // free of loops: x must stay monotonic along this left-to-right chain.
    b2Vec2 pts[5] = {{0, 0}, {10, 0}, {10.2f, 0.3f}, {20, 0.3f}, {30, 0.3f}};
    b2Vec2 out[65];
    int n = veli_spline_sample(pts, NULL, 5, false, 16, out, 65);
    CHECK(n == 65);
    for (int i = 1; i < n; i++) {
        CHECK(out[i].x >= out[i - 1].x - 1e-4f);
        CHECK(out[i].y > -0.5f && out[i].y < 0.8f);
    }
}

static void test_corner_is_sharp(void)
{
    b2Vec2 pts[3] = {{0, 0}, {5, 0}, {5, 5}};
    bool corner[3] = {false, true, false};
    b2Vec2 out[32];
    int n = veli_spline_sample(pts, corner, 3, false, 8, out, 32);
    CHECK(n == 17);
    CHECK(near(out[8], pts[1]));
    // Both neighbouring segments reach the corner without bulging past it.
    for (int i = 0; i < n; i++) {
        CHECK(out[i].x <= 5.0f + 1e-4f && out[i].y >= -1e-4f);
    }
    // The curve arrives and leaves along the chords.
    b2Vec2 in = b2Sub(out[8], out[7]), leave = b2Sub(out[9], out[8]);
    CHECK(in.x > 0 && fabsf(in.y) < 0.35f * in.x);
    CHECK(leave.y > 0 && fabsf(leave.x) < 0.35f * leave.y);

    // Without the flag the same points are rounded off.
    n = veli_spline_sample(pts, NULL, 3, false, 8, out, 32);
    CHECK(n == 17);
    b2Vec2 smooth_in = b2Sub(out[8], out[7]), smooth_out = b2Sub(out[9], out[8]);
    CHECK(smooth_in.x > 0 && smooth_in.y > 0.35f * smooth_in.x);
    CHECK(smooth_out.x > 0);
}

static void test_closed_loop(void)
{
    b2Vec2 pts[4] = {{0, 0}, {4, 0}, {4, 4}, {0, 4}};
    b2Vec2 out[40];
    int n = veli_spline_sample(pts, NULL, 4, true, 10, out, 40);
    CHECK(n == 40);
    for (int i = 0; i < 4; i++) {
        CHECK(near(out[i * 10], pts[i]));
    }
    // No duplicated closing point and no gaps at the seam.
    CHECK(!near(out[n - 1], out[0]));
    float longest = 0.0f;
    for (int i = 0; i < n; i++) {
        longest = fmaxf(longest, b2Distance(out[i], out[(i + 1) % n]));
    }
    CHECK(longest < 1.0f);

    // A smooth closed loop is continuous in direction across the seam.
    b2Vec2 ring[8];
    for (int i = 0; i < 8; i++) {
        ring[i] = (b2Vec2){4.0f * cosf(i * 0.785398f), 4.0f * sinf(i * 0.785398f)};
    }
    b2Vec2 loop[64];
    n = veli_spline_sample(ring, NULL, 8, true, 8, loop, 64);
    CHECK(n == 64);
    b2Vec2 a = b2Normalize(b2Sub(loop[0], loop[n - 1]));
    b2Vec2 b = b2Normalize(b2Sub(loop[1], loop[0]));
    CHECK(b2Dot(a, b) > 0.99f);
}

static void test_closed_with_corners_is_square(void)
{
    b2Vec2 pts[4] = {{0, 0}, {4, 0}, {4, 4}, {0, 4}};
    bool corner[4] = {true, true, true, true};
    b2Vec2 out[16];
    int n = veli_spline_sample(pts, corner, 4, true, 4, out, 16);
    CHECK(n == 16);
    for (int i = 0; i < n; i++) {
        CHECK(out[i].x > -1e-3f && out[i].x < 4.001f);
        CHECK(out[i].y > -1e-3f && out[i].y < 4.001f);
    }
}

int main(void)
{
    test_counts_and_validation();
    test_open_interpolates();
    test_straight_line_stays_straight();
    test_no_overshoot_with_uneven_spacing();
    test_corner_is_sharp();
    test_closed_loop();
    test_closed_with_corners_is_square();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("spline: all checks passed");
    return 0;
}
