#!/usr/bin/env python3
"""Lengthen the steady tone at the start of a firmware update .wav.

An update file starts with one second of silence and one second of tone before
the data. That second is all the time there is to set the playback level. This
writes a copy with a longer tone; the data that follows is unchanged.

Usage: add_tone.py in.wav out.wav [seconds of tone, default 60]
"""
import sys
import wave

RATE = 48000
PERIOD = 8                      # samples of one cycle of the 6 kHz tone


def main():
    source, target = sys.argv[1:3]
    seconds = int(sys.argv[3]) if len(sys.argv) > 3 else 60
    with wave.open(source) as w:
        params = w.getparams()
        data = w.readframes(w.getnframes())
    if (params.nchannels, params.sampwidth, params.framerate) != (1, 2, RATE):
        sys.exit(f"{source}: expected mono, 16 bit, {RATE} Hz")

    second = 2 * RATE           # bytes
    silence, tone, rest = data[:second], data[second:2 * second], data[2 * second:]
    samples = memoryview(tone).cast("h")
    steady = all(abs(samples[i] - samples[i + PERIOD]) <= 2
                 for i in range(len(samples) - PERIOD))
    if any(silence) or not steady or max(samples) < 30000:
        sys.exit(f"{source}: does not start with a second of silence and a second of tone")

    # A second holds a whole number of cycles, so repeating it leaves no click.
    with wave.open(target, "wb") as w:
        w.setparams(params)
        w.writeframes(silence + tone * seconds + rest)
    print(f"{target}: {seconds} s of tone, data starts at {seconds + 1} s, "
          f"{(len(data) // 2 + (seconds - 1) * RATE) / RATE:.0f} s in total")


main()
