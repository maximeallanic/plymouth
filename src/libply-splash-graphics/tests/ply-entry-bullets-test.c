/* ply-entry-bullets-test.c - tests how many bullets ply-entry fits and where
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

/* The helpers are static: include the translation unit. */
#include "ply-entry.c"

/* The hp theme at 133 %: 287 px field, 25 px bullet cell. */
#define FIELD_WIDTH  287
#define BULLET_WIDTH 25

static int failures;

static void
expect (const char *what,
        double      value,
        double      expected)
{
        if (fabs (value - expected) > 1e-9) {
                printf ("FAIL %s: %.3f, expected %.3f\n", what, value, expected);
                failures++;
        }
}

int
main (void)
{
        int max = get_bullet_capacity (FIELD_WIDTH, BULLET_WIDTH);
        double row_end = BULLET_WIDTH / 2.0 + max * BULLET_WIDTH;
        int count, i;

        /* The row starts half a bullet in and ends at least half a bullet before
         * the field's edge: 10 cells, not the 11 that end past the edge.
         */
        expect ("capacity", max, 10);
        expect ("room after the row", FIELD_WIDTH - row_end >= BULLET_WIDTH / 2.0, 1);
        expect ("capacity of a field narrower than two bullets", get_bullet_capacity (30, BULLET_WIDTH), 1);

        /* While they fit: full size, one bullet width apart. */
        expect ("scale of 10", get_bullet_scale (10, max), 1.0);
        expect ("first of 4", get_bullet_offset (0, 4, max, BULLET_WIDTH), 12.5);
        expect ("last of 4", get_bullet_offset (3, 4, max, BULLET_WIDTH), 12.5 + 3 * 25);

        /* Past that: smaller bullets, same row, different after every key. */
        for (count = max + 1; count <= 200; count++) {
                double scale = get_bullet_scale (count, max);
                double last = get_bullet_offset (count - 1, count, max, BULLET_WIDTH);
                char what[64];

                snprintf (what, sizeof (what), "end of the row of %d", count);
                expect (what, last + BULLET_WIDTH * scale, row_end);
                snprintf (what, sizeof (what), "first of %d", count);
                expect (what, get_bullet_offset (0, count, max, BULLET_WIDTH), 12.5);

                if (scale >= get_bullet_scale (count - 1, max)) {
                        printf ("FAIL %d bullets not smaller than %d\n", count, count - 1);
                        failures++;
                }

                for (i = 1; i < count; i++) {
                        if (get_bullet_offset (i, count, max, BULLET_WIDTH) <=
                            get_bullet_offset (i - 1, count, max, BULLET_WIDTH)) {
                                printf ("FAIL bullets %d and %d of %d not in order\n", i - 1, i, count);
                                failures++;
                        }
                }
        }

        if (failures == 0)
                printf ("ply-entry bullets: OK\n");

        return failures == 0 ? 0 : 1;
}
