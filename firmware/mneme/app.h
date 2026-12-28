// The whole instrument, without the hardware: knobs, buttons, clocks and CVs
// in; voltages, gates and lights out.

#ifndef MNEME_APP_H_
#define MNEME_APP_H_

#include "stmlib/utils/gate_flags.h"

#include "marbles/cv_reader_channel.h"

#include "mneme/common.h"
#include "mneme/cv_channel.h"
#include "mneme/percussion.h"
#include "mneme/recorder.h"
#include "mneme/transport.h"

namespace mneme {

// Numbered as on the panel, in the order of marbles/drivers/switches.h and
// leds.h. The light with the same index sits in or next to the button.
enum Button {
  BUTTON_REC,       // 1
  BUTTON_3,
  BUTTON_5,
  BUTTON_2,
  BUTTON_4,
  BUTTON_6,
  BUTTON_CENTER,
  NUM_BUTTONS
};

// By their names on the panel, in the order of marbles/drivers/adc.h.
enum Knob {
  KNOB_DEJA_VU,
  KNOB_LENGTH,
  KNOB_RATE,
  KNOB_BIAS_LEFT,
  KNOB_JITTER,
  KNOB_SPREAD,
  KNOB_BIAS_RIGHT,
  KNOB_STEPS,
  NUM_KNOBS,

  // By what they control: the left half of the panel the gates, the right
  // half the CVs, both from top to bottom, and the knob in the middle Y.
  KNOB_T1 = KNOB_RATE,
  KNOB_T2 = KNOB_BIAS_LEFT,
  KNOB_T3 = KNOB_JITTER,
  KNOB_Y = KNOB_DEJA_VU,
  KNOB_X1 = KNOB_SPREAD,
  KNOB_X2 = KNOB_BIAS_RIGHT,
  KNOB_X3 = KNOB_STEPS
};

enum LightColor { LIGHT_OFF, LIGHT_GREEN, LIGHT_ORANGE, LIGHT_RED };

struct Light {
  uint8_t color;
  uint8_t level;    // 0..16
};

const int kNumSettingsBytes = 7;

// Everything that is remembered without asking for it.
struct AppSettings {
  uint8_t pair[kNumCvs];           // 0: none, 1..3: gate
  uint8_t pattern_length[kNumGates];
  uint8_t range[kNumCvs];
  uint8_t tempo;                   // 0..63

  void Init();
  void Pack(uint8_t* bytes) const;
  // Leaves the settings alone and returns false if this is not our data.
  bool Unpack(const uint8_t* bytes);
};

struct AppInput {
  const uint16_t* adc;             // NUM_KNOBS knobs, then as many CVs
  const stmlib::GateFlags* clock;
  const stmlib::GateFlags* reset;
  bool clock_patched;
  bool reset_patched;
  bool button[NUM_BUTTONS];
};

struct AppOutput {
  float voltage[kNumCvs][kBlockSize];
  bool gate[kNumGates][kBlockSize];
};

enum Mode {
  MODE_PLAY,
  MODE_PAIR,            // button 3 is held
  MODE_PATTERN_LENGTH,  // button 4
  MODE_TEMPO,           // button 5
  MODE_RANGE,           // button 6
  MODE_SAVE             // buttons 3 and 4
};

class App {
 public:
  // `cv_scale` and `cv_offset` are the calibration of the CV inputs.
  void Init(uint32_t seed, float* cv_scale, float* cv_offset);
  void Process(const AppInput& in, AppOutput* out);

  inline const Light& light(int i) const { return light_[i]; }

  inline const AppSettings& settings() const { return settings_; }
  void ApplySettings(const AppSettings& settings);

  // Each returns true once when there is something to save.
  bool TakeSettingsRequest();
  bool TakeSaveRequest();
  // Tell the app that it did not run for a while.
  void Skip(float samples) { transport_.Skip(samples); }

  inline TakePool* mutable_takes() { return &takes_; }
  inline const TakePool& takes() const { return takes_; }
  inline const Transport& transport() const { return transport_; }
  inline const Recorder& recorder() const { return recorder_; }
  inline const Overdub& overdub() const { return overdub_; }
  inline const Percussion& percussion() const { return percussion_; }
  inline const CvChannel& cv(int i) const { return cv_[i]; }
  inline Mode mode() const { return mode_; }

  // For tests: stop the gate patterns and the CV variation from changing.
  void set_evolve(bool evolve) {
    evolve_ = evolve;
    percussion_.set_frozen(!evolve);
  }

 private:
  void ReadKnobs(const uint16_t* adc);
  void Tick(const bool* buttons);        // 1 kHz
  void OnPress(int button);
  void OnRelease(int button, int held);
  void EndOverdub();
  void EnterMode(Mode mode);
  void LeaveMode();
  void TurnInMode(int knob, float position, float delta);
  void UpdateLights();
  void SetLight(int i, LightColor color, int level) {
    light_[i].color = color;
    light_[i].level = level;
  }
  void Changed() { save_timer_ = kSaveDelay; }

  static const int kSaveDelay = 1000;     // ms
  static const int kStartupTime = 500;
  static const int kTapTime = 400;
  static const int kHoldTime = 1000;
  static const int kClearFlash = 300;

  AppSettings settings_;
  Rng rng_;
  Transport transport_;
  TakePool takes_;
  Recorder recorder_;
  Overdub overdub_;
  CvChannel cv_[kNumCvs];
  Percussion percussion_;

  marbles::CvReaderChannel reader_[NUM_KNOBS];
  KnobTracker tracker_[kNumCvs];
  float knob_[NUM_KNOBS];           // after soft takeover, 0..1
  float knob_cv_[NUM_KNOBS];        // -1..1
  int window_;

  Mode mode_;
  int mode_button_;
  bool mode_used_;
  int mode_time_;
  float mode_anchor_[NUM_KNOBS];
  int edited_;                      // CV channel being edited in a mode, or -1
  int gate_;                        // gate selected in pairing mode

  bool pressed_[NUM_BUTTONS];
  int held_[NUM_BUTTONS];
  bool consumed_[NUM_BUTTONS];

  int tick_;
  int time_;                        // ms
  int startup_;
  int save_timer_;
  bool settings_request_;
  bool save_request_;
  int flash_;
  bool evolve_;
  bool clear_armed_;                // the centre button is held to clear
  int cleared_;                     // ms left of the flash after a clear
  Light light_[NUM_BUTTONS];
};

}  // namespace mneme

#endif  // MNEME_APP_H_
