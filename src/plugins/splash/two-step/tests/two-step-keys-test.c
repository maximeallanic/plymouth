/* two-step-keys-test.c - tests the ThrobberDuration, ProgressBarRoundedEnds
 * ShowPromptText, AnimatePrompt, PromptTransitionOffset and AnimateProgress keys of the
 * two-step plugin, and the look of the prompt transitions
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

/* create_plugin (), prompt_text_is_shown (), prompt_label_text () and
 * get_prompt_look () are static
 */
#include "plugin.c"

static int failures;

static void
expect (bool        condition,
        const char *description)
{
        if (!condition) {
                fprintf (stderr, "FAIL: %s\n", description);
                failures++;
        } else {
                printf ("ok   %s\n", description);
        }
}

static ply_boot_splash_plugin_t *
create_plugin_from (const char *two_step_keys)
{
        char path[PATH_MAX];
        const char *tmpdir;
        ply_key_file_t *key_file;
        ply_boot_splash_plugin_t *plugin;
        FILE *fp;
        int fd;

        tmpdir = getenv ("TMPDIR");
        if (tmpdir == NULL || tmpdir[0] == '\0')
                tmpdir = "/tmp";
        snprintf (path, sizeof(path), "%s/two-step-keys-XXXXXX", tmpdir);

        fd = mkstemp (path);
        if (fd < 0) {
                perror ("mkstemp");
                exit (2);
        }
        fp = fdopen (fd, "w");
        fprintf (fp, "[two-step]\nImageDir=/nonexistent\n%s", two_step_keys);
        fclose (fp);

        key_file = ply_key_file_new (path);
        if (key_file == NULL || !ply_key_file_load (key_file)) {
                fprintf (stderr, "cannot load %s\n", path);
                unlink (path);
                exit (2);
        }
        unlink (path);

        plugin = create_plugin (key_file);
        ply_key_file_free (key_file);

        return plugin;
}

static bool
prompt_text_is_shown_in (ply_boot_splash_plugin_t      *plugin,
                         ply_boot_splash_display_type_t state)
{
        plugin->state = state;
        return prompt_text_is_shown (plugin);
}

