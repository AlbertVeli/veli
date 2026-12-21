// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Albert Veli and VELI contributors

#ifndef VELI_SPLINE_H
#define VELI_SPLINE_H

#include <stdbool.h>
#include "box2d/box2d.h"

#define VELI_SPLINE_MAX_SAMPLES 64

// Number of output points for a contour, or 0 if the arguments are invalid
// (fewer than 2 points, or 3 when closed; samples outside 1..64).
// Open contours include the last control point. Closed contours omit the
// repeated first point.
int veli_spline_count(int points, bool closed, int samples_per_segment);

// Samples a centripetal Catmull-Rom spline through the control points.
// It passes through every control point and never overshoots or forms cusps
// on unevenly spaced points. A control point whose corner entry is true is
// a sharp corner. corner may be NULL. Returns the number of points written,
// or 0 if the input is invalid, controls are closer than 1 mm, or out is
// too small.
int veli_spline_sample(const b2Vec2 *points, const bool *corner, int count,
                       bool closed, int samples_per_segment,
                       b2Vec2 *out, int out_capacity);

#endif
