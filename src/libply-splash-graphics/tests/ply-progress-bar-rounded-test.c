/* ply-progress-bar-rounded-test.c - tests ply_progress_bar_set_rounded_ends ()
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

/* The bar has no public way to be placed without a display: set its area
 * from inside the translation unit.
 */
#include "ply-progress-bar.c"

#define TRACK_COLOR      0x3c4043
#define INDICATOR_COLOR  0x5f6368
#define TRACK_PIXEL      0xff3c4043
#define INDICATOR_PIXEL  0xff5f6368
#define BACKGROUND_PIXEL 0x00000000

static int failures;

static ply_progress_bar_t *
create_bar (long          x,
            long          y,
            unsigned long width,
            unsigned long height,
            bool          rounded)
{
        ply_progress_bar_t *bar;

        bar = ply_progress_bar_new ();
        ply_progress_bar_set_colors (bar, INDICATOR_COLOR, TRACK_COLOR);
        ply_progress_bar_set_fraction_done (bar, 0.5);
        ply_progress_bar_set_rounded_ends (bar, rounded);
        bar->area.x = x;
        bar->area.y = y;
        bar->area.width = width;
        bar->area.height = height;
        bar->is_hidden = false;

        return bar;
}

static uint32_t
get_pixel (ply_pixel_buffer_t *buffer,
           int                 x,
           int                 y)
{
        unsigned long device_width;

        device_width = ply_pixel_buffer_get_width (buffer) * ply_pixel_buffer_get_device_scale (buffer);

        return ply_pixel_buffer_get_argb32_data (buffer)[y * device_width + x];
}

static void
expect_pixel (ply_pixel_buffer_t *buffer,
              const char         *what,
              int                 x,
              int                 y,
              uint32_t            expected)
{
        uint32_t pixel = get_pixel (buffer, x, y);

        if (pixel != expected) {
                fprintf (stderr, "FAIL: %s: pixel (%d, %d) is 0x%08x, expected 0x%08x\n",
                         what, x, y, pixel, expected);
                failures++;
        }
}

static void
expect_partial (ply_pixel_buffer_t *buffer,
                const char         *what,
                int                 x,
                int                 y)
{
        uint32_t alpha = get_pixel (buffer, x, y) >> 24;

        if (alpha == 0 || alpha == 0xff) {
                fprintf (stderr, "FAIL: %s: pixel (%d, %d) alpha %u, expected 0 < alpha < 255\n",
                         what, x, y, alpha);
                failures++;
        }
}

static void
test_rounded_scale_1 (void)
{
        ply_pixel_buffer_t *buffer;
        ply_progress_bar_t *bar;

        buffer = ply_pixel_buffer_new (277, 10);
        bar = create_bar (0, 0, 277, 10, true);
        ply_progress_bar_draw_area (bar, buffer, 0, 0, 277, 10);

        expect_pixel (buffer, "rounded corner", 0, 0, BACKGROUND_PIXEL);
        expect_pixel (buffer, "rounded corner", 276, 9, BACKGROUND_PIXEL);
        expect_partial (buffer, "rounded left end", 0, 5);
        expect_pixel (buffer, "rounded indicator", 137, 5, INDICATOR_PIXEL);
        expect_pixel (buffer, "rounded track", 138, 5, TRACK_PIXEL);
        expect_pixel (buffer, "rounded track", 275, 5, TRACK_PIXEL);
        expect_partial (buffer, "rounded right end", 276, 5);

        ply_progress_bar_free (bar);
        ply_pixel_buffer_free (buffer);
}

static void
test_rounded_scale_2 (void)
{
        ply_pixel_buffer_t *buffer;
        ply_progress_bar_t *bar;
        ply_rectangle_t clip = { 0, 0, 100, 14 };

        /* 283 x 14 logical pixels; the bar at (3, 2) starts at device (6, 4) */
        buffer = ply_pixel_buffer_new (566, 28);
        ply_pixel_buffer_set_device_scale (buffer, 2);
        bar = create_bar (3, 2, 277, 10, true);
        ply_progress_bar_draw_area (bar, buffer, 0, 0, 283, 14);

        expect_pixel (buffer, "scale 2 corner", 6, 4, BACKGROUND_PIXEL);
        /* At scale 1 upscaled, device (10, 4) would be covered: the circle is
         * drawn in device pixels */
        expect_pixel (buffer, "scale 2 corner", 10, 4, BACKGROUND_PIXEL);
        expect_partial (buffer, "scale 2 left end", 6, 14);
        expect_pixel (buffer, "scale 2 indicator", 6 + 276, 14, INDICATOR_PIXEL);
        expect_pixel (buffer, "scale 2 track", 6 + 277, 14, TRACK_PIXEL);
        expect_pixel (buffer, "scale 2 track", 6 + 552, 14, TRACK_PIXEL);
        expect_partial (buffer, "scale 2 right end", 6 + 553, 14);

        if (ply_pixel_buffer_get_device_scale (buffer) != 2 ||
            ply_pixel_buffer_get_width (buffer) != 283 ||
            ply_pixel_buffer_get_height (buffer) != 14) {
                fprintf (stderr, "FAIL: buffer scale or logical size changed by drawing\n");
                failures++;
        }

        ply_pixel_buffer_free (buffer);

        /* The clip area of the caller still applies */
        buffer = ply_pixel_buffer_new (566, 28);
        ply_pixel_buffer_set_device_scale (buffer, 2);
        ply_pixel_buffer_push_clip_area (buffer, &clip);
        ply_progress_bar_draw_area (bar, buffer, 0, 0, 100, 14);
        ply_pixel_buffer_pop_clip_area (buffer);

        expect_pixel (buffer, "scale 2 clipped", 6 + 100, 14, INDICATOR_PIXEL);
        expect_pixel (buffer, "scale 2 clipped", 200, 14, BACKGROUND_PIXEL);
        expect_pixel (buffer, "scale 2 clipped", 6 + 400, 14, BACKGROUND_PIXEL);

        ply_progress_bar_free (bar);
        ply_pixel_buffer_free (buffer);
}

static void
test_square_stock (void)
{
        ply_pixel_buffer_t *buffer;
        ply_progress_bar_t *bar;

        buffer = ply_pixel_buffer_new (277, 10);
        bar = create_bar (0, 0, 277, 10, false);
        ply_progress_bar_draw_area (bar, buffer, 0, 0, 277, 10);

        expect_pixel (buffer, "square corner", 0, 0, INDICATOR_PIXEL);
        expect_pixel (buffer, "square left end", 0, 5, INDICATOR_PIXEL);
        expect_pixel (buffer, "square indicator", 137, 5, INDICATOR_PIXEL);
        expect_pixel (buffer, "square track", 138, 5, TRACK_PIXEL);
        expect_pixel (buffer, "square corner", 276, 9, TRACK_PIXEL);

        ply_progress_bar_free (bar);
        ply_pixel_buffer_free (buffer);
}

int
main (void)
{
        test_rounded_scale_1 ();
        test_rounded_scale_2 ();
        test_square_stock ();

        if (failures == 0)
                printf ("PASS: ply-progress-bar-rounded\n");

        return failures == 0 ? 0 : 1;
}
