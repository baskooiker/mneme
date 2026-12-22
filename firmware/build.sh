#!/bin/bash
# Build a firmware with the original ARM GCC 4.8.3 and make its update .wav.
# Usage: ./build.sh marbles|mneme
set -euo pipefail
cd "$(dirname "$0")"
target=${1:?usage: build.sh marbles|mneme}
image=dioscuri-fw-builder:local   # built from ~/dioscuri/firmware/Dockerfile
docker run --rm -u "$(id -u):$(id -g)" -e PYTHONPATH=/workspace \
  -v "$PWD:/workspace" -w /workspace "$image" \
  sh -c "touch marbles/resources.cc marbles/resources.h && make -s -f $target/makefile && make -s -f $target/makefile wav &&
         arm-none-eabi-size build/$target/$target.elf"
ls -l "build/$target/$target.bin" "build/$target/$target.wav"
