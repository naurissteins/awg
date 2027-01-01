# AWG

AWG is a small C command line tool that generates JSON waveforms from local
16-bit PCM RIFF WAV files.

## Build

Requires a C11 compiler, Meson, Ninja, and libsndfile 1.2.2 or newer. The CLI
integration test uses Python 3.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
```

## Generate a waveform

```sh
./build/awg --frames-per-point 882 input.wav waveform.json
```

`--frames-per-point N` uses exactly `N` source frames in every full point.
Accepts decimal integers from `1` to `4294967295`. Omit the option for
`ceil(sample_rate / 50)`, about 50 points per second. AWG rejects resolutions
that would yield more than 2,000,000 points.

Exit status is `0` on success, `2` for invalid arguments, `3` for input or
decoding errors, and `4` for output errors. Diagnostics go to stderr.

Version 1 JSON records `sample_rate` in Hz, `source_channels`, `source_frames`,
`duration` in seconds, and `frames_per_point`. AWG averages the input channels
and reports `channels: 1`. Each `points` entry contains a normalized `[min, max]`
pair in `[-1, 1]`, including one point for any final partial span.

With a WaveSurfer instance and the matching WAV, use the larger signed peak
from each pair for display.

```js
const waveform = await fetch('./waveform.json').then(response => response.json());
const peaks = waveform.points.map(([min, max]) => Math.abs(min) > Math.abs(max) ? min : max);
await wavesurfer.load('./input.wav', [peaks], waveform.duration);
```
