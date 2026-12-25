// Takes: recorded knob movements, tied to the song position.

#ifndef MNEME_RECORDER_H_
#define MNEME_RECORDER_H_

#include "mneme/common.h"

namespace mneme {

const int kFramesPerStep = 64;
const int kFramesPerBeat = kFramesPerStep * kStepsPerBeat;
const int kMaxBeats = 16;
// The ring has some spare beats, so that letting go of the button a bit late
// does not overwrite the start of a take of maximum length.
const int kRingFrames = (kMaxBeats + 4) * kFramesPerBeat;

struct Take {
  uint32_t origin;     // song position at which the take starts, in frames
  uint32_t ring;       // where that frame is in the buffer
  uint8_t beats;       // 0: no take
  uint8_t stepped;
  uint8_t slot;        // buffer that holds the samples
  uint8_t padding;

  inline bool valid() const { return beats != 0; }
};

// Buffers for the takes of the four channels, the one being recorded, and the
// one that was replaced last.
class TakePool {
 public:
  void Init() {
    for (int i = 0; i < kNumCvs + 2; ++i) {
      take_[i].origin = take_[i].ring = 0;
      take_[i].beats = take_[i].stepped = take_[i].padding = 0;
      take_[i].slot = i;
    }
    last_ = -1;
  }

  inline const Take& take(int channel) const { return take_[channel]; }
  inline Take* mutable_take(int channel) { return &take_[channel]; }
  inline Take* scratch() { return &take_[kNumCvs]; }
  inline uint16_t* buffer(const Take& take) { return buffer_[take.slot]; }
  inline const uint16_t* buffer(const Take& take) const {
    return buffer_[take.slot];
  }

  // The scratch take becomes the take of a channel. The old one can be undone.
  void Commit(int channel) {
    Take old = take_[channel];
    Take undo = take_[kNumCvs + 1];
    take_[channel] = take_[kNumCvs];
    take_[kNumCvs + 1] = old;
    take_[kNumCvs] = undo;
    take_[kNumCvs].beats = 0;
    last_ = channel;
  }

  // Swap with the take that was there before. Twice is a redo.
  // Returns the channel that changed, or -1.
  int Undo() {
    if (last_ >= 0) {
      Take t = take_[last_];
      take_[last_] = take_[kNumCvs + 1];
      take_[kNumCvs + 1] = t;
    }
    return last_;
  }

  void Clear(int channel) {
    take_[kNumCvs].beats = 0;
    Commit(channel);
  }

  // Read frame `frame` of a take, 0 <= frame < beats * kFramesPerBeat.
  inline float Read(const Take& take, uint32_t frame, float fraction) const {
    const uint16_t* b = buffer_[take.slot];
    uint32_t length = take.beats * kFramesPerBeat;
    uint32_t next = frame + 1 < length ? frame + 1 : frame;
    float a = b[(take.ring + frame) % kRingFrames];
    float c = b[(take.ring + next) % kRingFrames];
    return (a + (c - a) * fraction) / 65535.0f;
  }

 private:
  Take take_[kNumCvs + 2];  // four channels, scratch, undo
  uint16_t buffer_[kNumCvs + 2][kRingFrames] __attribute__((aligned(4)));
  int last_;
};

enum RecorderState {
  RECORDER_IDLE,
  RECORDER_ARMED,
  RECORDER_RECORDING,
  RECORDER_FINISHING   // closed by the user, completed at the next Process()
};

// Length of the take for a recording of `frames`, in beats: 1, 2, 4, 8 or 16,
// so that every take keeps its place in the bar. The smallest that holds the
// recording, where letting go up to an eighth of the length late (and at least
// a 16th) does not count. 0 if it is too long for a take.
inline int TakeBeats(uint32_t frames) {
  for (int beats = 1; beats <= kMaxBeats; beats *= 2) {
    uint32_t late = beats * kFramesPerBeat / 8;
    if (late < static_cast<uint32_t>(kFramesPerStep)) {
      late = kFramesPerStep;
    }
    if (frames <= beats * kFramesPerBeat + late) {
      return beats;
    }
  }
  return 0;
}

class Recorder {
 public:
  void Init(TakePool* pool) {
    pool_ = pool;
    state_ = RECORDER_IDLE;
    channel_ = -1;
  }

