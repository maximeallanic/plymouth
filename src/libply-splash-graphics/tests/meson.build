# The tests include the source file under test to reach its static helpers
# and private fields; they link the library for everything else.
ply_throbber_duration_test = executable('ply-throbber-duration-test',
  'ply-throbber-duration-test.c',
  dependencies: libply_splash_graphics_deps + [libply_splash_graphics_dep],
  include_directories: config_h_inc,
)

test('ply-throbber-duration', ply_throbber_duration_test)

ply_progress_bar_rounded_test = executable('ply-progress-bar-rounded-test',
  'ply-progress-bar-rounded-test.c',
  dependencies: libply_splash_graphics_deps + [libply_splash_graphics_dep],
  include_directories: config_h_inc,
)

test('ply-progress-bar-rounded', ply_progress_bar_rounded_test)

ply_entry_bullets_test = executable('ply-entry-bullets-test',
  'ply-entry-bullets-test.c',
  dependencies: libply_splash_graphics_deps + [libply_splash_graphics_dep],
  include_directories: config_h_inc,
)

test('ply-entry-bullets', ply_entry_bullets_test)

ply_easing_test = executable('ply-easing-test',
  'ply-easing-test.c',
  dependencies: libply_splash_graphics_deps + [libply_splash_graphics_dep],
  include_directories: config_h_inc,
)

test('ply-easing', ply_easing_test)

ply_entry_animation_test = executable('ply-entry-animation-test',
  'ply-entry-animation-test.c',
  dependencies: libply_splash_graphics_deps + [libply_splash_graphics_dep],
  include_directories: config_h_inc,
)

test('ply-entry-animation', ply_entry_animation_test)
