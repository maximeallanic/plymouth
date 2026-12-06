# The test includes plugin.c to reach create_plugin () and its static helpers.
two_step_keys_test = executable('two-step-keys-test',
  'two-step-keys-test.c',
  dependencies: [
    libply_splash_core_dep,
    libply_splash_graphics_dep,
  ],
  c_args: [
    '-DPLYMOUTH_BACKGROUND_START_COLOR=@0@'.format(get_option('background-start-color-stop')),
    '-DPLYMOUTH_BACKGROUND_END_COLOR=@0@'.format(get_option('background-end-color-stop')),
  ],
  include_directories: [config_h_inc, include_directories('..')],
)

test('two-step-keys', two_step_keys_test)