  inline RecorderState state() const { return state_; }
  inline bool recording(int channel) const {
    return channel == channel_ && state_ >= RECORDER_RECORDING;
  }
  inline bool stepped() const { return stepped_; }

  void Arm() {
    if (state_ == RECORDER_IDLE) {
      state_ = RECORDER_ARMED;
    }
  }

  void Cancel() {
    state_ = RECORDER_IDLE;
    channel_ = -1;
  }

  // A knob started to move. `rest` is where it was before that.
  void Begin(int channel, bool stepped, float rest, uint32_t step, float phase) {
    channel_ = channel;
    stepped_ = stepped;
    state_ = RECORDER_RECORDING;
    start_ = Frame(step, phase);
    // Up to the first movement, the beat holds the position of the knob.
    uint32_t beat = start_ - start_ % kFramesPerBeat;
    last_ = beat;
    Fill(rest, start_ + 1);
    held_ = rest;
    held_step_ = step;
  }

  // Choose the part of the song that becomes the take. It starts at the beat
  // in which the knob started to move, and is 1, 2, 4, 8 or 16 beats long.
  void Close(uint32_t step, float phase) {
    if (state_ != RECORDER_RECORDING) {
      return;
    }
    // A movement that starts within a 16th before a beat belongs to that beat.
    uint32_t start_beat = (start_ + kFramesPerStep) / kFramesPerBeat;
    uint32_t end = Frame(step, phase);
    uint32_t start = start_beat * kFramesPerBeat;
    int beats = TakeBeats(end > start ? end - start : 0);
    if (beats == 0) {
      // Too long: keep the last beats.
      beats = kMaxBeats;
      start_beat = (end + kFramesPerBeat / 2) / kFramesPerBeat - kMaxBeats;
    }
    start_beat_ = start_beat;
    end_beat_ = start_beat + beats;
    state_ = RECORDER_FINISHING;
  }

  // Write the knob position. Returns the channel of a take that was completed,
  // or -1.
  int Process(float value, uint32_t step, float phase) {
    if (state_ < RECORDER_RECORDING) {
      return -1;
    }
    uint32_t now = Frame(step, phase);
    if (now + 1 < last_) {
      // The song position jumped back.
      Cancel();
      return -1;
    }
    if (stepped_) {
      if (step != held_step_) {
        // Finish the previous step before sampling the next one.
        Fill(held_, step * kFramesPerStep);
        held_ = value;
        held_step_ = step;
      }
      value = held_;
    }
    if (state_ == RECORDER_FINISHING) {
      // The rest of the take holds the last position of the knob.
      Fill(value, end_beat_ * kFramesPerBeat);
      Take* take = pool_->scratch();
      take->beats = end_beat_ - start_beat_;
      take->origin = start_beat_ * kFramesPerBeat;
      take->ring = (start_beat_ * kFramesPerBeat) % kRingFrames;
      take->stepped = stepped_;
      int channel = channel_;
      pool_->Commit(channel);
      Cancel();
      return channel;
    }
    Fill(value, now + 1);
    return -1;
  }

 private:
  static inline uint32_t Frame(uint32_t step, float phase) {
    return step * kFramesPerStep + static_cast<uint32_t>(phase * kFramesPerStep);
  }

  // Write all frames from the last one written up to, not including, `end`.
  void Fill(float value, uint32_t end) {
    uint16_t* b = pool_->buffer(*pool_->scratch());
    uint16_t v = static_cast<uint16_t>(Clamp(value, 0.0f, 1.0f) * 65535.0f);
    if (end > last_ + kRingFrames) {
      last_ = end - kRingFrames;
    }
    for (; last_ < end; ++last_) {
      b[last_ % kRingFrames] = v;
    }
  }

  TakePool* pool_;
  RecorderState state_;
  int channel_;
  bool stepped_;
  float held_;
  uint32_t held_step_;
  uint32_t start_;
  uint32_t last_;
  uint32_t start_beat_;
  uint32_t end_beat_;
};

}  // namespace mneme

#endif  // MNEME_RECORDER_H_
