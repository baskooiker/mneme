// Tests of the Mneme firmware logic on a PC. Every test starts with a fresh
// module at 120 BPM, synced to an external clock. Run without arguments for
// all tests, or name them.

#include <cstring>

#include "mneme/test/rig.h"

int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; \
  printf("  FAILED line %d: %s\n", __LINE__, #x); } } while (0)
#define NEAR(a, b, e) do { double a_ = (a), b_ = (b); if (!(fabs(a_ - b_) <= (e))) { \
  ++failures; printf("  FAILED line %d: %s = %f, expected %f\n", __LINE__, #a, a_, b_); } } while (0)

const int kX1 = 1, kX2 = 2;
int gate_knob_for_test(int g) { return g == 0 ? KNOB_T1 : (g == 1 ? KNOB_T2 : KNOB_T3); }
int Bits(uint32_t x) { return __builtin_popcount(x); }
uint32_t Hits(const Rig& r, int c) { return r.app.percussion().pattern().channel(c).hits; }

// Keep the gate patterns and the CV variation from changing during a test.
// The panel has no control for this.
void Freeze(Rig* r) {
  r->app.set_evolve(false);
  r->Run(1.14f);
}

void TestClock() {
  Rig r;
  CHECK(r.app.transport().step() < 3);         // the reset was followed
  uint32_t before = r.app.transport().step();
  size_t edges = r.clocks.size();
  r.Run(10.0f);
  CHECK(r.app.transport().step() - before == r.clocks.size() - edges);
  NEAR(r.app.transport().period(), 4000, 2);
  r.clock_on = false;
  r.Run(2.0f);
  CHECK(!r.app.transport().running());
  r.send_reset = true;
  r.Run(0.1f);
  r.clock_on = true;
  r.clock_phase = 0.99;
  r.Run(0.02f);
  CHECK(r.app.transport().running() && r.app.transport().step() == 0);
  // Time lost in a flash erase is made up for.
  r.RunTo(5, 0.3f);
  float position = r.app.transport().step() + r.app.transport().phase();
  r.app.Skip(32000 * 1.7f);
  NEAR(r.app.transport().step() + r.app.transport().phase(), position + 1.7f * 8, 0.01);
  // Internal tempo.
  r.clock_patched = r.reset_patched = false;
  r.Run(0.1f);
  before = r.app.transport().step();
  r.Run(10.0f);
  NEAR(r.app.transport().step() - before, 80, 1);
}

void TestKnobWithoutTake() {
  Rig r;
  r.Turn(KNOB_X1, 0.6f, 0.3f);
  r.Run(0.3f);
  NEAR(r.Volt(kX1), 3.0, 0.02);
  r.cv[KNOB_X1] = 1.0f;
  r.Run(0.3f);
  NEAR(r.Volt(kX1), 4.0, 0.05);
  r.cv[KNOB_X1] = 0.0f;
  r.Tap(BUTTON_6);                              // 0..5V to +-5V
  r.Run(0.3f);
  NEAR(r.Volt(kX1), 1.0, 0.04);
  r.Tap(BUTTON_6);                              // 0..2V
  r.Run(0.3f);
  NEAR(r.Volt(kX1), 1.2, 0.02);
}

// Records a rise, a rest and a fall in the first four beats of a bar.
void RecordGesture(Rig* r, int knob, float late = 0.0f) {
  r->NextBar();
  r->RunTo(r->app.transport().step() + 15, 0.5f);
  r->Press(BUTTON_REC);
  r->NextBar();
  r->Run(0.05f);
  r->Turn(knob, 0.9f, 0.45f);
  r->Run(0.5f);
  r->Turn(knob, 0.3f, 0.5f);
  uint32_t end = (r->app.transport().step() / 16 + 1) * 16;
  if (late < 0.0f) { r->RunTo(end - 1, 1.0f + late); } else { r->RunTo(end, late); }
  r->Release(BUTTON_REC);
  r->Run(0.3f);
}

void TestRecording() {
  for (int late = -1; late <= 1; ++late) {
    Rig r;
    Freeze(&r);
    RecordGesture(&r, KNOB_X1, late * 0.8f);
    const Take& take = r.app.takes().take(kX1);
    CHECK(take.valid() && take.beats == 4);
    CHECK(take.origin % (16 * kFramesPerStep) == 0);
    CHECK(!r.Lit(BUTTON_REC));
    r.NextBar();
    size_t start = r.volts[kX1].size();
    r.Run(8.0f);
    // It repeats every bar (64000 samples), including the part at rest.
    double worst = 0;
    for (size_t i = start + 100; i + 64000 < r.volts[kX1].size(); ++i) {
      double d = fabs(r.volts[kX1][i] - r.volts[kX1][i + 64000]);
      if (d > worst) worst = d;
    }
    NEAR(worst, 0, 0.05);
    NEAR(r.volts[kX1][start + 24000], 4.5, 0.05);     // resting at 0.9
    NEAR(r.volts[kX1][start + 60000], 1.5, 0.05);     // after the fall
    NEAR(r.volts[kX1][start + 500], 0.0, 0.05);       // the rest before it
  }
}

void TestLongRecording() {
  // Sixteen beats and a late release keep the start of the take.
  Rig r;
  Freeze(&r);
  r.NextBar();
  r.RunTo(r.app.transport().step() + 15, 0.5f);
  r.Press(BUTTON_REC);
  r.NextBar();
  uint32_t start = r.app.transport().step();
  r.Turn(KNOB_Y, 0.8f, 0.2f);
  r.Run(1.0f);
  r.Turn(KNOB_Y, 0.2f, 0.2f);
  r.RunTo(start + 64, 0.9f);
  r.Release(BUTTON_REC);
  CHECK(r.app.takes().take(0).beats == 16);
  CHECK(r.app.takes().take(0).origin == start * kFramesPerStep);
  r.RunTo(start + 128 + 4);
  NEAR(r.Volt(0), 4.0, 0.05);
  r.RunTo(start + 128 + 40);
  NEAR(r.Volt(0), 1.0, 0.05);

  // Longer: the last sixteen beats are kept.
  Rig q;
  Freeze(&q);
  q.NextBar();
  q.Press(BUTTON_REC);
  start = q.app.transport().step();
  q.Turn(KNOB_Y, 0.8f, 0.2f);
  q.RunTo(start + 98);
  q.Turn(KNOB_Y, 0.4f, 0.1f);
  q.RunTo(start + 112);
  q.Release(BUTTON_REC);
  q.Run(0.5f);
  CHECK(q.app.takes().take(0).beats == 16);
  CHECK(q.app.takes().take(0).origin == (start + 48) * kFramesPerStep);
  q.RunTo(start + 112 + 30);
  NEAR(q.Volt(0), 4.0, 0.05);
  q.RunTo(start + 112 + 60);
  NEAR(q.Volt(0), 2.0, 0.05);
}

void TestTakeLength() {
  const int beat = kFramesPerBeat;
  CHECK(TakeBeats(0) == 1 && TakeBeats(beat) == 1 && TakeBeats(beat + 60) == 1);
  CHECK(TakeBeats(beat + 70) == 2 && TakeBeats(2 * beat + 60) == 2);
  CHECK(TakeBeats(3 * beat) == 4 && TakeBeats(4 * beat + beat / 2) == 4);
  CHECK(TakeBeats(5 * beat) == 8 && TakeBeats(7 * beat + beat / 2) == 8);
  CHECK(TakeBeats(9 * beat) == 8 && TakeBeats(9 * beat + 1) == 16);
  CHECK(TakeBeats(18 * beat) == 16 && TakeBeats(18 * beat + 1) == 0);
}

// Play a gesture that starts and ends anywhere, at one clock rate, and listen
// to it at another. What plays at a place in the bar has to be what the knob
// did at that place, and the loop has to keep its place in the bar.
void TestInSync() {
  double worst = 0;
  int lengths[17] = { 0 };
  for (int seed = 1; seed <= 16; ++seed) {
    srand(seed * 7);
    Rig r(seed);
    Freeze(&r);
    r.bpm = 60 + rand() % 140;
    r.Run(1.0f);
    const float lengths_wanted[] = { 0.7f, 1.3f, 3.3f, 4.4f, 5.5f, 7.5f, 8.9f, 11.0f, 15.6f, 17.8f, 21.0f };
    float beats = lengths_wanted[seed % 11] + (rand() % 100) / 400.0f;
    float wave = beats < 4 ? 2.0f : 6.0f;       // beats per cycle
    #define POSITION(r) (r.app.transport().step() * kFramesPerStep + r.app.transport().phase() * kFramesPerStep)
    #define GESTURE(frame) (0.5f + 0.4f * sinf(6.2832f * ((frame) - first) / (wave * kFramesPerBeat)))
    r.NextBar();
    r.RunTo(r.app.transport().step() + rand() % 16, (rand() % 100) / 100.0f);
    r.knob[KNOB_X2] = 0.5f;
    r.Run(0.8f);
    r.Press(BUTTON_REC);
    float first = POSITION(r);
    std::vector<float> played(200000, -1.0f);
    float end = first + beats * kFramesPerBeat;
    while (POSITION(r) < end) {
      r.knob[KNOB_X2] = GESTURE(POSITION(r));
      r.Block();
      played[static_cast<size_t>(POSITION(r))] = r.knob[KNOB_X2];
    }
    r.button[BUTTON_REC] = false;
    r.Run(0.01f);
    const Take& take = r.app.takes().take(kX2);
    CHECK(take.valid());
    CHECK(take.beats == 1 || take.beats == 2 || take.beats == 4 || take.beats == 8 || take.beats == 16);
    ++lengths[take.beats];
    uint32_t length = take.beats * kFramesPerBeat;
    CHECK(take.origin % kFramesPerBeat == 0);
    if (beats < 18) {
      // The whole gesture is in the take, but for a late release.
      CHECK(take.origin <= first + kFramesPerStep && take.origin + kFramesPerBeat > first);
      CHECK(TakeBeats(static_cast<uint32_t>(end - take.origin)) == take.beats);
    }
    // The reading of a knob is smoothed, which delays it by 15 ms.
    float delay = 0.0156f * r.bpm / 60.0f * kFramesPerBeat;
    r.bpm = 60 + rand() % 140;                  // the clock changes
    r.Run(0.3f);
    float until = POSITION(r) + 2.2f * length;
    while (POSITION(r) < until) {
      r.Block();
      float p = POSITION(r);
      uint32_t source = take.origin + (static_cast<uint32_t>(p) - take.origin) % length;
      uint32_t in_loop = source - take.origin;
      if (in_loop < 6 || in_loop + 6 > length) continue;     // the seam
      // After the release, the take holds the last position.
      float then = (source < end ? source : end - 1) - delay;
      float expected = then < first ? 0.5f : played[static_cast<size_t>(then)];
      if (expected < 0) continue;
      double d = fabs(r.Volt(kX2) - expected * 5.0f);
      if (d > worst) {
        worst = d;
        if (getenv("VERBOSE")) printf("  seed %d beats %.2f take %d: %.2f V off at frame %u of the loop (first %.0f, end %.0f, origin %u): %.2f, expected %.2f\n", seed, beats, take.beats, d, in_loop, first - take.origin, end - take.origin, take.origin, r.Volt(kX2), expected * 5.0f);
      }
    }
  }
  printf("  takes of 1/2/4/8/16 beats: %d %d %d %d %d, worst difference %.2f V\n",
         lengths[1], lengths[2], lengths[4], lengths[8], lengths[16], worst);
  NEAR(worst, 0, 0.12);
  CHECK(lengths[1] && lengths[2] && lengths[4] && lengths[8] && lengths[16]);
}

// The knob is let go while its reading is still settling, as on the module.
void TestLettingGo() {
  Rig r;
  Freeze(&r);
  r.bpm = 800;
  r.Run(0.3f);
  r.RunTo((r.app.transport().step() / 16 + 1) * 16 + 1, 0.4f);
  uint32_t start = r.app.transport().step();
  r.Press(BUTTON_REC);
  for (int i = 1; i <= 20; ++i) { r.knob[KNOB_X1] = 0.8f * i / 20; r.Run(0.29f / 20); }
  for (int i = 1; i <= 20; ++i) { r.knob[KNOB_X1] = 0.8f - 0.8f * i / 20; r.Run(0.29f / 20); }
  r.button[BUTTON_REC] = false;
  r.Run(0.06f);
  CHECK(r.app.takes().take(kX1).beats == 8);
  CHECK(r.app.takes().take(kX1).origin == start / 4 * kFramesPerBeat);
  CHECK(r.app.cv(kX1).live() == 0.0f);
  size_t from = r.volts[kX1].size();
  r.Run(2.0f);
  std::vector<long> rising;
  for (size_t i = from + 1; i < r.volts[kX1].size(); ++i) {
    if (r.volts[kX1][i - 1] < 2.0f && r.volts[kX1][i] >= 2.0f) rising.push_back(i);
  }
  CHECK(rising.size() >= 3);
  for (size_t i = 1; i < rising.size(); ++i) NEAR(rising[i] - rising[i - 1], 32 * 600, 30);
}

void Densities(Rig* r, float a, float b, float c);
std::vector<char> ClockSamples(const Rig& r);

// With a clock of 16ths: a take is at most 4 bars (64 steps), and a gate
// pattern is 2 bars (32 steps) of which the bars are not copies.
void TestFourBarsAndTwoBars() {
  Rig r;
  Freeze(&r);
  Densities(&r, 0.4f, 0.4f, 0.4f);
  r.NextBar();
  r.Press(BUTTON_REC);
  uint32_t start = r.app.transport().step();
  size_t clocks = r.clocks.size();
  for (int i = 0; i < 4; ++i) {                 // a different height in every bar
    r.Turn(KNOB_X3, 0.2f + 0.2f * i, 0.2f);
    r.RunTo(start + 16 * (i + 1));
  }
  r.Release(BUTTON_REC);
  CHECK(r.clocks.size() - clocks == 64 || r.clocks.size() - clocks == 65);
  CHECK(r.app.takes().take(3).beats == 16);
  for (int bar = 0; bar < 12; ++bar) {
    r.RunTo(start + 64 + bar * 16 + 12);
    NEAR(r.Volt(3), 1.0 + (bar % 4), 0.05);
  }
  // Gates: the same every 32 steps, and not the same every 16.
  int copies = 0, n = 0;
  for (int seed = 1; seed <= 20; ++seed) {
    Rig q(seed);
    Freeze(&q);
    Densities(&q, 0.4f, 0.4f, 0.4f);
    q.NextBar();
    uint32_t first = q.app.transport().step();
    size_t from = q.gates[0].size();
    q.RunTo(first + 64);
    std::vector<char> clock = ClockSamples(q);
    for (int g = 0; g < 3; ++g) {
      uint64_t hits = 0;
      int step = -1;
      for (size_t i = from; i < q.gates[g].size(); ++i) {
        step += clock[i];
        if (q.gates[g][i] && !q.gates[g][i - 1]) hits |= 1ULL << step;
      }
      CHECK((hits >> 32) == (hits & 0xffffffffULL));
      NEAR(Bits(hits & 0xffffffffULL), 13, 1);
      copies += ((hits >> 16) & 0xffff) == (hits & 0xffff);
      ++n;
    }
  }
  printf("  two bars the same in %d of %d patterns\n", copies, n);
  CHECK(copies * 3 < n);
}

void TestHandsFree() {
  Rig r;
  Freeze(&r);
  r.Tap(BUTTON_REC);
  CHECK(r.app.recorder().state() == RECORDER_ARMED);
  r.Tap(BUTTON_REC);                            // changed my mind
  CHECK(r.app.recorder().state() == RECORDER_IDLE);
  r.NextBar();
  r.Tap(BUTTON_REC);
  r.Turn(KNOB_T1, 0.7f, 0.2f);                  // a density knob is no take
  CHECK(r.app.recorder().state() == RECORDER_ARMED);
  r.Turn(KNOB_X2, 0.7f, 0.2f);
  CHECK(r.app.recorder().recording(kX2));
  r.Turn(KNOB_X3, 0.7f, 0.2f);                  // the first knob keeps it
  CHECK(r.app.recorder().recording(kX2) && !r.app.recorder().recording(3));
  r.Run(1.0f);
  r.Tap(BUTTON_REC);
  r.Run(0.6f);
  CHECK(r.app.takes().take(kX2).valid());
  CHECK(!r.app.takes().take(3).valid());
  r.Hold(BUTTON_REC, 0.8f);                     // held, but nothing moved
  CHECK(r.app.recorder().state() == RECORDER_IDLE);
}

// Largest change of a voltage outside of the given samples.
double ChangeOutside(const Rig& r, int c, size_t from, const std::vector<char>& allowed) {
  double worst = 0;
  for (size_t i = from; i < r.volts[c].size(); ++i) {
    if (!allowed[i]) {
      double d = fabs(r.volts[c][i] - r.volts[c][i - 1]);
      if (d > worst) worst = d;
    }
  }
  return worst;
}

std::vector<char> ClockSamples(const Rig& r) {
  std::vector<char> v(r.volts[0].size() + 100, 0);
  for (size_t i = 0; i < r.clocks.size(); ++i) v[r.clocks[i]] = 1;
  return v;
}

// Button 2: write over a part of a take that plays. RecordGesture() gives a
// bar that goes up in beat 1, is 4.5 V in beat 2, goes down in beat 3 and is
// 1.5 V in beat 4.
void TestOverdub() {
  Rig r;
  Freeze(&r);
  RecordGesture(&r, KNOB_X1);
  Take before = r.app.takes().take(kX1);
  r.NextBar();
  uint32_t bar = r.app.transport().step();
  r.RunTo(bar + 2);
  float rising = r.Volt(kX1);
  r.RunTo(bar + 6);
  NEAR(r.Volt(kX1), 4.5, 0.1);

  // A tap does nothing.
  AppSettings settings = r.app.settings();
  r.Tap(BUTTON_2);
  CHECK(!memcmp(&settings, &r.app.settings(), sizeof(settings)));
  CHECK(!r.app.overdub().armed() && r.app.light(BUTTON_2).level == 0);

  // Beats 2 and 3 become 3 V. The knob is still for most of it.
  bar += 16;
  r.RunTo(bar + 4);
  size_t from = r.volts[kX1].size();
  r.Press(BUTTON_2);
  CHECK(r.app.overdub().armed() && r.app.overdub().channel() < 0);
  r.Turn(KNOB_X1, 0.6f, 0.1f);
  CHECK(r.app.overdub().channel() == kX1);
  CHECK(r.app.light(BUTTON_2).level == 16);
  r.RunTo(bar + 12);
  r.Release(BUTTON_2);
  CHECK(!r.app.overdub().armed() && r.app.light(BUTTON_2).level == 0);
  Take after = r.app.takes().take(kX1);
  CHECK(after.beats == before.beats && after.origin == before.origin);
  for (int n = 1; n <= 3; ++n) {
    r.RunTo(bar + 16 * n + 2);
    NEAR(r.Volt(kX1), rising, 0.05);
    r.RunTo(bar + 16 * n + 6);
    NEAR(r.Volt(kX1), 3.0, 0.05);
    r.RunTo(bar + 16 * n + 10);
    NEAR(r.Volt(kX1), 3.0, 0.05);
    r.RunTo(bar + 16 * n + 14);
    NEAR(r.Volt(kX1), 1.5, 0.05);
  }
  // No jumps where the overdub starts and ends. The seam of the take itself,
  // from 1.5 V back to 0 V at the start of the bar, does not count.
  double jump = 0;
  for (size_t i = from; i < r.volts[kX1].size(); ++i) {
    double step = fmod((i - from) / 4000.0 + 4.0, 16.0);
    if (step < 0.5 || step > 15.9) continue;
    double d = fabs(double(r.volts[kX1][i] - r.volts[kX1][i - 1]));
    if (d > 0.05 && getenv("VERBOSE")) printf("  jump of %.2f V to %.2f V at step %.1f\n", d, r.volts[kX1][i], step);
    jump = std::max(jump, d);
  }
  printf("  largest change in a sample, from the overdub on: %.3f V\n", jump);
  CHECK(jump < 0.07);

  // Undo and redo.
  bar += 64;
  r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
  CHECK(!r.app.overdub().armed());
  r.RunTo(bar + 6);
  NEAR(r.Volt(kX1), 4.5, 0.1);
  r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
  r.RunTo(bar + 16 + 6);
  NEAR(r.Volt(kX1), 3.0, 0.05);

  // With LENGTH at two beats, only those play and only those are written.
  r.Turn(KNOB_LENGTH, 0.09f, 0.2f);
  r.NextBar();
  bar = r.app.transport().step();
  r.Press(BUTTON_2);
  r.Turn(KNOB_X1, 0.2f, 0.1f);
  r.RunTo(bar + 24);                            // three times around
  r.Release(BUTTON_2);
  r.Turn(KNOB_LENGTH, 1.0f, 0.2f);
  r.NextBar();
  bar = r.app.transport().step();
  r.RunTo(bar + 2);
  NEAR(r.Volt(kX1), 1.0, 0.05);
  r.RunTo(bar + 6);
  NEAR(r.Volt(kX1), 1.0, 0.05);
  r.RunTo(bar + 10);
  NEAR(r.Volt(kX1), 3.0, 0.05);
  r.RunTo(bar + 14);
  NEAR(r.Volt(kX1), 1.5, 0.05);
  CHECK(r.app.takes().take(kX1).beats == before.beats);

  // A channel without a take has nothing to overdub.
  r.Press(BUTTON_2);
  r.Turn(KNOB_X2, 0.7f, 0.2f);
  CHECK(r.app.overdub().armed() && r.app.overdub().channel() < 0);
  r.Release(BUTTON_2);
  CHECK(!r.app.takes().take(kX2).valid());

  // The other buttons wait while button 2 is held.
  r.Press(BUTTON_2);
  r.Press(BUTTON_REC);
  r.Turn(KNOB_X2, 0.2f, 0.2f);
  CHECK(r.app.recorder().state() == RECORDER_IDLE);
  r.Press(BUTTON_3);
  CHECK(r.app.mode() == MODE_PLAY);
  r.Release(BUTTON_3); r.Release(BUTTON_REC); r.Release(BUTTON_2);
  CHECK(r.app.recorder().state() == RECORDER_IDLE && !r.app.takes().take(kX2).valid());

  // Without a clock nothing is written.
  r.NextBar();
  r.clock_on = false;
  r.Run(2.0f);
  Take stopped = r.app.takes().take(kX1);
  uint16_t sum = 0, sum2 = 0;
  for (int i = 0; i < kRingFrames; ++i) sum += r.app.takes().buffer(stopped)[i] * (i | 1);
  r.Press(BUTTON_2);
  r.Turn(KNOB_X1, 0.8f, 0.3f);
  r.Release(BUTTON_2);
  for (int i = 0; i < kRingFrames; ++i) sum2 += r.app.takes().buffer(stopped)[i] * (i | 1);
  CHECK(sum == sum2);
}

void TestLivePlay() {
  Rig r;
  Freeze(&r);
  RecordGesture(&r, KNOB_X1);
  r.NextBar();
  r.Run(1.5f);
  NEAR(r.Volt(kX1), 2.9, 1.7);
  Take before = r.app.takes().take(kX1);
  r.Turn(KNOB_X1, 1.0f, 0.4f);
  NEAR(r.Volt(kX1), 5.0, 0.15);
  r.Run(1.5f);
  CHECK(r.app.cv(kX1).live() == 0.0f);
  r.NextBar();
  r.Run(0.75f);
  NEAR(r.Volt(kX1), 4.5, 0.05);
  r.Run(1.0f);
  NEAR(r.Volt(kX1), 1.5, 0.1);
  CHECK(!memcmp(&before, &r.app.takes().take(kX1), sizeof(Take)));
}

void TestUndoAndClear() {
  Rig r;
  Freeze(&r);
  RecordGesture(&r, KNOB_X1);
  CHECK(r.app.takes().take(kX1).valid());
  for (int i = 0; i < 2; ++i) {
    r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
    CHECK(r.app.takes().take(kX1).valid() == (i == 1));   // undo, redo
    CHECK(r.app.recorder().state() == RECORDER_IDLE);
  }
  r.Press(BUTTON_CENTER); r.Turn(KNOB_X1, 0.5f, 0.2f); r.Release(BUTTON_CENTER);
  CHECK(!r.app.takes().take(kX1).valid());
  r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
  CHECK(r.app.takes().take(kX1).valid());
}

void Densities(Rig* r, float a, float b, float c) {
  r->Turn(KNOB_T1, a, 0.2f);
  r->Turn(KNOB_T2, b, 0.2f);
  r->Turn(KNOB_T3, c, 0.2f);
  r->Run(0.2f);
}

// Rising edges of a gate, delayed as in main.cc only on the hardware.
std::vector<char> GateSamples(const Rig& r, int g) {
  std::vector<char> v(r.gates[g].size() + 100, 0);
  for (size_t i = 1; i < r.gates[g].size(); ++i) v[i] = r.gates[g][i] && !r.gates[g][i - 1];
  return v;
}

void TestPairing() {
  Rig r;
  Densities(&r, 0.3f, 0.5f, 0.2f);
  r.Turn(KNOB_X1, 0.3f, 0.2f);
  r.Turn(KNOB_Y, 0.3f, 0.2f);
  RecordGesture(&r, KNOB_X1);
  int count[3];
  for (int g = 0; g < 3; ++g) count[g] = Bits(Hits(r, g));

  // Select t2 with its density knob and pair X1 and Y with it. The lights:
  // 1, 3 and 5 for t1 to t3; centre, 2, 4 and 6 for Y and X1 to X3.
  #define LIT(r) (r.Lit(BUTTON_REC) | r.Lit(BUTTON_2) << 1 | r.Lit(BUTTON_3) << 2 | \
      r.Lit(BUTTON_4) << 3 | r.Lit(BUTTON_5) << 4 | r.Lit(BUTTON_6) << 5 | r.Lit(BUTTON_CENTER) << 6)
  const int k1 = 1, k2 = 2, k3 = 4, k5 = 16, kCentre = 64;
  r.Press(BUTTON_3);
  CHECK(r.app.mode() == MODE_PAIR);
  CHECK(LIT(r) == k1);                          // t1, nothing paired
  r.Turn(KNOB_T2, 0.8f, 0.3f);
  CHECK(LIT(r) == k3);                          // t2
  r.Turn(KNOB_X1, 0.5f, 0.2f);
  r.Turn(KNOB_Y, 0.5f, 0.2f);
  CHECK(LIT(r) == (k3 | k2 | kCentre));         // with X1 and Y
  r.Turn(KNOB_Y, 0.3f, 0.2f);                   // and disconnect Y again
  CHECK(LIT(r) == (k3 | k2));
  r.Turn(KNOB_T3, 0.5f, 0.2f);                  // t3 has no pairs
  CHECK(LIT(r) == k5);
  r.Turn(KNOB_X1, 0.3f, 0.2f);                  // not a disconnect from t2
  r.Turn(KNOB_T2, 0.7f, 0.2f);
  CHECK(LIT(r) == (k3 | k2));
  r.Release(BUTTON_3);
  CHECK(r.app.settings().pair[kX1] == 2 && r.app.settings().pair[0] == 0);
  CHECK(r.app.takes().take(kX1).valid());

  // Selecting did not touch the densities.
  for (int g = 0; g < 3; ++g) CHECK(Bits(Hits(r, g)) == count[g]);

  // The CV now only moves in the very sample in which the gate rises.
  r.Run(0.1f);
  size_t from = r.volts[kX1].size();
  r.Run(12.0f);
  r.Turn(KNOB_X1, 0.9f, 0.5f);                  // live play too
  r.cv[KNOB_X1] = 0.7f;                         // and the CV input
  r.Run(4.0f);
  NEAR(ChangeOutside(r, kX1, from, GateSamples(r, 1)), 0, 1e-9);
  int moves = 0;
  for (size_t i = from; i < r.volts[kX1].size(); ++i) moves += r.volts[kX1][i] != r.volts[kX1][i - 1];
  CHECK(moves > 10);
  r.cv[KNOB_X1] = 0.0f;

  // It is saved by itself, and comes back.
  r.Run(1.2f);
  CHECK(r.app.TakeSettingsRequest());
  uint8_t bytes[kNumSettingsBytes];
  r.app.settings().Pack(bytes);
  Rig fresh(5);
  AppSettings s = fresh.app.settings();
  CHECK(s.Unpack(bytes));
  fresh.app.ApplySettings(s);
  CHECK(fresh.app.settings().pair[kX1] == 2);

  // A CV belongs to one gate: pairing with t1 takes it away from t2.
  r.Press(BUTTON_3);
  r.Turn(KNOB_T1, 0.5f, 0.2f);
  r.Turn(KNOB_X1, 1.0f, 0.2f);
  CHECK(r.app.settings().pair[kX1] == 1);
  r.Turn(KNOB_X1, 0.8f, 0.2f);
  CHECK(r.app.settings().pair[kX1] == 0);
  r.Release(BUTTON_3);
  r.Run(1.0f);
  from = r.volts[kX1].size();
  r.Run(2.1f);
  CHECK(ChangeOutside(r, kX1, from, GateSamples(r, 1)) > 0);
  // Tapping button 3 does nothing.
  AppSettings old = r.app.settings();
  r.Tap(BUTTON_3);
  CHECK(!memcmp(&old, &r.app.settings(), sizeof(old)));
}

void TestDensity() {
  Rig r;
  Freeze(&r);
  Densities(&r, 0.0f, 1.0f, 0.5f);
  CHECK(Hits(r, 0) == 0 && Hits(r, 1) == 0xffffffff);
  NEAR(Bits(Hits(r, 2)), 16, 1);
  // Up only adds, down only removes.
  uint32_t before = Hits(r, 2);
  for (int i = 0; i < 40; ++i) {
    r.knob[KNOB_T3] = i < 20 ? 0.5f + i * 0.02f : 0.9f - (i - 20) * 0.03f;
    for (int j = 0; j < 400; ++j) {
      r.Block();
      uint32_t h = Hits(r, 2);
      CHECK((h & before) == h || (h & before) == before);
      before = h;
    }
  }
  // CV reaches the density as well.
  r.cv[KNOB_T1] = 5.0f;
  r.Run(0.3f);
  CHECK(Hits(r, 0) == 0xffffffff);
  // The RATE input, of t1, has its own scale in the calibration; the others,
  // like the one of t2, do not.
  for (int g = 0; g < 2; ++g) {
    int k = g ? KNOB_T2 : KNOB_T1;
    CHECK(k == (g ? KNOB_BIAS_LEFT : KNOB_RATE));
    r.knob[k] = 0.0f; r.cv[k] = 0.0f;
    r.Run(0.3f);
    CHECK(Hits(r, g) == 0);
    r.cv[k] = 2.5f;
    r.Run(0.3f);
    NEAR(Bits(Hits(r, g)), 16, 1);
  }
}

void TestDensityGivesNewPatterns() {
  double fresh = 0, same = 0;
  for (int seed = 1; seed <= 60; ++seed) {
    Rig r(seed);
    r.keep = false;
    Freeze(&r);
    Densities(&r, 0.26f, 0.26f, 0.26f);
    uint32_t a = Hits(r, seed % 3);
    int k = gate_knob_for_test(seed % 3);
    r.Turn(k, 0.0f, 0.2f); r.Run(0.1f);
    r.Turn(k, 0.26f, 0.2f); r.Run(0.1f);
    uint32_t b = Hits(r, seed % 3);
    fresh += double(Bits(b & ~a)) / Bits(b);
    same += a == b;
  }
  printf("  new hits after zero and back: %.0f%%, identical: %.0f%%\n", fresh / .6, same / .6);
  CHECK(fresh / 60 > 0.35 && same / 60 < 0.12);
}

void TestInterplay() {
  double shared[3] = { 0, 0, 0 };
  int n[3] = { 0, 0, 0 }, scenes[3] = { 0, 0, 0 };
  int worst_counter = 0;
  double straight = 0, syncopated = 0;
  for (int seed = 1; seed <= 6; ++seed) {
    Rig r(seed);
    r.keep = false;
    r.bpm = 280;
    Densities(&r, 0.26f, 0.26f, 0.26f);
    Relation last = RELATION_INDEPENDENT;
    int age = 0;
    for (int bar = 0; bar < 160; ++bar) {
      r.NextBar();
      const Pattern& p = r.app.percussion().pattern();
      if (p.relation() != last) { last = p.relation(); age = 0; ++scenes[last]; }
      if (++age == 7) {
        uint32_t a = p.channel(p.lead()).hits, b = p.channel(p.follower()).hits;
        double o = double(Bits(a & b)) / Bits(b);
        shared[last] += o; ++n[last];
        if (last == RELATION_COUNTER && Bits(a & b) > worst_counter) worst_counter = Bits(a & b);
        straight += p.groove() == 0.0f; syncopated += p.groove() == 1.0f;
      }
    }
  }
  int all = n[0] + n[1] + n[2];
  printf("  shared hits: independent %.0f%%, together %.0f%%, counter %.0f%% (at most %d hit)\n",
         100 * shared[0] / n[0], 100 * shared[1] / n[1], 100 * shared[2] / n[2], worst_counter);
  printf("  scenes: %d / %d / %d, straight %.0f%%, syncopated %.0f%%\n",
         scenes[0], scenes[1], scenes[2], 100 * straight / all, 100 * syncopated / all);
  CHECK(shared[1] / n[1] > shared[0] / n[0] + 0.1);
  CHECK(shared[2] / n[2] < 0.05);
  CHECK(scenes[0] > 10 && scenes[1] > 10 && scenes[2] > 10);
  CHECK(straight > 0.2 * all && syncopated > 0.2 * all);
}

// On its own the centre button does nothing, tapped or held: the gates go on
// changing by themselves.
void TestCenterButton() {
  for (int held = 0; held < 2; ++held) {
    Rig r, same;
    Densities(&r, 0.3f, 0.3f, 0.3f);
    Densities(&same, 0.3f, 0.3f, 0.3f);
    r.bpm = same.bpm = 280;
    AppSettings settings = r.app.settings();
    r.NextBar(); same.NextBar();
    if (held) {
      r.Press(BUTTON_CENTER);
      CHECK(r.app.light(BUTTON_CENTER).level == 16);
      r.Run(3.0f);
      CHECK(r.app.light(BUTTON_CENTER).level == 16);
      r.Release(BUTTON_CENTER);
      same.Run(3.04f);
    } else {
      r.Tap(BUTTON_CENTER);
      same.Run(0.09f);
    }
    CHECK(!memcmp(&settings, &r.app.settings(), sizeof(settings)));
    uint32_t h[3] = { Hits(r, 0), Hits(r, 1), Hits(r, 2) };
    int changes = 0;
    for (int i = 0; i < 60; ++i) {
      r.Run(1.0f); same.Run(1.0f);
      for (int g = 0; g < 3; ++g) CHECK(Hits(r, g) == Hits(same, g));
      changes += Hits(r, 0) != h[0] || Hits(r, 1) != h[1] || Hits(r, 2) != h[2];
    }
    CHECK(changes > 30);
    for (int g = 0; g < 3; ++g) CHECK(abs(Bits(Hits(r, g)) - Bits(h[g])) <= 1);
  }
}

// The centre button, held: a CV knob that is turned clears its channel.
void TestClear() {
  Rig r;
  Densities(&r, 0.3f, 0.3f, 0.3f);
  RecordGesture(&r, KNOB_X1);
  RecordGesture(&r, KNOB_X2);
  CHECK(r.app.takes().take(kX1).valid() && r.app.takes().take(kX2).valid());
  uint32_t hits = Hits(r, 0);

  r.Press(BUTTON_CENTER);
  r.Turn(KNOB_T1, 0.6f, 0.2f);                  // a density knob clears nothing
  r.Turn(KNOB_Y, 0.4f, 0.2f);                   // and neither does a channel without a take
  CHECK(r.app.takes().take(kX1).valid() && r.app.takes().take(kX2).valid());
  CHECK(Hits(r, 0) != hits);
  r.Turn(KNOB_X1, 0.5f, 0.2f);
  CHECK(!r.app.takes().take(kX1).valid() && r.app.takes().take(kX2).valid());
  r.Release(BUTTON_CENTER);
  r.Run(0.5f);
  NEAR(r.Volt(kX1), 2.5, 0.05);                 // the channel follows its knob
  r.Run(1.0f);
  NEAR(r.Volt(kX1), 2.5, 0.05);

  // Undo brings the take back.
  r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
  CHECK(r.app.takes().take(kX1).valid());

  // Two channels in one hold, the first with a knob that was moving already.
  r.Turn(KNOB_X1, 0.7f, 0.1f);
  r.Press(BUTTON_CENTER);
  r.Turn(KNOB_X1, 0.9f, 0.1f);
  CHECK(!r.app.takes().take(kX1).valid());
  r.Turn(KNOB_X2, 0.6f, 0.1f);
  CHECK(!r.app.takes().take(kX2).valid());
  r.Release(BUTTON_CENTER);

  // Not while button 2 is held to overdub, and not in a mode of another button.
  r.Press(BUTTON_REC); r.Tap(BUTTON_2); r.Release(BUTTON_REC);
  CHECK(r.app.takes().take(kX2).valid());
  r.Press(BUTTON_2); r.Press(BUTTON_CENTER);
  r.Turn(KNOB_X2, 0.3f, 0.2f);
  r.Release(BUTTON_CENTER); r.Release(BUTTON_2);
  CHECK(r.app.takes().take(kX2).valid());
  r.Press(BUTTON_6); r.Press(BUTTON_CENTER);
  r.Turn(KNOB_X2, 0.5f, 0.2f);
  r.Release(BUTTON_CENTER); r.Release(BUTTON_6);
  CHECK(r.app.takes().take(kX2).valid());

  // Button 1 with the centre button clears nothing.
  r.Turn(KNOB_X2, 0.4f, 0.2f);
  r.Run(1.0f);
  r.Press(BUTTON_REC); r.Tap(BUTTON_CENTER); r.Release(BUTTON_REC);
  CHECK(r.app.takes().take(kX2).valid());
  // The short press of button 1 armed a recording, as always: tap to cancel.
  CHECK(r.app.recorder().state() == RECORDER_ARMED);
  r.Tap(BUTTON_REC);
  CHECK(r.app.recorder().state() == RECORDER_IDLE);
  CHECK(r.app.takes().take(kX2).valid());
}

void TestGates() {
  Rig r;
  Densities(&r, 0.3f, 0.6f, 1.0f);
  r.NextBar();
  size_t from = r.gates[0].size();
  r.Run(20.0f);
  std::vector<char> clock = ClockSamples(r);
  for (int g = 0; g < 3; ++g) {
    int length = 0, longest = 0, shortest = 1 << 30, edges = 0;
    for (size_t i = from; i < r.gates[g].size(); ++i) {
      if (r.gates[g][i]) {
        if (!r.gates[g][i - 1]) { ++edges; CHECK(clock[i]); }
        ++length;
      } else if (length) {
        longest = std::max(longest, length); shortest = std::min(shortest, length);
        length = 0;
      }
    }
    CHECK(edges > 20);
    NEAR(shortest, 4000 / 3, 10);
    CHECK(longest <= 14010);
    if (g == 2) { NEAR(edges, 160, 1); CHECK(longest <= 2010); }
  }
  r.clock_on = false;
  r.Run(2.0f);
  CHECK(!r.gates[0].back() && !r.gates[1].back() && !r.gates[2].back());
}

void TestVariation() {
  Rig r;
  RecordGesture(&r, KNOB_X1);
  r.NextBar();
  size_t a = r.volts[kX1].size();
  r.Run(2.0f);
  r.keep = false;
  r.Run(200.0f);
  r.keep = true;
  NEAR(r.app.cv(kX1).amount(), 1.0, 0.001);
  r.NextBar();
  size_t b = r.volts[kX1].size();
  r.Run(16.0f);
  double sum = 0;
  for (int bar = 0; bar < 7; ++bar)
    for (int i = 0; i < 64000; ++i) sum += fabs(r.volts[kX1][b + bar * 64000 + i] - r.volts[kX1][a + i]);
  printf("  average difference at full variation: %.2f V of 5 V\n", sum / 7 / 64000);
  CHECK(sum / 7 / 64000 > 0.15 && sum / 7 / 64000 < 0.8);
  r.Turn(KNOB_X1, 0.5f, 0.2f);
  r.Run(1.5f);
  CHECK(r.app.cv(kX1).amount() < 0.02f);
}

void TestHoldModes() {
  Rig r;
  Freeze(&r);
  Densities(&r, 0.5f, 0.5f, 0.5f);
  r.Press(BUTTON_4);
  r.Turn(KNOB_T1, 0.05f, 0.3f); r.Run(0.1f);
  r.Release(BUTTON_4);
  int length = r.app.settings().pattern_length[0];
  CHECK(length >= 1 && length <= 3);
  r.Run(0.3f);
  CHECK(Hits(r, 0) < (1u << length));
  NEAR(Bits(Hits(r, 0)), length * 0.5, 1);      // the density is unchanged
  r.Press(BUTTON_4);
  r.Turn(KNOB_T1, 1.0f, 0.3f); r.Run(0.1f);
  r.Release(BUTTON_4);
  CHECK(r.app.settings().pattern_length[0] == 32);
  r.Run(0.3f);
  NEAR(Bits(Hits(r, 0)), 16, 2);
  r.Turn(KNOB_T1, 0.0f, 0.5f);                  // soft takeover reaches the end
  r.Run(0.2f);
  CHECK(Hits(r, 0) == 0);

  r.Press(BUTTON_6);
  r.Turn(KNOB_X1, 0.9f, 0.3f);
  CHECK(r.app.light(BUTTON_6).color == LIGHT_RED);
  r.Release(BUTTON_6);
  CHECK(r.app.settings().range[kX1] == RANGE_BIPOLAR);
  CHECK(r.app.settings().range[kX2] == RANGE_5V);
  r.Press(BUTTON_5);
  r.Turn(KNOB_LENGTH, 0.0f, 0.3f); r.Run(0.1f);
  r.Release(BUTTON_5);
  CHECK(r.app.settings().tempo == 0);
  CHECK(r.app.light(BUTTON_5).level == 0);
  AppSettings before = r.app.settings();
  r.Tap(BUTTON_5);                              // does nothing
  CHECK(!memcmp(&before, &r.app.settings(), sizeof(before)));

  r.app.TakeSaveRequest();
  r.Press(BUTTON_3); r.Press(BUTTON_4); r.Run(0.5f);
  CHECK(!r.app.TakeSaveRequest());
  r.Run(0.6f);
  CHECK(r.app.TakeSaveRequest());
  r.Release(BUTTON_4); r.Release(BUTTON_3);
  CHECK(r.app.mode() == MODE_PLAY && !r.app.TakeSaveRequest());
}

void TestWindow() {
  Rig r;
  Freeze(&r);
  RecordGesture(&r, KNOB_X1);
  r.Tap(BUTTON_5);                              // has no effect on the speed
  r.NextBar();
  size_t a = r.volts[kX1].size();
  r.Run(2.1f);
  NEAR(r.volts[kX1][a + 24000], 4.5, 0.1);
  NEAR(r.volts[kX1][a + 60000], 1.5, 0.1);
  r.Turn(KNOB_LENGTH, 0.09f, 0.2f);             // two beats
  r.NextBar();
  a = r.volts[kX1].size();
  r.Run(2.1f);
  NEAR(r.volts[kX1][a + 24000], 4.5, 0.1);
  NEAR(r.volts[kX1][a + 24000 + 32000], 4.5, 0.1);
}

void TestSettingsRoundTrip() {
  mneme::Rng rng;
  for (int n = 0; n < 2000; ++n) {
    AppSettings a, b;
    memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
    for (int i = 0; i < 4; ++i) { a.pair[i] = rng.Below(4); a.range[i] = rng.Below(3); }
    for (int i = 0; i < 3; ++i) a.pattern_length[i] = 1 + rng.Below(32);
    a.tempo = rng.Below(64);
    uint8_t bytes[kNumSettingsBytes];
    a.Pack(bytes);
    CHECK(b.Unpack(bytes) && !memcmp(&a, &b, sizeof(a)));
    // Settings of older versions: the speed, stepped and frozen bits are gone.
    bytes[4] = 0xff; bytes[6] |= 0xc0;
    memset(&b, 0, sizeof(b));
    CHECK(b.Unpack(bytes) && !memcmp(&a, &b, sizeof(a)));
  }
  uint8_t zero[kNumSettingsBytes] = { 0 };
  AppSettings a; a.Init();
  CHECK(!a.Unpack(zero));
}

void TestFuzz() {
  for (int seed = 1; seed <= 6; ++seed) {
    Rig r(seed);
    r.keep = false;
    srand(seed);
    for (int n = 0; n < 1500; ++n) {
      int what = rand() % 20;
      if (what < 8) r.button[rand() % NUM_BUTTONS] ^= 1;
      else if (what < 14) r.Turn(rand() % NUM_KNOBS, (rand() % 101) / 100.0f, 0.05f);
      else if (what < 16) r.cv[rand() % NUM_KNOBS] = rand() % 11 - 5;
      else if (what == 16) r.send_reset = true;
      else if (what == 17) r.bpm = 20 + rand() % 400;
      else if (what == 18) r.clock_on = rand() % 4;
      else r.clock_patched = rand() % 4;
      r.Run((rand() % 50) / 1000.0f);
      if (n % 50 == 0) r.Run(1.6f);
    }
    // Let go of everything: it has to work again.
    for (int i = 0; i < NUM_BUTTONS; ++i) r.button[i] = false;
    r.clock_on = r.clock_patched = true; r.bpm = 120;
    r.Run(1.0f);
    if (r.app.recorder().state() != RECORDER_IDLE) { r.Tap(BUTTON_REC); r.Run(1.0f); }
    CHECK(r.app.mode() == MODE_PLAY && r.app.recorder().state() == RECORDER_IDLE);
  }
}

#define T(name) { #name, Test##name }
struct NamedTest { const char* name; void (*run)(); };
static const NamedTest tests[] = {
  T(Clock), T(KnobWithoutTake), T(Recording), T(LongRecording), T(FourBarsAndTwoBars), T(TakeLength), T(InSync), T(LettingGo), T(HandsFree),
  T(Overdub), T(LivePlay), T(UndoAndClear), T(Pairing), T(Density),
  T(DensityGivesNewPatterns), T(Interplay), T(CenterButton), T(Clear), T(Gates),
  T(Variation), T(HoldModes), T(Window), T(SettingsRoundTrip), T(Fuzz)
};

int main(int argc, char** argv) {
  if (argc == 2 && !strcmp(argv[1], "--list")) {
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) puts(tests[i].name);
    return 0;
  }
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
    bool wanted = argc == 1;
    for (int a = 1; a < argc; ++a) wanted = wanted || !strcmp(argv[a], tests[i].name);
    if (!wanted) continue;
    int before = failures;
    printf("%s\n", tests[i].name);
    fflush(stdout);
    tests[i].run();
    if (failures == before) printf("  ok\n");
  }
  printf(failures ? "%d checks failed\n" : "all passed\n", failures);
  return failures != 0;
}
