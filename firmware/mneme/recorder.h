// Takes: recorded knob movements, tied to the song position.

#ifndef MNEME_RECORDER_H_
#define MNEME_RECORDER_H_

#include <cstring>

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
  uint8_t reserved;
  uint8_t slot;        // buffer that holds the samples
  uint8_t padding;

  inline bool valid() const { return beats != 0; }
};

// The part of a take that plays, in frames, when only the first `window` beats
// of the takes are played.
inline uint32_t TakeLoop(const Take& take, int window) {
  return (window < take.beats ? window : take.beats) * kFramesPerBeat;
}

// The frame of a take that plays at frame `frame` of the song.
inline uint32_t TakePosition(const Take& take, uint32_t loop, uint32_t frame) {
  return (frame % loop + loop - take.origin % loop) % loop;
}

// Buffers for the takes of the four channels, the one being recorded, and the
// one that was replaced last.
class TakePool {
 public:
  void Init() {
    for (int i = 0; i < kNumCvs + 2; ++i) {
      take_[i].origin = take_[i].ring = 0;
      take_[i].beats = take_[i].reserved = take_[i].padding = 0;
      take_[i].slot = i;
    }
    last_ = -1;
    copied_ = kRingFrames;
    copy_from_ = copy_to_ = 0;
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
    FinishCopy();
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
    FinishCopy();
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

  // Keep the take of a channel as it is now, for Undo(), before it is written
  // to. The copy is made in parts, by CopyStep(): do not write to the take
  // while copying().
  void Snapshot(int channel) {
    FinishCopy();
    Take* undo = &take_[kNumCvs + 1];
    uint8_t slot = undo->slot;
    *undo = take_[channel];
    undo->slot = slot;
    copy_from_ = take_[channel].slot;
    copy_to_ = slot;
    copied_ = 0;
    last_ = channel;
  }

  inline bool copying() const { return copied_ < kRingFrames; }

  // Once per block.
  void CopyStep() {
    if (copying()) {
      int n = kRingFrames - copied_;
      if (n > kCopyFrames) {
        n = kCopyFrames;
      }
      memcpy(&buffer_[copy_to_][copied_], &buffer_[copy_from_][copied_],
             n * sizeof(uint16_t));
      copied_ += n;
    }
  }

  void FinishCopy() {
    while (copying()) {
      CopyStep();
    }
  }

  inline void Write(const Take& take, uint32_t frame, float value) {
    buffer_[take.slot][(take.ring + frame) % kRingFrames] =
        static_cast<uint16_t>(Clamp(value, 0.0f, 1.0f) * 65535.0f);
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
  static const int kCopyFrames = 256;

  Take take_[kNumCvs + 2];  // four channels, scratch, undo
  uint16_t buffer_[kNumCvs + 2][kRingFrames] __attribute__((aligned(4)));
  int last_;
  int copied_;
  int copy_from_;
  int copy_to_;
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
  void Begin(int channel, float rest, uint32_t step, float phase) {
    channel_ = channel;
    state_ = RECORDER_RECORDING;
    start_ = Frame(step, phase);
    // Up to the first movement, the beat holds the position of the knob.
    uint32_t beat = start_ - start_ % kFramesPerBeat;
    last_ = beat;
    Fill(rest, start_ + 1);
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
    if (state_ == RECORDER_FINISHING) {
      // The rest of the take holds the last position of the knob.
      Fill(value, end_beat_ * kFramesPerBeat);
      Take* take = pool_->scratch();
      take->beats = end_beat_ - start_beat_;
      take->origin = start_beat_ * kFramesPerBeat;
      take->ring = (start_beat_ * kFramesPerBeat) % kRingFrames;
      take->reserved = 0;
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
  uint32_t start_;
  uint32_t last_;
  uint32_t start_beat_;
  uint32_t end_beat_;
};

// Overdub: writes what a channel plays, its knob, over the part of its take
// that plays.
// The take keeps its length and its place in the bar.
class Overdub {
 public:
  void Init(TakePool* pool) {
    pool_ = pool;
    armed_ = false;
    channel_ = -1;
    started_ = false;
    last_ = loop_ = 0;
    value_ = 0.0f;
  }

  inline bool armed() const { return armed_; }
  inline int channel() const { return channel_; }
  inline bool writing(int channel) const {
    return channel_ >= 0 && channel == channel_;
  }

  void Arm() {
    armed_ = true;
    channel_ = -1;
  }

  // A knob started to move: its channel is the one that is written, if it has
  // a take. The take as it was can be brought back with TakePool::Undo().
  bool Begin(int channel) {
    if (!armed_ || channel_ >= 0 || !pool_->take(channel).valid()) {
      return false;
    }
    pool_->Snapshot(channel);
    channel_ = channel;
    started_ = false;
    return true;
  }

  // Returns the channel that was written, or -1.
  int End() {
    int channel = channel_;
    if (channel >= 0 && started_ && pool_->take(channel).valid() &&
        TakeLoop(pool_->take(channel), kMaxBeats) >= loop_) {
      // Glide into what follows.
      const Take& take = pool_->take(channel);
      for (int i = 1; i <= kGlide; ++i) {
        Mix(take, (last_ + i) % loop_, i);
      }
    }
    armed_ = false;
    channel_ = -1;
    started_ = false;
    return channel;
  }

  // Write `value`, what the channel plays, at the song position. `window` is
  // the number of beats of the takes that are played.
  void Process(float value, int window, uint32_t step, float phase) {
    if (channel_ < 0 || pool_->copying()) {
      return;
    }
    const Take& take = pool_->take(channel_);
    if (!take.valid()) {
      channel_ = -1;
      return;
    }
    uint32_t loop = TakeLoop(take, window);
    uint32_t position = TakePosition(
        take, loop,
        step * kFramesPerStep + static_cast<uint32_t>(phase * kFramesPerStep));
    uint32_t gap = (position + loop - last_ % loop) % loop;
    value_ = value;
    if (!started_ || loop != loop_ || gap > 2 * kFramesPerStep) {
      // The first frame, or the song or the loop jumped: glide into the new
      // value from what comes before it.
      loop_ = loop;
      for (int i = 1; i <= kGlide; ++i) {
        Mix(take, (position + loop - i) % loop, i);
      }
      started_ = true;
    } else {
      for (; gap > 1; --gap) {
        last_ = (last_ + 1) % loop;
        pool_->Write(take, last_, value);
      }
    }
    last_ = position;
    pool_->Write(take, position, value);
  }

 private:
  // Frame `frame` becomes a mix of the last value and what it holds, with
  // more of the latter for a larger `distance` from what was written.
  void Mix(const Take& take, uint32_t frame, int distance) {
    float old = pool_->Read(take, frame, 0.0f);
    float amount = static_cast<float>(distance) / (kGlide + 1);
    pool_->Write(take, frame, value_ + (old - value_) * amount);
  }

  static const int kGlide = 16;   // frames: a quarter of a 16th

  TakePool* pool_;
  bool armed_;
  int channel_;
  bool started_;
  uint32_t last_;
  uint32_t loop_;
  float value_;
};

}  // namespace mneme

#endif  // MNEME_RECORDER_H_
