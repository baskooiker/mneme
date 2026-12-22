// Three-channel percussion generator. C++ version of prototype/gates.py.
//
// Every channel holds a set of hits in a two-bar pattern. A step is scored on
// the groove, on what the linked channel is playing, and on a random part that
// is re-rolled when the density moves. No channel has a fixed role.

#ifndef MNEME_PERCUSSION_H_
#define MNEME_PERCUSSION_H_

#include "mneme/common.h"

namespace mneme {

const int kPatternSteps = 32;

enum Relation { RELATION_INDEPENDENT, RELATION_TOGETHER, RELATION_COUNTER };

enum GateShape { GATE_SHORT, GATE_REGULAR, GATE_TIE };

struct PercussionChannel {
  uint32_t hits;                   // bit per step
  uint8_t length;                  // 1..32
  uint8_t straight;                // index of the style at either end of the
  uint8_t syncopated;              // groove
  bool falling;                    // the density went down last
  float straight_weight[kStepsPerBar];     // of both styles, looked up
  float syncopated_weight[kStepsPerBar];
  float roll[kPatternSteps];
  uint8_t shape[kPatternSteps];
  uint8_t tie[kPatternSteps];
};

// Patterns and their rules. Plain data, so that a new scene can be prepared in
// a copy.
class Pattern {
 public:
  void Init(Rng* rng);

  // Move the number of hits of a channel one closer to the target.
  // Returns false when there is nothing left to do.
  bool Approach(int channel, int target);
  void SetLength(int channel, int length);

  // Move at most one hit to a better step.
  void Evolve(int channel);

  // Choose the next groove, pair and relation.
  void NextScene();
  // Glide towards the groove of the scene. Once per bar.
  void Glide();
  // Forget the hits and jump to the groove of the scene.
  void Restart();

  int count(int channel) const;
  inline const PercussionChannel& channel(int i) const { return channel_[i]; }
  inline bool hit(int channel, uint32_t step) const {
    const PercussionChannel& c = channel_[channel];
    return (c.hits >> (step % c.length)) & 1;
  }
  // Length of the gate that starts at this step, in steps.
  float GateLength(int channel, uint32_t step) const;

  inline float groove() const { return groove_; }
  inline Relation relation() const { return relation_; }
  inline int lead() const { return lead_; }
  inline int follower() const { return follower_; }
  void Link(int lead, int follower, Relation relation) {
    lead_ = lead;
    follower_ = follower;
    relation_ = relation;
  }
  void set_groove(float groove) { groove_ = groove_target_ = groove; }

 private:
  // Score of a step without the influence of other channels.
  inline float OwnScore(int channel, int step) const {
    const PercussionChannel& c = channel_[channel];
    float a = c.straight_weight[step % kStepsPerBar];
    float b = c.syncopated_weight[step % kStepsPerBar];
    return a + (b - a) * groove_ + c.roll[step];
  }
  uint32_t Accents(int channel) const;
  void ScoreAll(int channel, float* score) const;
  void Reroll(int channel, int step);
  void DealStyle(int channel);

  Rng* rng_;
  PercussionChannel channel_[kNumGates];
  float groove_;                   // 0 straight, 1 syncopated
  float groove_target_;
  Relation relation_;
  int lead_;
  int follower_;
};

class Percussion {
 public:
  void Init(Rng* rng);

  // Once per block. Does a small part of the pending work, so that a block
  // never takes long.
  void UpdateControls(const float* density);

  // A new step starts.
  void Step(uint32_t step);

  // Once per sample. Bit i of the result is the state of gate i.
  inline uint8_t Tick(uint32_t step, float phase, bool running) {
    if (!running) {
      return 0;
    }
    uint8_t gates = 0;
    for (int i = 0; i < kNumGates; ++i) {
      if (on_[i]) {
        float age = static_cast<float>(static_cast<int32_t>(step - started_[i])) + phase;
        if (age < 0.0f || age >= gate_length_[i]) {
          on_[i] = false;
        } else {
          gates |= 1 << i;
        }
      }
    }
    return gates;
  }

  // Bit i is set if gate i has just been started by Step().
  inline uint8_t triggers() const { return triggers_; }

  void SetLength(int channel, int length);
  inline int length(int channel) const {
    return pattern_.channel(channel).length;
  }

  // Prepare a new scene, which starts at the next bar.
  void RequestScene();

  inline void set_frozen(bool frozen) { frozen_ = frozen; }
  inline bool frozen() const { return frozen_; }
  inline const Pattern& pattern() const { return pattern_; }
  inline Pattern* mutable_pattern() { return &pattern_; }

 private:
  int Target(int channel, float density);

  Rng* rng_;
  Pattern pattern_;
  Pattern next_;                   // being prepared after RequestScene()
  bool preparing_;
  bool ready_;
  bool frozen_;
  int target_[kNumGates];
  int worker_;                     // channel whose density is updated next
  int evolve_;                     // channels that still have to evolve
  int bars_;
  bool on_[kNumGates];
  uint32_t started_[kNumGates];
  float gate_length_[kNumGates];
  uint8_t triggers_;
};

}  // namespace mneme

#endif  // MNEME_PERCUSSION_H_
