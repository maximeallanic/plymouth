/* entry.c - boot entry
 *
 * Copyright (C) 2007, 2008 Red Hat, Inc.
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

#include "ply-entry.h"
#include "ply-easing.h"
#include "ply-event-loop.h"
#include "ply-array.h"
#include "ply-label.h"
#include "ply-logger.h"
#include "ply-image.h"
#include "ply-pixel-buffer.h"
#include "ply-pixel-display.h"
#include "ply-utils.h"

#include <linux/kd.h>

#ifndef FRAMES_PER_SECOND
#define FRAMES_PER_SECOND 30
#endif

/* Bullet animations of an animated entry, from Android's keyguard
 * PasswordTextView: a new bullet grows to 1.5 times its size in half of
 * 320 ms, then settles; a removed one shrinks away in 160 ms (less when it was
 * smaller); a reset removes them from both ends towards the middle, 40 ms
 * apart, never more than 200 ms late.
 */
#define ANIMATION_FRAMES_PER_SECOND 60
#define DOT_APPEAR_DURATION         0.320
#define DOT_OVERSHOOT_FACTOR        1.5
#define DOT_DISAPPEAR_DURATION      0.160
#define RESET_DELAY_PER_ELEMENT     0.040
#define RESET_MAX_DELAY             0.200

typedef enum
{
        DOT_STEADY,
        DOT_APPEARING,
        DOT_DISAPPEARING
} dot_phase_t;

typedef struct
{
        dot_phase_t phase;
        double      start; /* when the phase starts, a reset delay included */
        double      from;  /* size factor at the start */
} dot_t;

struct _ply_entry
{
        ply_event_loop_t    *loop;

        ply_pixel_display_t *display;
        ply_rectangle_t      area;
        ply_image_t         *text_field_image;
        ply_image_t         *bullet_image;
        ply_label_t         *label;

        char                *text;
        int                  number_of_bullets;
        int                  max_number_of_visible_bullets;

        /* Animated entries: one dot per bullet, then the bullets being removed */
        dot_t               *dots;
        int                  number_of_dots;
        ply_pixel_buffer_t  *dot_buffer; /* the visible part of bullet.png */
        ply_rectangle_t      dot_area;   /* where it sits in bullet.png */

        uint32_t             is_hidden : 1;
        uint32_t             is_password : 1;
        uint32_t             is_animated : 1;
        uint32_t             timeout_is_pending : 1;
};

static void on_animation_timeout (ply_entry_t *entry);

ply_entry_t *
ply_entry_new (const char *image_dir)
{
        ply_entry_t *entry;
        char *image_path;

        assert (image_dir != NULL);

        entry = calloc (1, sizeof(ply_entry_t));

        image_path = NULL;
        asprintf (&image_path, "%s/entry.png", image_dir);
        entry->text_field_image = ply_image_new (image_path);
        free (image_path);

        image_path = NULL;
        asprintf (&image_path, "%s/bullet.png", image_dir);
        entry->bullet_image = ply_image_new (image_path);
        free (image_path);
        entry->label = ply_label_new ();
        ply_label_set_color (entry->label, 0, 0, 0, 1);

        entry->number_of_bullets = 0;
        entry->text = strdup ("");

        entry->is_hidden = true;
        entry->is_password = true;

        return entry;
}

void
ply_entry_free (ply_entry_t *entry)
{
        if (entry == NULL)
                return;
        ply_image_free (entry->text_field_image);
        if (entry->timeout_is_pending)
                ply_event_loop_stop_watching_for_timeout (entry->loop,
                                                          (ply_event_loop_timeout_handler_t) on_animation_timeout,
                                                          entry);
        ply_image_free (entry->bullet_image);
        ply_pixel_buffer_free (entry->dot_buffer);
        ply_label_free (entry->label);
        free (entry->dots);
        free (entry->text);

        free (entry);
}

/* How many bullets fit at full size: the row starts half a bullet in, keep at
 * least as much room at its end.
 */
static int
get_bullet_capacity (long text_field_width,
                     long bullet_width)
{
        return MAX ((text_field_width - bullet_width) / bullet_width, 1);
}

static int
get_max_number_of_visible_bullets (ply_entry_t *entry)
{
        return get_bullet_capacity (ply_image_get_width (entry->text_field_image),
                                    ply_image_get_width (entry->bullet_image));
}

