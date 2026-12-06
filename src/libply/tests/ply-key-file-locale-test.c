/* ply-key-file-locale-test.c - tests ply_key_file_get_locale_value ()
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
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ply-key-file.h"

#define ENGLISH "Installing Updates..."
#define FRENCH  "Installation des mises \303\240 jour\342\200\246"

static int failures;

static void
set_env (const char *lc_all,
         const char *lc_messages,
         const char *lang,
         const char *language)
{
        const char *names[] = { "LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE" };
        const char *values[] = { lc_all, lc_messages, lang, language };
        int i;

        for (i = 0; i < 4; i++) {
                if (values[i] != NULL)
                        setenv (names[i], values[i], 1);
                else
                        unsetenv (names[i]);
        }
}

static void
expect (ply_key_file_t *key_file,
        const char     *description,
        const char     *key,
        const char     *expected)
{
        char *value = ply_key_file_get_locale_value (key_file, "Group", key);

        if ((value == NULL) != (expected == NULL) ||
            (value != NULL && strcmp (value, expected) != 0)) {
                fprintf (stderr, "FAIL %s: expected '%s', got '%s'\n", description,
                         expected ? expected : "(null)", value ? value : "(null)");
                failures++;
        } else {
                printf ("ok   %s\n", description);
        }
        free (value);
}

int
main (void)
{
        char path[] = "/tmp/ply-key-file-locale-XXXXXX";
        ply_key_file_t *key_file;
        FILE *fp;
        int fd;

        fd = mkstemp (path);
        if (fd < 0) {
                perror ("mkstemp");
                return 2;
        }
        fp = fdopen (fd, "w");
        fprintf (fp,
                 "[Group]\n"
                 "Title=" ENGLISH "\n"
                 "Title[fr]=" FRENCH "\n"
                 "Title[sr@latin]=Instaliranje\n"
                 "Title[pt_BR]=Instalando\n");
        fclose (fp);

        key_file = ply_key_file_new (path);
        if (key_file == NULL || !ply_key_file_load (key_file)) {
                fprintf (stderr, "cannot load %s\n", path);
                unlink (path);
                return 2;
        }

        set_env (NULL, NULL, "fr_FR.UTF-8", NULL);
        expect (key_file, "LANG=fr_FR.UTF-8 -> ll", "Title", FRENCH);

        set_env (NULL, NULL, "sr_RS.UTF-8@latin", NULL);
        expect (key_file, "LANG=sr_RS.UTF-8@latin -> ll@mod", "Title", "Instaliranje");

        set_env (NULL, NULL, "fr_FR.UTF-8", "pt_BR:pt");
        expect (key_file, "LANGUAGE=pt_BR:pt before LANG=fr_FR", "Title", "Instalando");

        set_env ("C", NULL, "fr_FR.UTF-8", "fr");
        expect (key_file, "LC_ALL=C ignores LANGUAGE", "Title", ENGLISH);

        set_env ("POSIX", NULL, NULL, "fr");
        expect (key_file, "LC_ALL=POSIX ignores LANGUAGE", "Title", ENGLISH);

        set_env (NULL, "fr_CA.UTF-8", "de_DE.UTF-8", NULL);
        expect (key_file, "LC_MESSAGES beats LANG", "Title", FRENCH);

        set_env ("de_DE.UTF-8", "fr_CA.UTF-8", "fr_FR.UTF-8", NULL);
        expect (key_file, "LC_ALL beats LC_MESSAGES and LANG", "Title", ENGLISH);

        set_env ("", "fr_CA.UTF-8", NULL, NULL);
        expect (key_file, "empty LC_ALL is unset", "Title", FRENCH);

        set_env (NULL, NULL, "de_DE.UTF-8", NULL);
        expect (key_file, "unlisted language falls back to plain key", "Title", ENGLISH);

        set_env (NULL, NULL, NULL, "fr");
        expect (key_file, "no locale at all is C", "Title", ENGLISH);

        set_env (NULL, NULL, "fr_FR.UTF-8", NULL);
        expect (key_file, "missing key", "Missing", NULL);

        ply_key_file_free (key_file);
        unlink (path);

        return failures ? 1 : 0;
}
