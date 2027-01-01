#!/usr/bin/env python3
"""Generate small PCM16 WAV inputs and check the public CLI/JSON contract."""

import json
import math
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path


AWG = Path(sys.argv[1]).resolve()


def write_wav(path: Path, channels: int, frames: list[tuple[int, ...]]) -> None:
    with wave.open(str(path), "wb") as audio:
        audio.setnchannels(channels)
        audio.setsampwidth(2)
        audio.setframerate(8000)
        audio.writeframes(struct.pack(
            "<" + "h" * (len(frames) * channels),
            *(sample for frame in frames for sample in frame),
        ))


def run(source: Path, output: Path, *options: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(AWG), *options, str(source), str(output)],
        capture_output=True, text=True, timeout=5, check=False,
    )


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="awg-test-") as directory:
        base = Path(directory)
        source = base / "stereo.wav"
        output = base / "waveform.json"
        # The first full point cancels; the second is loud; the tail is short.
        frames = ([(16384, -16384)] * 160 +
                  [(32767, 0)] * 160 + [(-32768, -32768)])
        write_wav(source, 2, frames)
        result = run(source, output)
        assert result.returncode == 0 and not result.stdout and not result.stderr
        document = json.loads(output.read_text())
        assert document["version"] == 1
        assert document["sample_rate"] == 8000
        assert document["source_channels"] == 2 and document["channels"] == 1
        assert document["source_frames"] == 321
        assert document["frames_per_point"] == 160
        assert math.isclose(document["duration"], 321 / 8000)
        assert len(document["points"]) == 3
        assert document["points"][0] == [0, 0]
        assert all(math.isclose(value, 32767 / 65536, abs_tol=1e-7)
                   for value in document["points"][1])
        assert document["points"][2] == [-1, -1]

        for span, expected in (
            (70, [[0, 0], [0, 0], [0, 32767], [32767, 32767], [-65536, 32767]]),
            (4294967295, [[-65536, 32767]]),
        ):
            result = run(source, output, "--frames-per-point", str(span))
            assert (result.returncode, result.stdout, result.stderr) == (0, "", "")
            custom = json.loads(output.read_text())
            assert custom.pop("frames_per_point") == span
            assert [[round(bound * 65536) for bound in pair]
                    for pair in custom.pop("points")] == expected
            assert custom == {key: value for key, value in document.items()
                              if key not in ("frames_per_point", "points")}

        original = output.read_bytes()
        for invalid in ("", "0", "-1", "+1", " 1", "1 ", "1.5", "1x", "0x10",
                        "4294967296", "18446744073709551616"):
            result = run(base / "missing.wav", output, "--frames-per-point", invalid)
            assert result.returncode == 2 and not result.stdout
            assert result.stderr.startswith("awg: --frames-per-point "), result.stderr
            assert output.read_bytes() == original

        dense = base / "dense.wav"
        with wave.open(str(dense), "wb") as audio:
            audio.setparams((1, 2, 8000, 0, "NONE", "not compressed"))
            audio.writeframes(bytes(2 * 2_000_001))
        result = run(dense, output, "--frames-per-point", "1")
        assert result.returncode == 3 and not result.stdout
        assert "maximum waveform point count" in result.stderr
        assert output.read_bytes() == original

        bad = base / "truncated.wav"
        bad.write_bytes(source.read_bytes()[:-1])
        result = run(bad, output)
        assert result.returncode == 3 and result.stderr.startswith("awg: ")
        assert not result.stdout and output.read_bytes() == original
        assert not list(base.glob("waveform.json.tmp.*"))

        missing = base / "missing" / "waveform.json"
        result = run(source, missing)
        assert result.returncode == 4 and result.stderr.startswith("awg: ")
        assert not result.stdout and not missing.exists()

    print("integration PASS: mono mix, default and custom spans, failure preservation")


if __name__ == "__main__":
    main()
