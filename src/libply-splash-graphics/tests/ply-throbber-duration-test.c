/* ply-throbber-duration-test.c - tests ply_throbber_set_duration ()
 *
 * Copyright (C) 2026 Maxime Allanic <7780671+maximeallanic@users.noreply.github.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 */
#include "config.h"

#include <stdio.h>

/* The frame computation is static: test it from inside the translation unit. */
#include "ply-throbber.c"

#define NUMBER_OF_FRAMES 45

static int failures;

static void
expect_frame (ply_throbber_t *throbber,
              double          time,
              int             low,
              int             high)
{
        int frame_number;

        frame_number = ply_throbber_get_frame_number_at_time (throbber, NUMBER_OF_FRAMES, time);

        if (frame_number < low || frame_number > high) {
                fprintf (stderr, "FAIL: at %.3f s frame %d, expected %d..%d (duration %.2f)\n",
                         time, frame_number, low, high, throbber->duration);
                failures++;
        }
}

int
main (void)
{
        ply_throbber_t *throbber;

        throbber = ply_throbber_new ("/nonexistent", "throbber-");

        /* Stock behaviour: 2.0 s per loop */
        if (throbber->duration != 2.0) {
                fprintf (stderr, "FAIL: default duration %.3f, expected 2.0\n", throbber->duration);
                failures++;
        }
        expect_frame (throbber, 0.75, 16, 16);
        expect_frame (throbber, 1.0, 22, 22);

        ply_throbber_set_duration (throbber, 1.5);
        expect_frame (throbber, 0.0, 0, 0);
        expect_frame (throbber, 0.75, 22, 23);
        expect_frame (throbber, 1.5 + 0.75, 22, 23);
        expect_frame (throbber, 1.49, NUMBER_OF_FRAMES - 1, NUMBER_OF_FRAMES - 1);

        /* A non-positive duration would divide by zero: it is ignored */
        ply_throbber_set_duration (throbber, 0.0);
        ply_throbber_set_duration (throbber, -1.0);
        if (throbber->duration != 1.5) {
                fprintf (stderr, "FAIL: duration %.3f after invalid values, expected 1.5\n",
                         throbber->duration);
                failures++;
        }

        ply_throbber_free (throbber);

        if (failures == 0)
                printf ("PASS: ply-throbber-duration\n");

        return failures == 0 ? 0 : 1;
}
