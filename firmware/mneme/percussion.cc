#include "mneme/percussion.h"

namespace mneme {

const int kNumStyles = 6;
const int kStyleSize = 8;
const uint8_t kEnd = 0xff;

// Preferred 16ths in one bar, strongest first.
const uint8_t straight_styles[kNumStyles][kStyleSize] = {
  { 0, 8, 4, 12, kEnd, kEnd, kEnd, kEnd },     // four on the floor
  { 2, 10, 6, 14, kEnd, kEnd, kEnd, kEnd },    // offbeats
  { 4, 12, 14, 6, kEnd, kEnd, kEnd, kEnd },    // backbeat
  { 0, 4, 8, 12, 2, 6, 10, 14 },               // eighths
  { 2, 6, 10, 14, 3, 7, 11, 15 },              // offbeat pairs
  { 0, 8, 10, 2, kEnd, kEnd, kEnd, kEnd },     // half time
};

const uint8_t syncopated_styles[kNumStyles][kStyleSize] = {
  { 0, 6, 3, 8, 14, 11, kEnd, kEnd },          // 3+3+2
  { 0, 3, 6, 9, 12, kEnd, kEnd, kEnd },        // threes from the one
  { 2, 5, 8, 11, 14, kEnd, kEnd, kEnd },       // threes from the offbeat
  { 0, 3, 6, 10, 12, kEnd, kEnd, kEnd },       // son clave
  { 4, 12, 7, 15, kEnd, kEnd, kEnd, kEnd },    // pushed backbeat
  { 3, 11, 6, 14, kEnd, kEnd, kEnd, kEnd },    // late offbeats
};

const float kRoll = 0.22f;         // random part, the same in both bars
const float kBarRoll = 0.08f;      // what makes bar 2 differ from bar 1
const float kLink = 1.5f;          // pull to, or push from, the linked channel
const float kSwapMargin = 0.15f;   // a hit only moves for a clear improvement
const float kGlide = 1.0f / 6.0f;  // change of the groove per bar
const int kBarsPerScene = 8;

const float kShortChance = 0.2f;
const float kTieChance = 0.3f;
const int kMaxTie = 3;

const float kDensityHysteresis = 0.2f;

static void LookUpStyle(const uint8_t* style, float* weight) {
  for (int s = 0; s < kStepsPerBar; ++s) {
    weight[s] = s & 1 ? 0.2f : 0.35f;
  }
  for (int i = 0; i < kStyleSize && style[i] != kEnd; ++i) {
    weight[style[i]] = 1.0f - 0.05f * static_cast<float>(i);
  }
}

void Pattern::Init(Rng* rng) {
  rng_ = rng;
  groove_ = groove_target_ = 0.0f;
  relation_ = RELATION_INDEPENDENT;
  lead_ = 0;
  follower_ = 1;
  for (int i = 0; i < kNumGates; ++i) {
    PercussionChannel* c = &channel_[i];
    c->hits = 0;
    c->length = kPatternSteps;
    c->straight = c->syncopated = kEnd;
    c->falling = false;
  }
  for (int i = 0; i < kNumGates; ++i) {
    DealStyle(i);
    for (int s = 0; s < kPatternSteps / 2; ++s) {
      Reroll(i, s);
    }
  }
}

int Pattern::count(int channel) const {
  return __builtin_popcount(channel_[channel].hits);
}

// The stronger half of the hits of a channel.
uint32_t Pattern::Accents(int channel) const {
  uint32_t hits = channel_[channel].hits;
  float score[kPatternSteps];
  for (int s = 0; s < kPatternSteps; ++s) {
    if (hits >> s & 1) {
      score[s] = OwnScore(channel, s);
    }
  }
  // Remove the weaker half.
  for (int n = __builtin_popcount(hits) / 2; n > 0; --n) {
    int worst = -1;
    for (int s = 0; s < kPatternSteps; ++s) {
      if ((hits >> s & 1) && (worst < 0 || score[s] < score[worst])) {
        worst = s;
      }
    }
    hits &= ~(1UL << worst);
  }
  return hits;
}

void Pattern::ScoreAll(int channel, float* score) const {
  uint32_t mask = 0;
  float link = 0.0f;
  if (relation_ == RELATION_TOGETHER && channel == follower_) {
    mask = Accents(lead_);
    link = kLink;
  } else if (relation_ == RELATION_COUNTER &&
             (channel == follower_ || channel == lead_)) {
    mask = channel_[channel == lead_ ? follower_ : lead_].hits;
    link = -kLink;
  }
  for (int s = 0; s < channel_[channel].length; ++s) {
    score[s] = OwnScore(channel, s) + ((mask >> s) & 1 ? link : 0.0f);
  }
}

void Pattern::Reroll(int channel, int step) {
  PercussionChannel* c = &channel_[channel];
  float value = rng_->Bipolar() * kRoll;
  for (int s = step; s < kPatternSteps; s += kStepsPerBar) {
    if (c->hits >> s & 1) {
      continue;
    }
    c->roll[s] = value + rng_->Bipolar() * kBarRoll;
    float u = rng_->Uniform();
    c->shape[s] = u < kShortChance
        ? GATE_SHORT
        : (u < kShortChance + kTieChance ? GATE_TIE : GATE_REGULAR);
    c->tie[s] = 1 + rng_->Below(kMaxTie);
  }
}

// Give a channel styles that no channel is using.
void Pattern::DealStyle(int channel) {
  int straight, syncopated;
  bool taken;
  do {
    straight = rng_->Below(kNumStyles);
    taken = false;
    for (int i = 0; i < kNumGates; ++i) {
      taken = taken || channel_[i].straight == straight;
    }
  } while (taken);
  do {
    syncopated = rng_->Below(kNumStyles);
    taken = false;
    for (int i = 0; i < kNumGates; ++i) {
      taken = taken || channel_[i].syncopated == syncopated;
    }
  } while (taken);
  channel_[channel].straight = straight;
  channel_[channel].syncopated = syncopated;
  LookUpStyle(straight_styles[straight], channel_[channel].straight_weight);
  LookUpStyle(syncopated_styles[syncopated], channel_[channel].syncopated_weight);
}

bool Pattern::Approach(int channel, int target) {
  PercussionChannel* c = &channel_[channel];
  int n = count(channel);
  if (n == target) {
    return false;
  }
  bool up = n < target;
  // Everything that is not playing gets re-rolled, so what comes back is new.
  for (int s = 0; s < kStepsPerBar; ++s) {
    Reroll(channel, s);
  }
  if (up && c->falling) {
    DealStyle(channel);
  }
  c->falling = !up;

  float score[kPatternSteps];
  ScoreAll(channel, score);
  int best = -1;
  for (int s = 0; s < c->length; ++s) {
    bool playing = c->hits >> s & 1;
    if (playing == up) {
      continue;
    }
    if (best < 0 || (up ? score[s] > score[best] : score[s] < score[best])) {
      best = s;
    }
  }
  if (best < 0) {
    return false;
  }
  c->hits ^= 1UL << best;
  return true;
}

void Pattern::SetLength(int channel, int length) {
  PercussionChannel* c = &channel_[channel];
  c->length = length;
  if (length < kPatternSteps) {
    c->hits &= (1UL << length) - 1;
  }
}

void Pattern::Evolve(int channel) {
  PercussionChannel* c = &channel_[channel];
  Reroll(channel, rng_->Below(kStepsPerBar));
  float score[kPatternSteps];
  ScoreAll(channel, score);
  int worst = -1;
  int best = -1;
  for (int s = 0; s < c->length; ++s) {
    if (c->hits >> s & 1) {
      if (worst < 0 || score[s] < score[worst]) {
        worst = s;
      }
    } else if (best < 0 || score[s] > score[best]) {
      best = s;
    }
  }
  if (worst >= 0 && best >= 0 && score[best] - score[worst] >= kSwapMargin) {
    c->hits ^= (1UL << worst) | (1UL << best);
  }
}

void Pattern::NextScene() {
  float u = rng_->Uniform();
  groove_target_ = u < 0.4f ? 0.0f : (u < 0.8f ? 1.0f : 0.5f);
  relation_ = static_cast<Relation>((relation_ + 1 + rng_->Below(2)) % 3);
  lead_ = rng_->Below(kNumGates);
  follower_ = (lead_ + 1 + rng_->Below(kNumGates - 1)) % kNumGates;
}

void Pattern::Glide() {
  if (groove_ < groove_target_ - kGlide) {
    groove_ += kGlide;
  } else if (groove_ > groove_target_ + kGlide) {
    groove_ -= kGlide;
  } else {
    groove_ = groove_target_;
  }
}

void Pattern::Restart() {
  groove_ = groove_target_;
  for (int i = 0; i < kNumGates; ++i) {
    channel_[i].hits = 0;
    channel_[i].falling = false;
    DealStyle(i);
  }
}

float Pattern::GateLength(int channel, uint32_t step) const {
  const PercussionChannel& c = channel_[channel];
  int s = step % c.length;
  if (c.shape[s] == GATE_SHORT) {
    return 1.0f / 3.0f;
  }
  int tied = 0;
  if (c.shape[s] == GATE_TIE) {
    // Hold through the empty steps that follow, never into the next hit.
    while (tied < c.tie[s] && !hit(channel, step + tied + 1)) {
      ++tied;
    }
  }
  return static_cast<float>(tied) + 0.5f;
}

void Percussion::Init(Rng* rng) {
  rng_ = rng;
  pattern_.Init(rng);
  pattern_.NextScene();
  pattern_.Restart();
  next_ = pattern_;
  preparing_ = ready_ = frozen_ = false;
  worker_ = 0;
  evolve_ = 0;
  bars_ = 0;
  triggers_ = 0;
  for (int i = 0; i < kNumGates; ++i) {
    target_[i] = 0;
    on_[i] = false;
    started_[i] = 0;
    gate_length_[i] = 0.0f;
  }
}

int Percussion::Target(int channel, float density) {
  int length = pattern_.channel(channel).length;
  // A margin at both ends, so that silence and a full pattern are reachable.
  float scaled = Clamp((density - 0.02f) / 0.96f, 0.0f, 1.0f) * length;
  float current = static_cast<float>(target_[channel]);
  if (scaled > current + 0.5f + kDensityHysteresis) {
    target_[channel] = static_cast<int>(scaled - kDensityHysteresis + 0.5f);
  } else if (scaled < current - 0.5f - kDensityHysteresis) {
    target_[channel] = static_cast<int>(scaled + kDensityHysteresis + 0.5f);
  }
  if (target_[channel] > length) {
    target_[channel] = length;
  }
  return target_[channel];
}

void Percussion::UpdateControls(const float* density) {
  int i = worker_;
  worker_ = (worker_ + 1) % (kNumGates + 1);
  if (i < kNumGates) {
    pattern_.Approach(i, Target(i, density[i]));
    return;
  }
  // Every fourth block is for the slow work.
  if (preparing_) {
    bool busy = false;
    // The lead of a pair first, because the other channel listens to it.
    int lead = next_.lead();
    for (int c = 0; c < kNumGates && !busy; ++c) {
      int channel = (lead + c) % kNumGates;
      busy = next_.Approach(channel, target_[channel]);
    }
    if (!busy) {
      preparing_ = false;
      ready_ = true;
    }
  } else if (evolve_) {
    --evolve_;
    pattern_.Evolve(evolve_);
  }
}

void Percussion::RequestScene() {
  next_ = pattern_;
  next_.NextScene();
  next_.Restart();
  preparing_ = true;
  ready_ = false;
}

void Percussion::SetLength(int channel, int length) {
  pattern_.SetLength(channel, length);
  next_.SetLength(channel, length);
}

void Percussion::Step(uint32_t step) {
  if (step % kStepsPerBar == 0) {
    if (ready_) {
      pattern_ = next_;
      ready_ = false;
      bars_ = 0;
    } else if (!frozen_) {
      if (++bars_ >= kBarsPerScene) {
        bars_ = 0;
        pattern_.NextScene();
      }
      pattern_.Glide();
      evolve_ = kNumGates;
    }
  }
  triggers_ = 0;
  for (int i = 0; i < kNumGates; ++i) {
    if (pattern_.hit(i, step)) {
      on_[i] = true;
      started_[i] = step;
      gate_length_[i] = pattern_.GateLength(i, step);
      triggers_ |= 1 << i;
    }
  }
}

}  // namespace mneme
