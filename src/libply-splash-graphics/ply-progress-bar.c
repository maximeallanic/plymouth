/* progress_bar.c - boot progress_bar
 *
 * Copyright (C) 2008, 2019 Red Hat, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 * 02111-1307, USA.
 *
 * Written by: Ray Strode <rstrode@redhat.com>
 *             Will Woods <wwoods@redhat.com>
 *             Hans de Goede <hdegoede@redhat.com>
 */

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <values.h>
#include <unistd.h>
#include <wchar.h>

#include "ply-progress-bar.h"
#include "ply-event-loop.h"
#include "ply-array.h"
#include "ply-logger.h"
#include "ply-pixel-buffer.h"
#include "ply-pixel-display.h"
#include "ply-image.h"
#include "ply-utils.h"

struct _ply_progress_bar
{
        ply_pixel_display_t *display;
        ply_rectangle_t      area;

        uint32_t             fg_color;
        uint32_t             bg_color;
        double               fraction_done;

        uint32_t             is_hidden : 1;
        uint32_t             has_rounded_ends : 1;
};

/* Sub-rows sampled per device row to anti-alias the round ends */
#define ROUNDED_END_SAMPLES_PER_ROW 4

ply_progress_bar_t *
ply_progress_bar_new (void)
{
        ply_progress_bar_t *progress_bar;

        progress_bar = calloc (1, sizeof(ply_progress_bar_t));

        progress_bar->is_hidden = true;
        progress_bar->fg_color = 0xffffffff; /* Solid white */
        progress_bar->bg_color = 0x01000000; /* Transparent */
        progress_bar->fraction_done = 0.0;
        progress_bar->has_rounded_ends = false;

        return progress_bar;
}

void
ply_progress_bar_free (ply_progress_bar_t *progress_bar)
{
        if (progress_bar == NULL)
                return;
        free (progress_bar);
}

/* Fraction of the device pixel (column, row) inside a bar of width x height
 * device pixels whose ends are half circles of the given radius.
 */
static double
get_rounded_end_coverage (long   width,
                          long   height,
                          double radius,
                          long   column,
                          long   row)
{
        double coverage = 0.0;
        int sample;

        for (sample = 0; sample < ROUNDED_END_SAMPLES_PER_ROW; sample++) {
                double y, half_chord, left, right, overlap;

                y = row + (sample + 0.5) / ROUNDED_END_SAMPLES_PER_ROW - height / 2.0;
                if (fabs (y) >= radius)
                        continue;

                half_chord = sqrt (radius * radius - y * y);
                left = radius - half_chord;
                right = width - radius + half_chord;

                overlap = MIN (column + 1, right) - MAX (column, left);
                if (overlap > 0.0)
                        coverage += overlap;
        }

        return coverage / ROUNDED_END_SAMPLES_PER_ROW;
}

/* Fills columns [start, end) of the given rows of the bar at device position
 * (x, y), indicator colour left of cut and track colour from cut on. The
 * buffer must be at device scale 1.
 */
static void
fill_device_span (ply_progress_bar_t *progress_bar,
                  ply_pixel_buffer_t *buffer,
                  long                x,
                  long                y,
                  long                start,
                  long                end,
                  long                row,
                  long                rows,
                  long                cut,
                  double              opacity)
{
        ply_rectangle_t fill_area;
        long split;

        split = CLAMP (cut, start, end);

        fill_area.x = x;
        fill_area.y = y + row;
        fill_area.height = rows;

        if (split > start) {
                fill_area.width = split - start;
                fill_area.x += start;
                ply_pixel_buffer_fill_with_hex_color_at_opacity (buffer, &fill_area,
                                                                 progress_bar->fg_color,
                                                                 opacity);
                fill_area.x -= start;
        }

        if (end > split) {
                fill_area.width = end - split;
                fill_area.x += split;
                ply_pixel_buffer_fill_with_hex_color_at_opacity (buffer, &fill_area,
                                                                 progress_bar->bg_color,
                                                                 opacity);
        }
}

