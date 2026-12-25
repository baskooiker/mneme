// One CV output: plays its take, follows its knob, varies, and holds.

#ifndef MNEME_CV_CHANNEL_H_
#define MNEME_CV_CHANNEL_H_

#include <cmath>

#include "mneme/common.h"
#include "mneme/recorder.h"

namespace mneme {

enum Speed { SPEED_QUARTER, SPEED_NORMAL, SPEED_QUADRUPLE, SPEED_LAST };
enum Range { RANGE_2V, RANGE_5V, RANGE_BIPOLAR, RANGE_LAST };

// Notices when a knob is being turned, and when it has been left alone.
class KnobTracker {
 public:
  void Init(float position) {
    anchor_ = rest_ = position;
    moving_ = false;
    idle_ = 0;
    settle_ = 0;
  }

  // The knob has just been let go: what it still moves while the hand leaves
  // it, and while its reading settles, is not a new movement.
  void LetGo(float position) {
    Init(position);
    settle_ = static_cast<int>(kBlockRate * 0.2f);
  }

  // Call once per block. Returns true at the moment a movement starts.
  bool Process(float position) {
    float threshold = moving_ ? 0.003f : 0.012f;
    bool started = false;
    if (settle_) {
      --settle_;
      anchor_ = rest_ = position;
      return false;
    }
    if (fabsf(position - anchor_) > threshold) {
      started = !moving_;
      if (started) {
        rest_ = anchor_;
      }
      moving_ = true;
      anchor_ = position;
      idle_ = 0;
    } else if (moving_ && ++idle_ > static_cast<int>(kBlockRate * 0.5f)) {
      moving_ = false;
      anchor_ = position;
    }
    return started;
  }

  inline bool moving() const { return moving_; }
  // Where the knob was before the movement started.
  inline float rest() const { return rest_; }

 private:
  float anchor_;
  float rest_;
  bool moving_;
  int idle_;
  int settle_;
};

class CvChannel {
 public:
  void Init(Rng* rng) {
    rng_ = rng;
    speed_ = SPEED_NORMAL;
    range_ = RANGE_5V;
    live_ = 0.0f;
    smooth_ = raw_ = held_ = 0.0f;
    step_ = beat_ = playback_step_ = 0xffffffff;
    was_stepped_ = was_playing_ = false;
    Calm();
  }

  inline void set_speed(Speed speed) { speed_ = speed; }
  inline void set_range(Range range) { range_ = range; }
  inline Speed speed() const { return speed_; }
  inline Range range() const { return range_; }

  // Drop all variation and return to the take as it was recorded.
  void Calm() {
    amount_ = 0.0f;
    bend_[0] = bend_[1] = 0.0f;
    swap_ = 0;
  }

  // Return from live play at once, for when a new take starts to play.
  void EndLive() { live_ = 0.0f; }

  // Once per block: live play and the build-up of the variation.
  void UpdateControls(bool moving, bool evolving) {
    if (moving) {
      live_ += (1.0f - live_) * 0.02f;    // 8 ms
      Calm();
    } else {
      live_ -= live_ * 0.0015f;           // 100 ms
      if (live_ < 0.001f) {
        live_ = 0.0f;
      }
      if (evolving) {
        amount_ += 1.0f / (kVariationTime * kBlockRate);
        if (amount_ > 1.0f) {
          amount_ = 1.0f;
        }
      }
    }
  }

