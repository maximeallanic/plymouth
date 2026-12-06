/* ply-easing.h - Material and Android easing curves
 *
 * Copyright (C) 2026 Maxime Allanic <7780671+maximeallanic@users.noreply.github.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 */
#ifndef PLY_EASING_H
#define PLY_EASING_H

typedef enum
{
        PLY_EASING_LINEAR,
        PLY_EASING_FAST_OUT_SLOW_IN,     /* cubic-bezier(0.4, 0, 0.2, 1) */
        PLY_EASING_LINEAR_OUT_SLOW_IN,   /* cubic-bezier(0, 0, 0.2, 1) */
        PLY_EASING_FAST_OUT_LINEAR_IN,   /* cubic-bezier(0.4, 0, 1, 1) */
        PLY_EASING_ACCELERATE_DECELERATE /* Android's default: cos ((t + 1) pi) / 2 + 0.5 */
} ply_easing_t;

#ifndef PLY_HIDE_FUNCTION_DECLARATIONS
/* The eased value of fraction, clamped to [0, 1] first. */
double ply_easing_apply (ply_easing_t easing,
                         double       fraction);
#endif

#endif /* PLY_EASING_H */
