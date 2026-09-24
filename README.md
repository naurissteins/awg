# AWG

AWG is a small C command line tool for generating waveform data from audio
files

## Build

Requires a C11 compiler, Meson, and Ninja

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
```

## Current command line

```sh
./build/awg --help
./build/awg --version
```
