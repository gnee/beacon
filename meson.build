project('eflmail', 'c',
  version: '0.1.0',
  default_options: ['c_std=gnu11', 'warning_level=2'])

dep_elementary = dependency('elementary', version: '>=1.22')

executable('eflmail',
  'src/main.c',
  dependencies: dep_elementary,
  install: true)