  // Everything but the gate, 0..1 plus CV input. Call at least once per block,
  // and at every new step.
  float Render(
      const TakePool& pool,
      const Take& take,
      bool recording,
      bool stepped,      // for a channel that has no take, or is recording
      float knob,
      float cv,
      int window,        // beats of the take that are played
      bool evolving,
      uint32_t step,
      float phase) {
    float value = knob;
    uint32_t playback_step = 0;
    bool playing = !recording && take.valid();
    if (playing) {
      stepped = take.stepped;
      value = Play(pool, take, window, evolving, step, phase, &playback_step);
      value += (knob - value) * live_;
    }
    value = Clamp(value, 0.0f, 1.0f) + cv;

    if (stepped) {
      // Only take a new value when a 16th starts, of the song or of the take.
      // A take that starts to play in the middle of one waits for the next.
      if (step != step_ || !was_stepped_ ||
          (playing == was_playing_ && playback_step != playback_step_)) {
        smooth_ = value;
      }
    } else {
      // Hide the resolution of the converters and the seam of the loop.
      smooth_ += (value - smooth_) * 0.3f;
    }
    was_stepped_ = stepped;
    was_playing_ = playing;
    step_ = step;
    playback_step_ = playback_step;
    raw_ = stepped ? smooth_ : value;
    return smooth_;
  }

  // The voltage. A paired channel only moves when its gate goes high.
  float Output(bool paired, bool trigger) {
    if (!paired) {
      held_ = smooth_;
    } else if (trigger) {
      held_ = raw_;
    }
    return ToVolts(held_);
  }

  inline float amount() const { return amount_; }
  inline float live() const { return live_; }

  float ToVolts(float value) const {
    if (range_ == RANGE_BIPOLAR) {
      return Clamp(value * 10.0f - 5.0f, -5.0f, 5.0f);
    }
    float top = range_ == RANGE_2V ? 2.0f : 5.0f;
    return Clamp(value, 0.0f, 1.0f) * top;
  }

 private:
  float Play(
      const TakePool& pool,
      const Take& take,
      int window,
      bool evolving,
      uint32_t step,
      float phase,
      uint32_t* playback_step) {
    float f = phase * kFramesPerStep;
    uint32_t frame = step * kFramesPerStep;
    if (speed_ == SPEED_QUADRUPLE) {
      frame *= 4;
      f *= 4.0f;
    } else if (speed_ == SPEED_QUARTER) {
      f = (f + static_cast<float>((step & 3) * kFramesPerStep)) * 0.25f;
      frame = (step >> 2) * kFramesPerStep;
    }
    uint32_t whole = static_cast<uint32_t>(f);
    float fraction = f - static_cast<float>(whole);
    frame += whole;

    uint32_t length = take.beats * kFramesPerBeat;
    uint32_t loop = window < take.beats ? window * kFramesPerBeat : length;
    uint32_t position = (frame % loop + loop - take.origin % loop) % loop;

    uint32_t beat = frame / kFramesPerBeat;
    if (beat != beat_) {
      beat_ = beat;
      NextBeat(evolving, loop / kFramesPerBeat);
    }
    *playback_step = frame / kFramesPerStep;

    float along = static_cast<float>(frame % kFramesPerBeat) / kFramesPerBeat;
    if (take.stepped) {
      position -= position % kFramesPerStep;
      fraction = 0.0f;
    }
    if (swap_) {
      position = (position + swap_ * kFramesPerBeat) % loop;
    }
    float bend = bend_[0] + (bend_[1] - bend_[0]) * along * along * (3.0f - 2.0f * along);
    return pool.Read(take, position, fraction) + bend * kBendDepth;
  }

  void NextBeat(bool evolving, int beats) {
    if (!evolving) {
      bend_[0] = bend_[1];
      return;
    }
    bend_[0] = bend_[1];
    bend_[1] = bend_[1] * 0.5f + rng_->Bipolar() * 0.75f * amount_;
    swap_ = 0;
    if (beats > 1 && rng_->Uniform() < kSwapChance * amount_) {
      swap_ = 1 + rng_->Below(beats - 1);
    }
  }

  static const float kVariationTime;  // seconds until the variation is full
  static const float kBendDepth;
  static const float kSwapChance;     // per beat

  Rng* rng_;
  Speed speed_;
  Range range_;
  float live_;
  float amount_;
  float bend_[2];
  int swap_;
  float smooth_;
  float raw_;
  float held_;
  uint32_t step_;
  uint32_t playback_step_;
  uint32_t beat_;
  bool was_stepped_;
  bool was_playing_;
};

}  // namespace mneme

#endif  // MNEME_CV_CHANNEL_H_