/* Bullets drawn at their size while they fit. Past that they shrink, spacing
 * included, so the row keeps the length of a full field, the bullets stay
 * apart and every key press still changes the row.
 */
static double
get_bullet_scale (int count,
                  int max_visible)
{
        if (count <= max_visible)
                return 1.0;

        return (double) max_visible / count;
}

/* Size of a dot relative to the bullet image at time now. */
static double
get_dot_size_factor (const dot_t *dot,
                     double       now)
{
        double elapsed = now - dot->start;
        double half = DOT_APPEAR_DURATION / 2.0;
        double duration;

        switch (dot->phase) {
        case DOT_APPEARING:
                if (elapsed < half)
                        return dot->from + (DOT_OVERSHOOT_FACTOR - dot->from) *
                               ply_easing_apply (PLY_EASING_LINEAR_OUT_SLOW_IN, elapsed / half);
                return DOT_OVERSHOOT_FACTOR + (1.0 - DOT_OVERSHOOT_FACTOR) *
                       ply_easing_apply (PLY_EASING_ACCELERATE_DECELERATE, (elapsed - half) / half);
        case DOT_DISAPPEARING:
                if (elapsed <= 0.0)
                        return dot->from;
                duration = DOT_DISAPPEAR_DURATION * MIN (dot->from, 1.0);
                if (duration <= 0.0)
                        return 0.0;
                return dot->from * (1.0 - ply_easing_apply (PLY_EASING_FAST_OUT_LINEAR_IN, elapsed / duration));
        case DOT_STEADY:
        default:
                return 1.0;
        }
}

static bool
dot_is_animating (const dot_t *dot,
                  double       now)
{
        switch (dot->phase) {
        case DOT_APPEARING:
                return now - dot->start < DOT_APPEAR_DURATION;
        case DOT_DISAPPEARING:
                return get_dot_size_factor (dot, now) > 0.0;
        case DOT_STEADY:
        default:
                return false;
        }
}

/* Delay before bullet index of count starts to go in a reset: both ends
 * first, the middle last.
 */
static double
get_reset_delay (int index,
                 int count)
{
        int delay_index;

        if (index < (count + 1) / 2)
                delay_index = 2 * index;
        else
                delay_index = 2 * (count - 1 - index) + 1;

        return MIN (delay_index * RESET_DELAY_PER_ELEMENT, RESET_MAX_DELAY);
}

/* Distance from the field's left edge to the left edge of bullet index. */
static double
get_bullet_offset (int  index,
                   int  count,
                   int  max_visible,
                   long bullet_width)
{
        return bullet_width / 2.0 + index * bullet_width * get_bullet_scale (count, max_visible);
}

/* The animations scale the dot about its own centre: keep the visible part of
 * bullet.png (alpha > 0) and where it sits.
 */
static void
load_dot (ply_entry_t *entry)
{
        ply_pixel_buffer_t *bullet_buffer = ply_image_get_buffer (entry->bullet_image);
        uint32_t *bullet_data = ply_pixel_buffer_get_argb32_data (bullet_buffer);
        uint32_t *dot_data;
        long width = ply_pixel_buffer_get_width (bullet_buffer);
        long height = ply_pixel_buffer_get_height (bullet_buffer);
        long left = width, top = height, right = -1, bottom = -1;
        long x, y;

        for (y = 0; y < height; y++) {
                for (x = 0; x < width; x++) {
                        if ((bullet_data[y * width + x] >> 24) == 0)
                                continue;
                        left = MIN (left, x);
                        right = MAX (right, x);
                        top = MIN (top, y);
                        bottom = MAX (bottom, y);
                }
        }

        if (right < 0) {
                left = top = 0;
                right = width - 1;
                bottom = height - 1;
        }

        entry->dot_area.x = left;
        entry->dot_area.y = top;
        entry->dot_area.width = right - left + 1;
        entry->dot_area.height = bottom - top + 1;

        ply_pixel_buffer_free (entry->dot_buffer);
        entry->dot_buffer = ply_pixel_buffer_new (entry->dot_area.width, entry->dot_area.height);
        dot_data = ply_pixel_buffer_get_argb32_data (entry->dot_buffer);
        for (y = 0; y < (long) entry->dot_area.height; y++)
                memcpy (dot_data + y * entry->dot_area.width,
                        bullet_data + (top + y) * width + left,
                        entry->dot_area.width * sizeof(uint32_t));
}

