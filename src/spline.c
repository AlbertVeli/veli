// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#include "spline.h"

#include <math.h>

#define MIN_SPACING 0.001f

int veli_spline_count(int points, bool closed, int samples_per_segment)
{
    if (samples_per_segment < 1 || samples_per_segment > VELI_SPLINE_MAX_SAMPLES ||
        points < (closed ? 3 : 2)) {
        return 0;
    }
    return closed ? points * samples_per_segment
                  : (points - 1) * samples_per_segment + 1;
}

static b2Vec2 lerp_knots(b2Vec2 a, b2Vec2 b, float ta, float tb, float t)
{
    float w = (t - ta) / (tb - ta);
    return b2Lerp(a, b, w);
}

// Barry-Goldman evaluation between p1 and p2 with centripetal knots.
static b2Vec2 evaluate(b2Vec2 p0, b2Vec2 p1, b2Vec2 p2, b2Vec2 p3, float u)
{
    float t0 = 0.0f;
    float t1 = t0 + sqrtf(b2Distance(p0, p1));
    float t2 = t1 + sqrtf(b2Distance(p1, p2));
    float t3 = t2 + sqrtf(b2Distance(p2, p3));
    float t = t1 + (t2 - t1) * u;
    b2Vec2 a1 = lerp_knots(p0, p1, t0, t1, t);
    b2Vec2 a2 = lerp_knots(p1, p2, t1, t2, t);
    b2Vec2 a3 = lerp_knots(p2, p3, t2, t3, t);
    b2Vec2 b1 = lerp_knots(a1, a2, t0, t2, t);
    b2Vec2 b2_ = lerp_knots(a2, a3, t1, t3, t);
    return lerp_knots(b1, b2_, t1, t2, t);
}

static b2Vec2 reflect(b2Vec2 pivot, b2Vec2 other)
{
    return (b2Vec2){2.0f * pivot.x - other.x, 2.0f * pivot.y - other.y};
}

int veli_spline_sample(const b2Vec2 *points, const bool *corner, int count,
                       bool closed, int samples_per_segment,
                       b2Vec2 *out, int out_capacity)
{
    int total = veli_spline_count(count, closed, samples_per_segment);
    if (!total || !points || !out || out_capacity < total) {
        return 0;
    }
    int segments = closed ? count : count - 1;
    for (int i = 0; i < segments; i++) {
        int j = (i + 1) % count;
        if (!isfinite(points[i].x) || !isfinite(points[i].y) ||
            b2Distance(points[i], points[j]) < MIN_SPACING) {
            return 0;
        }
    }
    int written = 0;
    for (int i = 0; i < segments; i++) {
        int j = (i + 1) % count;
        b2Vec2 p1 = points[i], p2 = points[j];
        // Missing or corner neighbours are mirrored so the curve leaves a
        // corner along the chord instead of blending into the next segment.
        b2Vec2 p0, p3;
        if ((corner && corner[i]) || (!closed && i == 0)) {
            p0 = reflect(p1, p2);
        } else {
            p0 = points[(i + count - 1) % count];
        }
        if ((corner && corner[j]) || (!closed && j == count - 1)) {
            p3 = reflect(p2, p1);
        } else {
            p3 = points[(j + 1) % count];
        }
        // Mirrored or repeated neighbours must not collapse a knot interval.
        if (b2Distance(p0, p1) < MIN_SPACING) {
            p0 = reflect(p1, p2);
        }
        if (b2Distance(p2, p3) < MIN_SPACING) {
            p3 = reflect(p2, p1);
        }
        for (int s = 0; s < samples_per_segment; s++) {
            out[written++] = s == 0 ? p1
                : evaluate(p0, p1, p2, p3, (float)s / (float)samples_per_segment);
        }
    }
    if (!closed) {
        out[written++] = points[count - 1];
    }
    return written;
}