static void
draw_rounded_bar (ply_progress_bar_t *progress_bar,
                  ply_pixel_buffer_t *buffer)
{
        long x, y, width, height, cut, end_width, row, column;
        double radius, fraction;
        int scale;

        /* The round ends are computed in device pixels so that they stay round
         * at any device scale. The fill functions take logical pixels: switch
         * the buffer to scale 1 while drawing. Its clip areas are kept in device
         * pixels and stay valid.
         */
        scale = ply_pixel_buffer_get_device_scale (buffer);
        x = progress_bar->area.x * scale;
        y = progress_bar->area.y * scale;
        width = progress_bar->area.width * scale;
        height = progress_bar->area.height * scale;

        if (width <= 0 || height <= 0)
                return;

        fraction = CLAMP (progress_bar->fraction_done, 0.0, 1.0);
        cut = width * fraction;
        radius = MIN (width, height) / 2.0;
        end_width = MIN ((long) ceil (radius), width / 2);

        ply_pixel_buffer_set_device_scale (buffer, 1);

        /* Between the ends every row is fully covered */
        if (width - end_width > end_width)
                fill_device_span (progress_bar, buffer, x, y,
                                  end_width, width - end_width,
                                  0, height, cut, 1.0);

        for (row = 0; row < height; row++) {
                for (column = 0; column < width; column++) {
                        double coverage;

                        if (column == end_width && width - end_width > end_width)
                                column = width - end_width;

                        coverage = get_rounded_end_coverage (width, height, radius,
                                                             column, row);
                        if (coverage <= 0.0)
                                continue;

                        fill_device_span (progress_bar, buffer, x, y,
                                          column, column + 1,
                                          row, 1, cut, coverage);
                }
        }

        ply_pixel_buffer_set_device_scale (buffer, scale);
}

void
ply_progress_bar_draw_area (ply_progress_bar_t *progress_bar,
                            ply_pixel_buffer_t *buffer,
                            long                x,
                            long                y,
                            unsigned long       width,
                            unsigned long       height)
{
        ply_rectangle_t fill_area;

        if (progress_bar->is_hidden)
                return;

        /* Note we ignore the passed in area / rectangle to update,
         * since ply_pixel_display_draw_area() already pushes it to
         * the buffer's clip_area list.
         */

        if (progress_bar->has_rounded_ends) {
                draw_rounded_bar (progress_bar, buffer);
                return;
        }

        fill_area = progress_bar->area;
        fill_area.width = progress_bar->area.width * progress_bar->fraction_done;
        ply_pixel_buffer_fill_with_hex_color (buffer, &fill_area, progress_bar->fg_color);

        fill_area.x = fill_area.x + fill_area.width;
        fill_area.width = progress_bar->area.width - fill_area.width;
        ply_pixel_buffer_fill_with_hex_color (buffer, &fill_area, progress_bar->bg_color);
}

void
ply_progress_bar_draw (ply_progress_bar_t *progress_bar)
{
        if (progress_bar->is_hidden)
                return;

        ply_pixel_display_draw_area (progress_bar->display,
                                     progress_bar->area.x,
                                     progress_bar->area.y,
                                     progress_bar->area.width,
                                     progress_bar->area.height);
}

void
ply_progress_bar_show (ply_progress_bar_t  *progress_bar,
                       ply_pixel_display_t *display,
                       long                 x,
                       long                 y,
                       unsigned long        width,
                       unsigned long        height)
{
        assert (progress_bar != NULL);

        progress_bar->display = display;
        progress_bar->area.x = x;
        progress_bar->area.y = y;
        progress_bar->area.height = height;
        progress_bar->area.width = width;

        progress_bar->is_hidden = false;
        ply_progress_bar_draw (progress_bar);
}

void
ply_progress_bar_hide (ply_progress_bar_t *progress_bar)
{
        if (progress_bar->is_hidden)
                return;

        progress_bar->is_hidden = true;
        ply_pixel_display_draw_area (progress_bar->display,
                                     progress_bar->area.x, progress_bar->area.y,
                                     progress_bar->area.width, progress_bar->area.height);

        progress_bar->display = NULL;
}

bool
ply_progress_bar_is_hidden (ply_progress_bar_t *progress_bar)
{
        return progress_bar->is_hidden;
}

long
ply_progress_bar_get_width (ply_progress_bar_t *progress_bar)
{
        return progress_bar->area.width;
}

long
ply_progress_bar_get_height (ply_progress_bar_t *progress_bar)
{
        return progress_bar->area.height;
}

void
ply_progress_bar_set_fraction_done (ply_progress_bar_t *progress_bar,
                                    double              fraction_done)
{
        progress_bar->fraction_done = fraction_done;
        ply_progress_bar_draw (progress_bar);
}

double
ply_progress_bar_get_fraction_done (ply_progress_bar_t *progress_bar)
{
        return progress_bar->fraction_done;
}

void
ply_progress_bar_set_colors (ply_progress_bar_t *progress_bar,
                             uint32_t            fg_color,
                             uint32_t            bg_color)
{
        progress_bar->fg_color = fg_color;
        progress_bar->bg_color = bg_color;
        ply_progress_bar_draw (progress_bar);
}

void
ply_progress_bar_set_rounded_ends (ply_progress_bar_t *progress_bar,
                                   bool                rounded)
{
        progress_bar->has_rounded_ends = rounded;
        ply_progress_bar_draw (progress_bar);
}

