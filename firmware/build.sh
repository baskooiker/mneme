#!/bin/bash
# Build a firmware with the original ARM GCC 4.8.3 and make its update .wav
# files: the plain one, and one with 60 s of tone to set the level in.
# Usage: ./build.sh marbles|mneme
set -euo pipefail
cd "$(dirname "$0")"
target=${1:?usage: build.sh marbles|mneme}
image=dioscuri-fw-builder:local   # built from ~/dioscuri/firmware/Dockerfile
docker run --rm -u "$(id -u):$(id -g)" -e PYTHONPATH=/workspace \
  -v "$PWD:/workspace" -w /workspace "$image" \
  sh -c "touch marbles/resources.cc marbles/resources.h && make -s -f $target/makefile && make -s -f $target/makefile wav &&
         arm-none-eabi-size build/$target/$target.elf"
# A copy with a long tone before the data, to set the playback level in.
tools/add_tone.py "build/$target/$target.wav" "build/$target/$target-60s-tone.wav"
ls -l "build/$target/$target.bin" "build/$target/$target.wav" "build/$target/$target-60s-tone.wav"