bool
ply_entry_load (ply_entry_t *entry)
{
        if (!ply_image_load (entry->text_field_image))
                return false;

        if (!ply_image_load (entry->bullet_image))
                return false;

        entry->area.width = ply_image_get_width (entry->text_field_image);
        entry->area.height = ply_image_get_height (entry->text_field_image);

        entry->max_number_of_visible_bullets = get_max_number_of_visible_bullets (entry);

        load_dot (entry);

        return true;
}

static void
ply_entry_draw (ply_entry_t *entry)
{
        if (entry->is_hidden)
                return;

        ply_pixel_display_draw_area (entry->display,
                                     entry->area.x,
                                     entry->area.y,
                                     entry->area.width,
                                     entry->area.height);
}

/* The dot of a bullet whose cell starts at cell_x, size factor dot_scale, in a
 * row whose cells are cell_scale times their size, about the dot's centre.
 */
static void
draw_dot (ply_entry_t        *entry,
          ply_pixel_buffer_t *pixel_buffer,
          double              cell_x,
          double              dot_scale,
          double              cell_scale,
          long                cell_height)
{
        ply_pixel_buffer_t *buffer;
        double centre_x, centre_y;
        long width, height;

        width = lround (entry->dot_area.width * dot_scale);
        height = lround (entry->dot_area.height * dot_scale);
        if (width < 1 || height < 1)
                return;

        centre_x = cell_x + (entry->dot_area.x + entry->dot_area.width / 2.0) * cell_scale;
        centre_y = entry->area.y + entry->area.height / 2.0 +
                   (entry->dot_area.y + entry->dot_area.height / 2.0 - cell_height / 2.0) * cell_scale;

        buffer = ply_pixel_buffer_resize (entry->dot_buffer, width, height);
        ply_pixel_buffer_fill_with_buffer (pixel_buffer, buffer,
                                           lround (centre_x - width / 2.0),
                                           lround (centre_y - height / 2.0));
        ply_pixel_buffer_free (buffer);
}

void
ply_entry_draw_area (ply_entry_t        *entry,
                     ply_pixel_buffer_t *pixel_buffer,
                     long                x,
                     long                y,
                     unsigned long       width,
                     unsigned long       height)
{
        ply_rectangle_t bullet_area;
        ply_pixel_buffer_t *bullet_buffer, *text_field_buffer;
        double scale, now;
        int i, count;

        if (entry->is_hidden)
                return;

        text_field_buffer = ply_image_get_buffer (entry->text_field_image);

        ply_pixel_buffer_fill_with_buffer (pixel_buffer,
                                           text_field_buffer,
                                           entry->area.x,
                                           entry->area.y);

        if (entry->is_password) {
                bullet_buffer = ply_image_get_buffer (entry->bullet_image);
                ply_pixel_buffer_get_size (bullet_buffer, &bullet_area);
                now = ply_get_timestamp ();

                /* Bullets being removed keep their place until they are gone */
                count = MAX (entry->number_of_dots, entry->number_of_bullets);
                scale = get_bullet_scale (count, entry->max_number_of_visible_bullets);

                for (i = 0; i < count; i++) {
                        double factor = i < entry->number_of_dots ? get_dot_size_factor (&entry->dots[i], now) : 1.0;
                        double cell_x = entry->area.x + get_bullet_offset (i, count,
                                                                           entry->max_number_of_visible_bullets,
                                                                           bullet_area.width);

                        if (factor == 1.0 && scale == 1.0) {
                                ply_pixel_buffer_fill_with_buffer (pixel_buffer, bullet_buffer,
                                                                   lround (cell_x),
                                                                   lround (entry->area.y + entry->area.height / 2.0 -
                                                                           bullet_area.height / 2.0));
                        } else {
                                draw_dot (entry, pixel_buffer, cell_x, factor * scale, scale,
                                          bullet_area.height);
                        }
                }
        } else {
                ply_label_set_text (entry->label, entry->text);
                ply_label_show (entry->label,
                                NULL,
                                entry->area.x,
                                entry->area.y + entry->area.height / 2
                                - ply_label_get_height (entry->label) / 2);
                ply_label_draw_area (entry->label, pixel_buffer,
                                     entry->area.x, entry->area.y,
                                     entry->area.width, entry->area.height);
        }
}

