/* ply-easing.c - Material and Android easing curves
 *
 * Copyright (C) 2026 Maxime Allanic <7780671+maximeallanic@users.noreply.github.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 */
#include "config.h"

#include <math.h>

#include "ply-easing.h"

static double
bezier_coordinate (double p1,
                   double p2,
                   double t)
{
        double u = 1.0 - t;

        return 3.0 * u * u * t * p1 + 3.0 * u * t * t * p2 + t * t * t;
}

/* y of the curve from (0, 0) to (1, 1) through (x1, y1) and (x2, y2) where its
 * x is the given one; x grows with t for these curves, so bisect.
 */
static double
cubic_bezier (double x1,
              double y1,
              double x2,
              double y2,
              double x)
{
        double low = 0.0, high = 1.0, t = x;
        int i;

        for (i = 0; i < 50; i++) {
                t = (low + high) / 2.0;
                if (bezier_coordinate (x1, x2, t) < x)
                        low = t;
                else
                        high = t;
        }

        return bezier_coordinate (y1, y2, t);
}

double
ply_easing_apply (ply_easing_t easing,
                  double       fraction)
{
        if (fraction <= 0.0)
                return 0.0;
        if (fraction >= 1.0)
                return 1.0;

        switch (easing) {
        case PLY_EASING_FAST_OUT_SLOW_IN:
                return cubic_bezier (0.4, 0.0, 0.2, 1.0, fraction);
        case PLY_EASING_LINEAR_OUT_SLOW_IN:
                return cubic_bezier (0.0, 0.0, 0.2, 1.0, fraction);
        case PLY_EASING_FAST_OUT_LINEAR_IN:
                return cubic_bezier (0.4, 0.0, 1.0, 1.0, fraction);
        case PLY_EASING_ACCELERATE_DECELERATE:
                return cos ((fraction + 1.0) * M_PI) / 2.0 + 0.5;
        case PLY_EASING_LINEAR:
        default:
                return fraction;
        }
}
