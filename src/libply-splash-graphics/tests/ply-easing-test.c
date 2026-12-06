/* ply-easing-test.c - tests ply_easing_apply ()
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
#include <stdio.h>

#include "ply-easing.h"

static int failures;

static void
expect_near (const char *what,
             double      value,
             double      expected,
             double      tolerance)
{
        if (fabs (value - expected) > tolerance) {
                printf ("FAIL %s: %.4f, expected %.4f\n", what, value, expected);
                failures++;
        }
}

int
main (void)
{
        ply_easing_t curves[] = {
                PLY_EASING_LINEAR, PLY_EASING_FAST_OUT_SLOW_IN, PLY_EASING_LINEAR_OUT_SLOW_IN,
                PLY_EASING_FAST_OUT_LINEAR_IN, PLY_EASING_ACCELERATE_DECELERATE
        };
        unsigned int c;
        int i;

        for (c = 0; c < sizeof(curves) / sizeof(curves[0]); c++) {
                double previous = 0.0;

                expect_near ("start", ply_easing_apply (curves[c], 0.0), 0.0, 1e-9);
                expect_near ("end", ply_easing_apply (curves[c], 1.0), 1.0, 1e-9);
                expect_near ("clamped below", ply_easing_apply (curves[c], -1.0), 0.0, 1e-9);
                expect_near ("clamped above", ply_easing_apply (curves[c], 2.0), 1.0, 1e-9);
                for (i = 1; i <= 100; i++) {
                        double value = ply_easing_apply (curves[c], i / 100.0);

                        if (value < previous - 1e-9) {
                                printf ("FAIL curve %u goes back at %d %%\n", c, i);
                                failures++;
                        }
                        previous = value;
                }
        }

        /* Halfway values of the Material curves, found by sampling the bezier
         * at 2,000,000 points (not by bisection), and Android's default
         * interpolator at a quarter.
         */
        expect_near ("fast out slow in, half", ply_easing_apply (PLY_EASING_FAST_OUT_SLOW_IN, 0.5), 0.7756, 1e-3);
        expect_near ("linear out slow in, half", ply_easing_apply (PLY_EASING_LINEAR_OUT_SLOW_IN, 0.5), 0.8392, 1e-3);
        expect_near ("fast out linear in, half", ply_easing_apply (PLY_EASING_FAST_OUT_LINEAR_IN, 0.5), 0.3248, 1e-3);
        expect_near ("accelerate decelerate, quarter", ply_easing_apply (PLY_EASING_ACCELERATE_DECELERATE, 0.25),
                     (1.0 - cos (M_PI / 4.0)) / 2.0, 1e-9);

        if (failures == 0)
                printf ("ply-easing: OK\n");

        return failures == 0 ? 0 : 1;
}
