/* ply-entry-animation-test.c - tests the bullet animations of ply-entry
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

/* The animation helpers and the entry's fields are private: include the
 * translation unit. No event loop and no display: time is passed in.
 */
#include "ply-entry.c"

static int failures;

static void
expect (const char *what,
        double      value,
        double      expected,
        double      tolerance)
{
        if (fabs (value - expected) > tolerance) {
                printf ("FAIL %s: %.4f, expected %.4f\n", what, value, expected);
                failures++;
        }
}

static ply_entry_t *
animated_entry (void)
{
        ply_entry_t *entry = calloc (1, sizeof(ply_entry_t));

        entry->is_password = true;
        entry->is_animated = true;
        entry->is_hidden = false;
        entry->text = strdup ("");

        return entry;
}

static double
factor (ply_entry_t *entry,
        int          index,
        double       now)
{
        return get_dot_size_factor (&entry->dots[index], now);
}

int
main (void)
{
        ply_entry_t *entry = animated_entry ();
        double duration;
        int i;

        /* A typed bullet grows to 1.5 in 160 ms, then settles at 1 at 320 ms. */
        set_bullet_count_at (entry, 1, 10.0);
        expect ("new bullet, start", factor (entry, 0, 10.0), 0.0, 1e-9);
        expect ("new bullet, 160 ms", factor (entry, 0, 10.160), 1.5, 1e-9);
        expect ("new bullet, 240 ms", factor (entry, 0, 10.240), 1.25, 1e-9);
        expect ("new bullet, 320 ms", factor (entry, 0, 10.320), 1.0, 1e-9);
        expect ("animating at 300 ms", entry_is_animating (entry, 10.300), 1, 0);
        expect ("still at 320 ms", entry_is_animating (entry, 10.320), 0, 0);

        /* Backspace: the bullet shrinks to nothing in 160 ms and keeps its slot. */
        set_bullet_count_at (entry, 0, 11.0);
        expect ("count after backspace", entry->number_of_bullets, 0, 0);
        expect ("slot kept", entry->number_of_dots, 1, 0);
        expect ("removed bullet, start", factor (entry, 0, 11.0), 1.0, 1e-9);
        expect ("removed bullet, 160 ms", factor (entry, 0, 11.160), 0.0, 1e-9);
        settle_dots (entry, 11.100);
        expect ("slot kept while shrinking", entry->number_of_dots, 1, 0);
        settle_dots (entry, 11.200);
        expect ("slot dropped once gone", entry->number_of_dots, 0, 0);

        /* Retyping over a bullet being removed starts from its current size. */
        set_bullet_count_at (entry, 1, 12.0);
        set_bullet_count_at (entry, 1, 12.320);
        settle_dots (entry, 12.320);
        set_bullet_count_at (entry, 0, 13.0);
        {
                double half_gone = factor (entry, 0, 13.080);

                set_bullet_count_at (entry, 1, 13.080);
                expect ("regrows from its size", factor (entry, 0, 13.080), half_gone, 1e-9);
                expect ("one slot", entry->number_of_dots, 1, 0);
        }

        /* Reset of 6 bullets: both ends first, 40 ms apart, middle last. */
        set_bullet_count_at (entry, 6, 20.0);
        settle_dots (entry, 21.0);
        duration = reset_at (entry, 21.0);
        expect ("reset count", entry->number_of_bullets, 0, 0);
        expect ("delay of bullet 0", entry->dots[0].start - 21.0, 0.0, 1e-9);
        expect ("delay of bullet 5", entry->dots[5].start - 21.0, 0.040, 1e-9);
        expect ("delay of bullet 1", entry->dots[1].start - 21.0, 0.080, 1e-9);
        expect ("delay of bullet 4", entry->dots[4].start - 21.0, 0.120, 1e-9);
        expect ("delay of bullet 2", entry->dots[2].start - 21.0, 0.160, 1e-9);
        expect ("delay of bullet 3", entry->dots[3].start - 21.0, 0.200, 1e-9);
        expect ("reset duration", duration, 0.200 + 0.160, 1e-9);
        expect ("middle still full at 150 ms", factor (entry, 3, 21.150), 1.0, 1e-9);
        settle_dots (entry, 21.300);
        expect ("row kept until all are gone", entry->number_of_dots, 6, 0);
        settle_dots (entry, 21.400);
        expect ("row dropped after", entry->number_of_dots, 0, 0);

        /* Long rows: delays never exceed 200 ms. */
        for (i = 0; i < 40; i++) {
                if (get_reset_delay (i, 40) > RESET_MAX_DELAY + 1e-9) {
                        printf ("FAIL delay of %d of 40\n", i);
                        failures++;
                }
        }

        /* Not animated: counts change at once, nothing kept. */
        entry->is_animated = false;
        set_bullet_count_at (entry, 3, 30.0);
        expect ("plain count", entry->number_of_dots, 3, 0);
        expect ("plain bullet is full", factor (entry, 2, 30.0), 1.0, 1e-9);
        set_bullet_count_at (entry, 1, 30.0);
        expect ("plain removal", entry->number_of_dots, 1, 0);
        expect ("plain reset takes no time", reset_at (entry, 30.0), 0.0, 1e-9);

        free (entry->dots);
        free (entry->text);
        free (entry);

        if (failures == 0)
                printf ("ply-entry animation: OK\n");

        return failures == 0 ? 0 : 1;
}