static bool
entry_is_animating (ply_entry_t *entry,
                    double       now)
{
        int i;

        for (i = 0; i < entry->number_of_dots; i++) {
                if (dot_is_animating (&entry->dots[i], now))
                        return true;
        }

        return false;
}

/* Drop the bullets being removed once all of them are gone, so the row does
 * not move while they shrink; settle the finished appearances.
 */
static void
settle_dots (ply_entry_t *entry,
             double       now)
{
        int i;
        bool removing = false;

        for (i = entry->number_of_bullets; i < entry->number_of_dots; i++)
                removing |= dot_is_animating (&entry->dots[i], now);

        if (!removing)
                entry->number_of_dots = MIN (entry->number_of_dots, entry->number_of_bullets);

        for (i = 0; i < entry->number_of_dots && i < entry->number_of_bullets; i++) {
                if (entry->dots[i].phase == DOT_APPEARING && !dot_is_animating (&entry->dots[i], now))
                        entry->dots[i].phase = DOT_STEADY;
        }
}

static void
schedule_animation (ply_entry_t *entry)
{
        if (entry->timeout_is_pending || entry->loop == NULL || entry->is_hidden)
                return;

        ply_event_loop_watch_for_timeout (entry->loop,
                                          1.0 / ANIMATION_FRAMES_PER_SECOND,
                                          (ply_event_loop_timeout_handler_t) on_animation_timeout,
                                          entry);
        entry->timeout_is_pending = true;
}

static void
on_animation_timeout (ply_entry_t *entry)
{
        double now = ply_get_timestamp ();

        entry->timeout_is_pending = false;
        settle_dots (entry, now);
        ply_entry_draw (entry);

        if (entry_is_animating (entry, now))
                schedule_animation (entry);
}

static void
stop_animation (ply_entry_t *entry)
{
        int i;

        if (entry->timeout_is_pending)
                ply_event_loop_stop_watching_for_timeout (entry->loop,
                                                          (ply_event_loop_timeout_handler_t) on_animation_timeout,
                                                          entry);
        entry->timeout_is_pending = false;

        entry->number_of_dots = MIN (entry->number_of_dots, entry->number_of_bullets);
        for (i = 0; i < entry->number_of_dots; i++)
                entry->dots[i].phase = DOT_STEADY;
}

/* The dot of a bullet, NULL when the memory for its animation state is
 * missing: the caller then shows its bullets without animation.
 */
static dot_t *
get_dot (ply_entry_t *entry,
         int          index)
{
        if (index >= entry->number_of_dots) {
                dot_t *dots = realloc (entry->dots, (index + 1) * sizeof(dot_t));

                if (dots == NULL)
                        return NULL;
                entry->dots = dots;
                while (entry->number_of_dots <= index) {
                        entry->dots[entry->number_of_dots].phase = DOT_STEADY;
                        entry->dots[entry->number_of_dots].start = 0.0;
                        entry->dots[entry->number_of_dots].from = 1.0;
                        entry->number_of_dots++;
                }
        }

        return &entry->dots[index];
}

/* A new bullet grows, from the size of the one being removed in its place if
 * any; a removed one shrinks from its current size.
 */
static void
set_bullet_count_at (ply_entry_t *entry,
                     int          count,
                     double       now)
{
        dot_t *dot;

        if (!entry->is_animated || entry->is_hidden) {
                stop_animation (entry);
                entry->number_of_bullets = count;
                if (count > 0 && get_dot (entry, count - 1) == NULL) {
                        entry->number_of_dots = MIN (entry->number_of_dots, count);
                        return;
                }
                entry->number_of_dots = count;
                return;
        }

        while (entry->number_of_bullets < count) {
                bool reused = entry->number_of_bullets < entry->number_of_dots;

                dot = get_dot (entry, entry->number_of_bullets);
                if (dot == NULL)
                        goto no_memory;
                dot->from = reused ? get_dot_size_factor (dot, now) : 0.0;
                dot->phase = DOT_APPEARING;
                dot->start = now;
                entry->number_of_bullets++;
        }

        while (entry->number_of_bullets > count) {
                entry->number_of_bullets--;
                dot = get_dot (entry, entry->number_of_bullets);
                if (dot == NULL)
                        goto no_memory;
                dot->from = get_dot_size_factor (dot, now);
                dot->phase = DOT_DISAPPEARING;
                dot->start = now;
        }
        return;

no_memory:
        /* No slot for the dot of this bullet: the bullets are shown as they are */
        stop_animation (entry);
        entry->number_of_bullets = count;
        entry->number_of_dots = MIN (entry->number_of_dots, count);
}

