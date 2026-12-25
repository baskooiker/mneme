// A simulated Marbles panel around the app: noisy converters, clocks, buttons.

#ifndef MNEME_TEST_RIG_H_
#define MNEME_TEST_RIG_H_

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "mneme/app.h"

using namespace mneme;

struct Rig {
  App app;
  float scale[NUM_KNOBS], offset[NUM_KNOBS];
  float knob[NUM_KNOBS];
  float cv[NUM_KNOBS];          // volts
  bool button[NUM_BUTTONS];
  bool clock_patched, reset_patched, clock_on;
  float bpm;
  double clock_phase;
  bool send_reset;
  stmlib::GateFlags clock_flags, reset_flags;
  long now;                     // samples
  std::vector<float> volts[kNumCvs];
  std::vector<char> gates[kNumGates];
  std::vector<long> clocks;     // sample of every clock edge
  uint32_t noise;
  bool keep;

  explicit Rig(uint32_t seed = 1) {
    for (int i = 0; i < NUM_KNOBS; ++i) {
      scale[i] = -2.0f; offset[i] = 1.0f; knob[i] = 0.0f; cv[i] = 0.0f;
    }
    scale[KNOB_RATE] = -120.0f; offset[KNOB_RATE] = 60.0f;
    knob[KNOB_LENGTH] = 1.0f;
    for (int i = 0; i < NUM_BUTTONS; ++i) button[i] = false;
    clock_patched = reset_patched = clock_on = true;
    bpm = 120.0f; clock_phase = 0.98; send_reset = false;
    clock_flags = reset_flags = 0; now = 0; noise = seed * 77 + 1; keep = true;
    app.Init(seed, scale, offset);
    Run(0.6f);
    send_reset = true;
    Run(0.2f);
  }

  float Noise() {               // about +-1 LSB of 12 bits
    noise = noise * 1664525u + 1013904223u;
    return ((noise >> 16) / 65535.0f - 0.5f) * 32.0f;
  }

  void Block() {
    uint16_t adc[NUM_KNOBS * 2];
    for (int i = 0; i < NUM_KNOBS; ++i) {
      adc[i] = Clamp(knob[i] * 65535.0f + Noise(), 0, 65535);
      float v = i == KNOB_LENGTH ? cv[KNOB_SPREAD] : cv[i];
      adc[NUM_KNOBS + i] = Clamp((0.5f - v / 10.0f) * 65535.0f + Noise(), 0, 65535);
    }
    stmlib::GateFlags clock[kBlockSize], reset[kBlockSize];
    for (int i = 0; i < kBlockSize; ++i) {
      if (clock_on) {
        clock_phase += bpm * 4.0 / 60.0 / kSampleRate;
        if (clock_phase >= 1.0) {
          clock_phase -= 1.0;
          clocks.push_back(now + i);
        }
      }
      clock_flags = stmlib::ExtractGateFlags(clock_flags, clock_on && clock_phase < 0.1);
      reset_flags = stmlib::ExtractGateFlags(reset_flags, send_reset);
      send_reset = false;
      clock[i] = clock_flags; reset[i] = reset_flags;
    }
    AppInput in;
    in.adc = adc; in.clock = clock; in.reset = reset;
    in.clock_patched = clock_patched; in.reset_patched = reset_patched;
    for (int i = 0; i < NUM_BUTTONS; ++i) in.button[i] = button[i];
    AppOutput out;
    app.Process(in, &out);
    for (int i = 0; i < kBlockSize; ++i) {
      for (int c = 0; c < kNumCvs; ++c) {
        float v = out.voltage[c][i];
        if (!(v >= -5.001f && v <= 5.001f)) { printf("voltage %f\n", v); abort(); }
        if (keep) volts[c].push_back(v);
      }
      for (int g = 0; g < kNumGates; ++g) if (keep) gates[g].push_back(out.gate[g][i]);
    }
    now += kBlockSize;
  }

  void Run(float seconds) {
    for (long n = static_cast<long>(seconds * kBlockRate + 0.5f); n > 0; --n) Block();
  }
  float StepTime() const { return 15.0f / bpm; }
  // Run until the song reaches a position, in steps.
  void RunTo(uint32_t step, float phase = 0.0f) {
    while (app.transport().step() < step ||
           (app.transport().step() == step && app.transport().phase() < phase)) Block();
  }
  void NextBar() { RunTo((app.transport().step() / 16 + 1) * 16); }
  void Turn(int k, float to, float seconds) {
    float from = knob[k];
    long n = static_cast<long>(seconds * kBlockRate) + 1;
    for (long i = 1; i <= n; ++i) {
      knob[k] = from + (to - from) * i / n;
      Block();
    }
  }
  void Press(int b) { button[b] = true; Run(0.02f); }
  void Release(int b) { button[b] = false; Run(0.02f); }
  void Tap(int b) { Press(b); Run(0.05f); Release(b); }
  void Hold(int b, float t) { Press(b); Run(t); Release(b); }
  float Volt(int c) const { return volts[c].back(); }
  bool Lit(int b) const { return app.light(b).level > 0; }
};

#endif  // MNEME_TEST_RIG_H_
