project('awg', 'c',
  version: '0.1.0',
  default_options: ['c_std=c11', 'warning_level=3'])

version_data = configuration_data()
version_data.set_quoted('AWG_VERSION', meson.project_version())
configure_file(output: 'version.h', configuration: version_data)

sndfile_dep = dependency('sndfile', version: '>=1.2.2')

awg = executable('awg',
  ['src/main.c', 'src/generate.c', 'src/audio/decoder.c',
    'src/waveform/reducer.c', 'src/output/json.c'],
  include_directories: include_directories('src'),
  dependencies: sndfile_dep,
  install: true)

test('help', awg, args: ['--help'])
test('version', awg, args: ['--version'])
test('cli', find_program('python3'), args: files('tests/integration.py') + [awg])
