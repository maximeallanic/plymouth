/* ply-utf8-code-point-test.c - tests ply_utf8_character_get_code_point ()
 *
 * Copyright (C) 2026 Maxime Allanic <7780671+maximeallanic@users.noreply.github.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 */
#include "config.h"

#include <locale.h>
#include <stdio.h>
#include <string.h>

#include "ply-utils.h"

static int failures;

/* Walks a string the way label-freetype does (ply_utf8_string_iterator, then
 * one code point per character) and compares with the expected code points.
 */
static void
expect_code_points (const char     *name,
                    const char     *text,
                    const uint32_t *expected,
                    size_t          count)
{
        ply_utf8_string_iterator_t iterator;
        const char *character;
        size_t size, i = 0;

        ply_utf8_string_iterator_initialize (&iterator, text, 0,
                                             ply_utf8_string_get_length (text, strlen (text)));
        while (ply_utf8_string_iterator_next (&iterator, &character, &size)) {
                uint32_t got = ply_utf8_character_get_code_point (character);

                if (i >= count || got != expected[i]) {
                        fprintf (stderr, "%s: character %zu is U+%04X, expected U+%04X\n", name, i,
                                 (unsigned) got, i < count ? (unsigned) expected[i] : 0u);
                        failures++;
                }
                i++;
        }
        if (i != count) {
                fprintf (stderr, "%s: %zu characters, expected %zu\n", name, i, count);
                failures++;
        }
}

static void
expect_one (const char *name,
            const char *bytes,
            uint32_t    expected)
{
        uint32_t got = ply_utf8_character_get_code_point (bytes);

        if (got != expected) {
                fprintf (stderr, "%s: U+%04X, expected U+%04X\n", name, (unsigned) got, (unsigned) expected);
                failures++;
        }
}

int
main (void)
{
        /* "à…’日😀": 2, 3, 3, 3 and 4 byte sequences */
        static const uint32_t mixed[] = { 'a', 0x00E0, 0x2026, 0x2019, 0x65E5, 0x1F600 };
        static const uint32_t french[] = { 'N', 0x2019, 0x00E9, 't' };

        /* What plymouthd has in the initrd: no setlocale () call, the C locale. */
        setlocale (LC_ALL, "C");

        expect_code_points ("mixed", "a\303\240\342\200\246\342\200\231\346\227\245\360\237\230\200",
                            mixed, sizeof(mixed) / sizeof(mixed[0]));
        expect_code_points ("french", "N\342\200\231\303\251t", french, sizeof(french) / sizeof(french[0]));

        expect_one ("ascii", "A", 'A');
        expect_one ("lone continuation byte", "\200", 0xFFFD);
        expect_one ("truncated sequence", "\342\200", 0xFFFD);
        expect_one ("overlong slash", "\300\257", 0xFFFD);
        expect_one ("overlong 3-byte NUL", "\340\200\200", 0xFFFD);
        expect_one ("overlong 4-byte NUL", "\360\200\200\200", 0xFFFD);
        expect_one ("surrogate", "\355\240\200", 0xFFFD);
        expect_one ("past U+10FFFF", "\364\220\200\200", 0xFFFD);
        expect_one ("invalid lead byte", "\370\210\200\200\200", 0xFFFD);

        if (failures == 0)
                printf ("ply-utf8-code-point-test: all checks passed\n");
        return failures == 0 ? 0 : 1;
}
