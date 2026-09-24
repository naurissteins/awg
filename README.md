# AWG

AWG is a small C command line tool for generating waveform data from audio
files

## Build

Requires a C11 compiler, Meson, Ninja, and libsndfile development files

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

The decoder currently accepts 16-bit PCM WAV internally. Audio input is not
connected to the command line yet.
