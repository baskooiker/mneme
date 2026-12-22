// Shared constants and small helpers of the Mneme firmware.
// None of the headers in this directory touch the hardware, except main.cc.

#ifndef MNEME_COMMON_H_
#define MNEME_COMMON_H_

#include "stmlib/stmlib.h"

namespace mneme {

const float kSampleRate = 32000.0f;
const int kBlockSize = 5;               // must match marbles/io_buffer.h
const float kBlockRate = kSampleRate / kBlockSize;

const int kNumCvs = 4;                  // Y, X1, X2, X3
const int kNumGates = 3;                // t1, t2, t3

const int kStepsPerBeat = 4;
const int kStepsPerBar = 16;

// Small deterministic random generator (LCG, upper bits used).
class Rng {
 public:
  Rng() : state_(0x21) { }
  void Seed(uint32_t seed) { state_ = seed; }
  uint32_t Word() {
    state_ = state_ * 1664525L + 1013904223L;
    return state_;
  }
  float Uniform() { return static_cast<float>(Word() >> 8) / 16777216.0f; }
  float Bipolar() { return Uniform() * 2.0f - 1.0f; }
  int Below(int n) { return static_cast<int>(((Word() >> 16) * n) >> 16); }

 private:
  uint32_t state_;
};

inline float Clamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

}  // namespace mneme

#endif  // MNEME_COMMON_H_
