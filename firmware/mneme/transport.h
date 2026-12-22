// Song position in 16th notes, from an external clock or an internal tempo.

#ifndef MNEME_TRANSPORT_H_
#define MNEME_TRANSPORT_H_

#include "mneme/common.h"

namespace mneme {

class Transport {
 public:
  void Init() {
    step_ = 0;
    phase_ = 0.0f;
    period_ = kSampleRate * 0.125f;
    elapsed_ = 0;
    external_ = false;
    running_ = true;
    reset_pending_ = false;
    set_tempo(120.0f);
  }

  void set_tempo(float bpm) {
    increment_ = bpm * kStepsPerBeat / (60.0f * kSampleRate);
  }

  // Advance by one sample. Returns true when a new step starts.
  inline bool Tick(bool patched, bool clock, bool reset) {
    if (patched != external_) {
      external_ = patched;
      elapsed_ = 0;
      running_ = !patched;
      // The first pulse after plugging in the clock is step 0.
      reset_pending_ = patched;
    }
    return patched ? TickExternal(clock, reset) : TickInternal(reset);
  }

  // Account for time in which Tick could not run, because the CPU was stalled
  // by a flash erase.
  void Skip(float samples) {
    if (!running_) {
      return;
    }
    float period = external_ ? period_ : 1.0f / increment_;
    float position = phase_ + samples / period;
    uint32_t steps = static_cast<uint32_t>(position);
    step_ += steps;
    phase_ = position - static_cast<float>(steps);
    elapsed_ = static_cast<uint32_t>(phase_ * period_);
  }

  inline uint32_t step() const { return step_; }
  inline float phase() const { return phase_; }
  inline bool running() const { return running_; }
  // Duration of a step, in samples.
  inline float period() const { return external_ ? period_ : 1.0f / increment_; }

 private:
  inline bool TickExternal(bool clock, bool reset) {
    ++elapsed_;
    if (reset) {
      if (running_ && elapsed_ < kSimultaneous) {
        // The reset came right behind the clock it belongs to.
        step_ = 0;
        reset_pending_ = false;
        return true;
      }
      reset_pending_ = true;
    }
    bool new_step = false;
    if (clock && (elapsed_ >= kDebounce || !running_)) {
      if (reset_pending_) {
        step_ = 0;
        reset_pending_ = false;
      } else {
        ++step_;
      }
      if (running_) {
        period_ = static_cast<float>(elapsed_);
      }
      running_ = true;
      elapsed_ = 0;
      new_step = true;
    } else if (elapsed_ > kTimeout) {
      running_ = false;
      elapsed_ = kTimeout;
    }
    phase_ = static_cast<float>(elapsed_) / period_;
    if (phase_ > kLastPhase) {
      phase_ = kLastPhase;
    }
    return new_step;
  }

  inline bool TickInternal(bool reset) {
    if (reset) {
      step_ = 0;
      phase_ = 0.0f;
      return true;
    }
    phase_ += increment_;
    if (phase_ >= 1.0f) {
      phase_ -= 1.0f;
      ++step_;
      return true;
    }
    return false;
  }

  static const uint32_t kTimeout = 48000;     // 1.5 s without a clock = stopped
  static const uint32_t kDebounce = 32;       // 1 ms
  static const uint32_t kSimultaneous = 160;  // 5 ms
  static const float kLastPhase;

  uint32_t step_;
  float phase_;
  float period_;
  float increment_;
  uint32_t elapsed_;
  bool external_;
  bool running_;
  bool reset_pending_;
};

}  // namespace mneme

#endif  // MNEME_TRANSPORT_H_