void
ply_entry_set_bullet_count (ply_entry_t *entry,
                            int          count)
{
        count = MAX (0, count);
        if (!entry->is_password || entry->number_of_bullets != count) {
                entry->is_password = true;
                set_bullet_count_at (entry, count, ply_get_timestamp ());
                ply_entry_draw (entry);
                schedule_animation (entry);
        }
}

void
ply_entry_set_animated (ply_entry_t *entry,
                        bool         is_animated)
{
        entry->is_animated = is_animated;
        if (!is_animated)
                stop_animation (entry);
}

static double
reset_at (ply_entry_t *entry,
          double       now)
{
        double end = now;
        int i, count = entry->number_of_bullets;

        if (!entry->is_animated || entry->is_hidden) {
                set_bullet_count_at (entry, 0, now);
                return 0.0;
        }

        for (i = 0; i < count; i++) {
                dot_t *dot = get_dot (entry, i);

                if (dot == NULL) {
                        set_bullet_count_at (entry, 0, now);
                        return 0.0;
                }
                dot->from = get_dot_size_factor (dot, now);
                dot->phase = DOT_DISAPPEARING;
                dot->start = now + get_reset_delay (i, count);
                end = MAX (end, dot->start + DOT_DISAPPEAR_DURATION * MIN (dot->from, 1.0));
        }
        for (i = count; i < entry->number_of_dots; i++) {
                dot_t *dot = &entry->dots[i];

                end = MAX (end, MAX (dot->start, now) + DOT_DISAPPEAR_DURATION * MIN (dot->from, 1.0));
        }
        entry->number_of_bullets = 0;

        return end - now;
}

double
ply_entry_animate_reset (ply_entry_t *entry)
{
        double duration;

        entry->is_password = true;
        duration = reset_at (entry, ply_get_timestamp ());
        ply_entry_draw (entry);
        schedule_animation (entry);

        return duration;
}

int
ply_entry_get_bullet_count (ply_entry_t *entry)
{
        return entry->number_of_bullets;
}

void
ply_entry_add_bullet (ply_entry_t *entry)
{
        ply_entry_set_bullet_count (entry, ply_entry_get_bullet_count (entry) + 1);
}

void
ply_entry_remove_bullet (ply_entry_t *entry)
{
        ply_entry_set_bullet_count (entry, ply_entry_get_bullet_count (entry) - 1);
}

void
ply_entry_remove_all_bullets (ply_entry_t *entry)
{
        ply_entry_set_bullet_count (entry, 0);
}

void
ply_entry_set_text (ply_entry_t *entry,
                    const char  *text)
{
        if (entry->is_password || strcmp (entry->text, text) != 0) {
                entry->is_password = false;
                free (entry->text);
                entry->text = strdup (text);
                ply_entry_draw (entry);
        }
}

void
ply_entry_set_text_color (ply_entry_t *entry,
                          float        red,
                          float        green,
                          float        blue,
                          float        alpha)
{
        ply_label_set_color (entry->label, red, green, blue, alpha);
}


void
ply_entry_show (ply_entry_t         *entry,
                ply_event_loop_t    *loop,
                ply_pixel_display_t *display,
                long                 x,
                long                 y)
{
        assert (entry != NULL);
        assert (entry->loop == NULL);

        entry->loop = loop;
        entry->display = display;

        entry->area.x = x;
        entry->area.y = y;

        entry->is_hidden = false;

        ply_entry_draw (entry);
}

void
ply_entry_hide (ply_entry_t *entry)
{
        stop_animation (entry);
        entry->is_hidden = true;
        ply_entry_draw (entry);

        entry->display = NULL;
        entry->loop = NULL;
}

bool
ply_entry_is_hidden (ply_entry_t *entry)
{
        return entry->is_hidden;
}

long
ply_entry_get_width (ply_entry_t *entry)
{
        return entry->area.width;
}

long
ply_entry_get_height (ply_entry_t *entry)
{
        return entry->area.height;
}