int
main (void)
{
        ply_boot_splash_plugin_t *plugin;

        /* Stock behaviour when the keys are absent */
        plugin = create_plugin_from ("");
        expect (plugin->throbber_duration == 0.0,
                "no ThrobberDuration keeps the throbber default");
        expect (!plugin->progress_bar_has_rounded_ends,
                "no ProgressBarRoundedEnds keeps the square bar");
        expect (prompt_text_is_shown_in (plugin, PLY_BOOT_SPLASH_DISPLAY_PASSWORD_ENTRY),
                "no ShowPromptText shows the password prompt text");
        expect (prompt_text_is_shown_in (plugin, PLY_BOOT_SPLASH_DISPLAY_QUESTION_ENTRY),
                "no ShowPromptText shows the question text");
        destroy_plugin (plugin);

        plugin = create_plugin_from ("ThrobberDuration=1.5\n"
                                     "ProgressBarRoundedEnds=true\n"
                                     "ShowPromptText=false\n");
        expect (plugin->throbber_duration == 1.5, "ThrobberDuration=1.5 is read");
        expect (plugin->progress_bar_has_rounded_ends, "ProgressBarRoundedEnds=true is read");
        expect (!prompt_text_is_shown_in (plugin, PLY_BOOT_SPLASH_DISPLAY_PASSWORD_ENTRY),
                "ShowPromptText=false hides the password prompt text");
        expect (prompt_text_is_shown_in (plugin, PLY_BOOT_SPLASH_DISPLAY_QUESTION_ENTRY),
                "ShowPromptText=false keeps the question text");
        /* A question answered, then a password prompt: the question's label goes */
        plugin->state = PLY_BOOT_SPLASH_DISPLAY_QUESTION_ENTRY;
        expect (prompt_label_text (plugin, "Continue? (y/n)") != NULL,
                "ShowPromptText=false: the question gets its label");
        plugin->state = PLY_BOOT_SPLASH_DISPLAY_PASSWORD_ENTRY;
        expect (prompt_label_text (plugin, "Please enter passphrase") == NULL,
                "ShowPromptText=false: the next password prompt hides the label");
        plugin->state = PLY_BOOT_SPLASH_DISPLAY_PASSWORD_ENTRY;
        expect (prompt_label_text (plugin, "") == NULL, "an empty prompt hides the label");
        expect (prompt_label_text (plugin, NULL) == NULL, "no prompt hides the label");
        destroy_plugin (plugin);

        plugin = create_plugin_from ("ShowPromptText=true\n");
        expect (prompt_text_is_shown_in (plugin, PLY_BOOT_SPLASH_DISPLAY_PASSWORD_ENTRY),
                "ShowPromptText=true shows the password prompt text");
        destroy_plugin (plugin);

        plugin = create_plugin_from ("");
        expect (!plugin->animate_prompt, "prompts are not animated by default");
        expect (plugin->prompt_transition_offset == 0, "no transition offset by default");
        expect (!plugin->animate_progress, "the animation does not fade by default");
        destroy_plugin (plugin);

        plugin = create_plugin_from ("AnimatePrompt=true\nPromptTransitionOffset=64\n");
        expect (plugin->animate_prompt, "AnimatePrompt=true is read");
        expect (plugin->prompt_transition_offset == 64, "PromptTransitionOffset=64 is read");
        destroy_plugin (plugin);

        plugin = create_plugin_from ("AnimateProgress=true\n");
        expect (plugin->animate_progress, "AnimateProgress=true is read");
        destroy_plugin (plugin);

        {
                prompt_look_t look;

                look = get_prompt_look (PROMPT_TRANSITION_NONE, 0.0, true, 64, 1.0);
                expect (look.prompt_opacity == 1.0 && look.animation_opacity == 0.0 && look.prompt_offset == 0.0,
                        "no transition: the prompt alone");
                look = get_prompt_look (PROMPT_TRANSITION_NONE, 0.0, false, 64, 1.0);
                expect (look.prompt_opacity == 0.0 && look.animation_opacity == 1.0,
                        "no transition: the animation alone");

                look = get_prompt_look (PROMPT_TRANSITION_IN, 0.0, true, 64, 1.0);
                expect (look.prompt_opacity == 0.0 && look.prompt_offset == 64.0 && look.animation_opacity == 1.0,
                        "in, start: prompt clear, 64 px low, animation full");
                look = get_prompt_look (PROMPT_TRANSITION_IN, 0.075, true, 64, 1.0);
                expect (look.animation_opacity == 0.0 && look.prompt_opacity > 0.0 && look.prompt_opacity < 1.0,
                        "in, 75 ms: animation gone, prompt fading in");
                look = get_prompt_look (PROMPT_TRANSITION_IN, 0.250, true, 64, 1.0);
                expect (look.prompt_opacity == 1.0 && look.prompt_offset == 0.0,
                        "in, 250 ms: prompt in place");

                look = get_prompt_look (PROMPT_TRANSITION_RESET, 0.1, false, 64, 1.0);
                expect (look.prompt_opacity == 1.0 && look.animation_opacity == 0.0 && look.prompt_offset == 0.0,
                        "reset: the prompt stays while its bullets go");

                look = get_prompt_look (PROMPT_TRANSITION_OUT, 0.250, false, 64, 1.0);
                expect (look.prompt_opacity == 0.0 && look.animation_opacity == 0.0 && look.prompt_offset < 0.0,
                        "out, 250 ms: prompt gone, raised, animation not yet back");
                look = get_prompt_look (PROMPT_TRANSITION_OUT, 0.500, false, 64, 1.0);
                expect (look.animation_opacity == 1.0 && look.prompt_offset == -64.0,
                        "out, 500 ms: animation back, prompt 64 px up");

                look = get_prompt_look (PROMPT_TRANSITION_IN, 0.0, true, 64, 0.4);
                expect (look.animation_opacity == 0.4,
                        "in, from a half faded-in animation: starts where it was");

                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_IN, 0.0, false, 64, 0.0);
                expect (look.animation_opacity == 0.0 && look.prompt_opacity == 0.0,
                        "animation in, start: clear");
                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_IN, 0.125, false, 64, 0.0);
                expect (look.animation_opacity > 0.5 && look.animation_opacity < 1.0,
                        "animation in, 125 ms: past half (fast out, slow in)");
                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_IN, 0.250, false, 64, 0.0);
                expect (look.animation_opacity == 1.0, "animation in, 250 ms: full");

                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_OUT, 0.0, false, 64, 1.0);
                expect (look.animation_opacity == 1.0 && look.prompt_opacity == 0.0,
                        "animation out, start: full");
                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_OUT, 0.250, false, 64, 1.0);
                expect (look.animation_opacity == 0.0, "animation out, 250 ms: gone");
                look = get_prompt_look (PROMPT_TRANSITION_ANIMATION_OUT, 0.0, false, 64, 0.6);
                expect (look.animation_opacity == 0.6,
                        "animation out, from a fade in at 60 %: starts there");
        }

        /* The prompt label fits the screen: 80 % wide, centred */
        expect (prompt_label_width (2256) == 1804, "prompt label is 80 % of a 2256 px screen");
        expect (prompt_label_x (2256) == 226, "prompt label starts 226 px from the left of a 2256 px screen");

        return failures == 0 ? 0 : 1;
}
