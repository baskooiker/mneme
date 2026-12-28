#include "mneme/app.h"

#include <algorithm>
#include <cmath>

namespace mneme {

using namespace std;
using namespace stmlib;

const int cv_knob[kNumCvs] = { KNOB_Y, KNOB_X1, KNOB_X2, KNOB_X3 };
const int gate_knob[kNumGates] = { KNOB_T1, KNOB_T2, KNOB_T3 };

// The lights that stand for the channels in pairing mode: 1, 3 and 5 on the
// left for t1 to t3, 2, 4 and 6 on the right for X1 to X3, both from top to
// bottom like their knobs, and the centre one for Y.
const int gate_light[kNumGates] = { BUTTON_REC, BUTTON_3, BUTTON_5 };
const int cv_light[kNumCvs] = { BUTTON_CENTER, BUTTON_2, BUTTON_4, BUTTON_6 };

const float kTurn = 0.03f;           // how far a knob has to turn in a mode
const uint8_t kMagic = 0x4d;

// cv_lp, pot_scale, pot_offset, pot_lp, min, max, hysteresis
const marbles::CvReaderChannel::Settings reader_settings = {
  0.1f, 1.0f, 0.0f, 0.01f, -2.0f, 2.0f, 0.0f
};

void AppSettings::Init() {
  for (int i = 0; i < kNumCvs; ++i) {
    pair[i] = 0;
    range[i] = RANGE_5V;
  }
  for (int i = 0; i < kNumGates; ++i) {
    pattern_length[i] = kPatternSteps;
  }
  frozen = false;
  tempo = 26;                        // 120 BPM
}

void AppSettings::Pack(uint8_t* b) const {
  uint16_t lengths = 0;
  b[0] = kMagic;
  b[1] = b[5] = 0;
  b[4] = 0;                          // not in use
  for (int i = 0; i < kNumCvs; ++i) {
    b[1] |= pair[i] << (2 * i);
    b[5] |= range[i] << (2 * i);
  }
  for (int i = 0; i < kNumGates; ++i) {
    lengths |= (pattern_length[i] - 1) << (5 * i);
  }
  b[2] = lengths & 0xff;
  b[3] = lengths >> 8;
  b[6] = tempo | (frozen ? 0x80 : 0);   // 0x40 is not in use
}

bool AppSettings::Unpack(const uint8_t* b) {
  if (b[0] != kMagic) {
    return false;
  }
  uint16_t lengths = b[2] | (b[3] << 8);
  for (int i = 0; i < kNumCvs; ++i) {
    pair[i] = (b[1] >> (2 * i)) & 3;
    range[i] = min((b[5] >> (2 * i)) & 3, RANGE_LAST - 1);
  }
  for (int i = 0; i < kNumGates; ++i) {
    pattern_length[i] = ((lengths >> (5 * i)) & 31) + 1;
  }
  tempo = b[6] & 0x3f;
  frozen = b[6] & 0x80;
  return true;
}

void App::Init(uint32_t seed, float* cv_scale, float* cv_offset) {
  rng_.Seed(seed);
  transport_.Init();
  takes_.Init();
  recorder_.Init(&takes_);
  overdub_.Init(&takes_);
  percussion_.Init(&rng_);
  for (int i = 0; i < kNumCvs; ++i) {
    cv_[i].Init(&rng_);
    tracker_[i].Init(0.0f);
  }
  for (int i = 0; i < NUM_KNOBS; ++i) {
    reader_[i].Init(&cv_scale[i], &cv_offset[i], reader_settings);
    knob_[i] = knob_cv_[i] = mode_anchor_[i] = 0.0f;
  }
  for (int i = 0; i < NUM_BUTTONS; ++i) {
    pressed_[i] = consumed_[i] = false;
    held_[i] = 0;
    SetLight(i, LIGHT_OFF, 0);
  }
  window_ = kMaxBeats;
  touched_ = 0;
  mode_ = MODE_PLAY;
  mode_button_ = 0;
  mode_used_ = false;
  mode_time_ = 0;
  edited_ = -1;
  gate_ = 0;
  tick_ = time_ = 0;
  startup_ = kStartupTime;
  save_timer_ = 0;
  settings_request_ = save_request_ = false;
  flash_ = 0;
  clear_armed_ = false;
  cleared_ = 0;
  settings_.Init();
  ApplySettings(settings_);
}

void App::ApplySettings(const AppSettings& settings) {
  settings_ = settings;
  for (int i = 0; i < kNumCvs; ++i) {
    cv_[i].set_range(Range(settings_.range[i]));
  }
  for (int i = 0; i < kNumGates; ++i) {
    if (percussion_.length(i) != settings_.pattern_length[i]) {
      percussion_.SetLength(i, settings_.pattern_length[i]);
    }
  }
  percussion_.set_frozen(settings_.frozen);
  transport_.set_tempo(40.0f + settings_.tempo * 200.0f / 65.0f);
}

bool App::TakeSettingsRequest() {
  bool request = settings_request_;
  settings_request_ = false;
  return request;
}

bool App::TakeSaveRequest() {
  bool request = save_request_;
  save_request_ = false;
  return request;
}

void App::ReadKnobs(const uint16_t* adc) {
  for (int i = 0; i < NUM_KNOBS; ++i) {
    reader_[i].Process(
        static_cast<float>(adc[i]) / 65536.0f,
        static_cast<float>(adc[NUM_KNOBS + i]) / 65536.0f);
    knob_[i] = Clamp(reader_[i].pot(), 0.0f, 1.0f);
    knob_cv_[i] = reader_[i].cv();
  }
  // The calibration of this input is in semitones, 60 for 5V.
  knob_cv_[KNOB_RATE] /= 60.0f;
  // SPREAD is sampled twice; the LENGTH knob has no CV input.
  knob_cv_[KNOB_SPREAD] = 0.5f * (knob_cv_[KNOB_SPREAD] + knob_cv_[KNOB_LENGTH]);

  float beats = knob_[KNOB_LENGTH] * kMaxBeats;    // 0..16
  if (beats > static_cast<float>(window_) + 0.1f ||
      beats < static_cast<float>(window_) - 1.1f) {
    window_ = min(1 + static_cast<int>(beats), kMaxBeats);
  }
}

void App::EnterMode(Mode mode) {
  mode_ = mode;
  mode_used_ = false;
  mode_time_ = 0;
  edited_ = -1;
  for (int i = 0; i < NUM_KNOBS; ++i) {
    mode_anchor_[i] = reader_[i].unscaled_pot();
    reader_[i].LockPot();
  }
}

void App::LeaveMode() {
  mode_ = MODE_PLAY;
  for (int i = 0; i < NUM_KNOBS; ++i) {
    reader_[i].UnlockPot();
  }
  for (int i = 0; i < kNumCvs; ++i) {
    tracker_[i].Init(reader_[cv_knob[i]].unscaled_pot());
  }
}

void App::OnPress(int button) {
  consumed_[button] = false;
  if (pressed_[BUTTON_REC] && button != BUTTON_REC) {
    // Combinations with REC.
    if (overdub_.armed()) {
      // Not while button 2 is held to overdub.
    } else if (button == BUTTON_2 || button == BUTTON_CENTER) {
      recorder_.Cancel();
      if (button == BUTTON_2) {
        takes_.Undo();
      } else {
        takes_.Clear(touched_);
      }
      consumed_[BUTTON_REC] = true;
    }
    consumed_[button] = true;
    return;
  }

  switch (button) {
    case BUTTON_REC:
      if (mode_ != MODE_PLAY || overdub_.armed()) {
        consumed_[button] = true;
      } else if (recorder_.state() == RECORDER_IDLE) {
        recorder_.Arm();
      } else {
        // Hands-free: the second tap closes the take.
        if (recorder_.state() == RECORDER_RECORDING) {
          recorder_.Close(transport_.step(), transport_.phase());
        } else if (recorder_.state() == RECORDER_ARMED) {
          recorder_.Cancel();
        }
        consumed_[button] = true;
      }
      break;

    case BUTTON_CENTER:
      // Held, a CV knob that is turned clears its channel. Every movement
      // from here on counts, also of a knob that was moving already.
      if (mode_ == MODE_PLAY) {
        clear_armed_ = true;
        for (int i = 0; i < kNumCvs; ++i) {
          tracker_[i].Init(reader_[cv_knob[i]].unscaled_pot());
        }
      }
      break;

    case BUTTON_2:
      // Overdub while it is held.
      if (mode_ == MODE_PLAY && recorder_.state() == RECORDER_IDLE) {
        overdub_.Arm();
      }
      break;

    case BUTTON_3:
    case BUTTON_4:
    case BUTTON_5:
    case BUTTON_6:
      if (recorder_.state() != RECORDER_IDLE || overdub_.armed()) {
        break;
      }
      if ((button == BUTTON_3 && mode_ == MODE_PATTERN_LENGTH) ||
          (button == BUTTON_4 && mode_ == MODE_PAIR)) {
        mode_ = MODE_SAVE;
        mode_time_ = 0;
      } else if (mode_ == MODE_PLAY) {
        mode_button_ = button;
        EnterMode(button == BUTTON_3 ? MODE_PAIR
            : (button == BUTTON_4 ? MODE_PATTERN_LENGTH
                : (button == BUTTON_5 ? MODE_TEMPO : MODE_RANGE)));
      }
      break;
  }
}

void App::OnRelease(int button, int held) {
  if (button == BUTTON_REC) {
    if (consumed_[button]) {
      return;
    }
    if (recorder_.state() == RECORDER_RECORDING) {
      recorder_.Close(transport_.step(), transport_.phase());
    } else if (recorder_.state() == RECORDER_ARMED && held >= kTapTime) {
      recorder_.Cancel();
    }
  } else if (button == BUTTON_2) {
    EndOverdub();
  } else if (button == BUTTON_CENTER) {
    // Held for a while without clearing anything: freeze or unfreeze. Not
    // before it is let go, because a clear can take longer than that.
    if (clear_armed_ && !consumed_[button] && mode_ == MODE_PLAY &&
        held >= kHoldTime) {
      settings_.frozen = !settings_.frozen;
      ApplySettings(settings_);
      Changed();
    }
    clear_armed_ = false;
  } else if (mode_ == MODE_SAVE) {
    if (!pressed_[BUTTON_3] && !pressed_[BUTTON_4]) {
      LeaveMode();
    }
  } else if (mode_ != MODE_PLAY && button == mode_button_) {
    bool tapped = !mode_used_ && held < kTapTime;
    if (tapped && mode_ == MODE_RANGE) {
      uint8_t* value = settings_.range;
      uint8_t next = (value[0] + 1) % 3;
      fill(&value[0], &value[kNumCvs], next);
      ApplySettings(settings_);
      Changed();
    }
    LeaveMode();
  }
}

void App::EndOverdub() {
  int channel = overdub_.End();
  if (channel >= 0) {
    // The take plays on from here, as after a recording.
    cv_[channel].EndLive();
    cv_[channel].Calm();
    tracker_[channel].LetGo(reader_[cv_knob[channel]].unscaled_pot());
  }
}

// A knob has been turned by `delta` while a button is held.
void App::TurnInMode(int knob, float position, float delta) {
  int cv = -1;
  int gate = -1;
  for (int i = 0; i < kNumCvs; ++i) {
    if (cv_knob[i] == knob) {
      cv = i;
    }
  }
  for (int i = 0; i < kNumGates; ++i) {
    if (gate_knob[i] == knob) {
      gate = i;
    }
  }
  int third = min(static_cast<int>(position * 3.0f), 2);

  if (mode_ == MODE_PAIR) {
    if (gate >= 0) {
      gate_ = gate;
    } else if (cv >= 0) {
      if (delta > 0.0f) {
        settings_.pair[cv] = gate_ + 1;
      } else if (settings_.pair[cv] == gate_ + 1) {
        settings_.pair[cv] = 0;
      }
    }
  } else if (mode_ == MODE_PATTERN_LENGTH && gate >= 0) {
    settings_.pattern_length[gate] = 1 + static_cast<int>(
        Clamp((position - 0.02f) / 0.96f, 0.0f, 1.0f) * (kPatternSteps - 1) + 0.5f);
  } else if (mode_ == MODE_TEMPO && knob == KNOB_LENGTH) {
    settings_.tempo = static_cast<int>(
        Clamp((position - 0.02f) / 0.96f, 0.0f, 1.0f) * 63.0f + 0.5f);
  } else if (mode_ == MODE_RANGE && cv >= 0) {
    settings_.range[cv] = third;
    edited_ = cv;
  } else {
    return;
  }
  mode_used_ = true;
  ApplySettings(settings_);
  Changed();
}

void App::Tick(const bool* buttons) {
  ++time_;
  if (startup_) {
    // The knobs have to settle, and a button that is still held from the
    // firmware updater does not count.
    --startup_;
    for (int i = 0; i < kNumCvs; ++i) {
      tracker_[i].Init(reader_[cv_knob[i]].unscaled_pot());
    }
    for (int i = 0; i < NUM_BUTTONS; ++i) {
      pressed_[i] = buttons[i];
      consumed_[i] = true;
    }
    UpdateLights();
    return;
  }

  for (int i = 0; i < NUM_BUTTONS; ++i) {
    if (buttons[i] && !pressed_[i]) {
      pressed_[i] = true;
      held_[i] = 0;
      OnPress(i);
    } else if (!buttons[i] && pressed_[i]) {
      pressed_[i] = false;
      OnRelease(i, held_[i]);
    } else if (pressed_[i]) {
      ++held_[i];
    }
  }

  if (mode_ == MODE_SAVE) {
    if (pressed_[BUTTON_3] && pressed_[BUTTON_4] && ++mode_time_ == kHoldTime) {
      save_request_ = true;
      flash_ = 600;
    }
  } else if (mode_ != MODE_PLAY) {
    for (int i = 0; i < NUM_KNOBS; ++i) {
      float position = reader_[i].unscaled_pot();
      float delta = position - mode_anchor_[i];
      // Values follow the knob closely once it is being turned.
      bool value = mode_used_ && mode_ != MODE_PAIR;
      if (fabsf(delta) > (value ? kTurn * 0.25f : kTurn)) {
        mode_anchor_[i] = position;
        TurnInMode(i, position, delta);
      }
    }
  }

  if (save_timer_ && mode_ == MODE_PLAY && --save_timer_ == 0) {
    settings_request_ = true;
  }
  if (flash_) {
    --flash_;
  }
  if (cleared_) {
    --cleared_;
  }
  UpdateLights();
}

void App::UpdateLights() {
  for (int i = 0; i < NUM_BUTTONS; ++i) {
    SetLight(i, LIGHT_OFF, 0);
  }
  if (flash_) {
    for (int i = 0; i < NUM_BUTTONS; ++i) {
      SetLight(i, LIGHT_GREEN, (flash_ / 100) & 1 ? 16 : 0);
    }
    return;
  }
  if (mode_ == MODE_PAIR) {
    SetLight(gate_light[gate_], LIGHT_GREEN, 16);
    for (int i = 0; i < kNumCvs; ++i) {
      if (settings_.pair[i] == gate_ + 1) {
        SetLight(cv_light[i], LIGHT_GREEN, 16);
      }
    }
    return;
  }

  // Position in the bar, or a free-running one when the clock has stopped.
  float bar = transport_.running()
      ? (static_cast<float>(transport_.step() % kStepsPerBar) + transport_.phase())
          / kStepsPerBar
      : static_cast<float>(time_ % 2000) / 2000.0f;

  switch (recorder_.state()) {
    case RECORDER_IDLE:
      break;
    case RECORDER_ARMED:
      SetLight(BUTTON_REC, LIGHT_GREEN, (time_ / 100) & 1 ? 16 : 0);
      break;
    default:
      SetLight(BUTTON_REC, LIGHT_GREEN, 16);
      break;
  }

  // Overdub: like REC, blinking until a knob moves.
  if (overdub_.channel() >= 0) {
    SetLight(BUTTON_2, LIGHT_GREEN, 16);
  } else if (overdub_.armed()) {
    SetLight(BUTTON_2, LIGHT_GREEN, (time_ / 100) & 1 ? 16 : 0);
  }

  // The centre light: off while frozen. Held long enough to freeze or
  // unfreeze, it shows what letting go will give.
  bool toggle = clear_armed_ && pressed_[BUTTON_CENTER] &&
      !consumed_[BUTTON_CENTER] && held_[BUTTON_CENTER] >= kHoldTime;
  if (cleared_) {
    SetLight(BUTTON_CENTER, LIGHT_GREEN, (cleared_ / 50) & 1 ? 0 : 16);
  } else if (toggle) {
    SetLight(BUTTON_CENTER, LIGHT_GREEN, settings_.frozen ? 16 : 0);
  } else if (!settings_.frozen) {
    SetLight(BUTTON_CENTER, LIGHT_GREEN,
             bar < 0.25f ? static_cast<int>((1.0f - bar * 4.0f) * 16.0f) : 0);
  }
  if (mode_ == MODE_PATTERN_LENGTH) {
    SetLight(BUTTON_4, LIGHT_ORANGE, 16);
  }

  if (mode_ == MODE_TEMPO) {
    SetLight(BUTTON_5, LIGHT_ORANGE, 16);
  }

  // Light 6 is off if the channels do not have the same range.
  const uint8_t* v = settings_.range;
  if (edited_ >= 0 && mode_ == MODE_RANGE) {
    SetLight(BUTTON_6, LightColor(LIGHT_GREEN + v[edited_]), 16);
  } else if (v[0] == v[1] && v[1] == v[2] && v[2] == v[3]) {
    SetLight(BUTTON_6, LightColor(LIGHT_GREEN + v[0]), 16);
  }
}

void App::Process(const AppInput& in, AppOutput* out) {
  ReadKnobs(in.adc);

  tick_ += kBlockSize;
  if (tick_ >= 32) {
    tick_ -= 32;
    Tick(in.button);
  }

  takes_.CopyStep();

  bool evolving = transport_.running() && !settings_.frozen;
  for (int i = 0; i < kNumCvs; ++i) {
    bool started = false;
    if (mode_ == MODE_PLAY && !startup_) {
      started = tracker_[i].Process(reader_[cv_knob[i]].unscaled_pot());
    }
    if (started) {
      touched_ = i;
      if (clear_armed_ && pressed_[BUTTON_CENTER] && !pressed_[BUTTON_REC] &&
          !overdub_.armed()) {
        // The centre button is held: clear the channel.
        consumed_[BUTTON_CENTER] = true;
        if (takes_.take(i).valid()) {
          recorder_.Cancel();
          takes_.Clear(i);
          cleared_ = kClearFlash;
        }
      } else if (recorder_.state() == RECORDER_ARMED && transport_.running()) {
        recorder_.Begin(
            i, tracker_[i].rest(), transport_.step(), transport_.phase());
      } else if (overdub_.armed() && transport_.running()) {
        overdub_.Begin(i);
      }
    }
    // A channel that is overdubbed follows its knob, also when that is still.
    cv_[i].UpdateControls(
        (tracker_[i].moving() || overdub_.writing(i)) && mode_ == MODE_PLAY,
        evolving);
  }
  if (recorder_.state() >= RECORDER_RECORDING && !transport_.running()) {
    recorder_.Cancel();
  }

  float density[kNumGates];
  for (int i = 0; i < kNumGates; ++i) {
    density[i] = Clamp(
        knob_[gate_knob[i]] + knob_cv_[gate_knob[i]], 0.0f, 1.0f);
  }
  if (!startup_) {
    percussion_.UpdateControls(density);
  }

  for (int i = 0; i < kBlockSize; ++i) {
    bool new_step = transport_.Tick(
        in.clock_patched,
        in.clock[i] & GATE_FLAG_RISING,
        in.reset_patched && (in.reset[i] & GATE_FLAG_RISING));
    uint32_t step = transport_.step();
    float phase = transport_.phase();
    uint8_t triggers = 0;
    if (new_step) {
      percussion_.Step(step);
      triggers = percussion_.triggers();
    }
    uint8_t gates = percussion_.Tick(step, phase, transport_.running());
    for (int g = 0; g < kNumGates; ++g) {
      out->gate[g][i] = gates >> g & 1;
    }

    if (i == 0 || new_step) {
      int recording = -1;
      for (int c = 0; c < kNumCvs; ++c) {
        if (recorder_.recording(c)) {
          recording = c;
        }
      }
      if (recording >= 0) {
        int done = recorder_.Process(knob_[cv_knob[recording]], step, phase);
        if (done >= 0) {
          cv_[done].EndLive();
          cv_[done].Calm();
          tracker_[done].LetGo(reader_[cv_knob[done]].unscaled_pot());
        }
      }
      for (int c = 0; c < kNumCvs; ++c) {
        cv_[c].Render(
            takes_, takes_.take(c), recorder_.recording(c), overdub_.writing(c),
            knob_[cv_knob[c]], knob_cv_[cv_knob[c]],
            window_, evolving, step, phase);
        int pair = settings_.pair[c];
        out->voltage[c][i] = cv_[c].Output(
            pair != 0, pair && (triggers >> (pair - 1) & 1));
      }
      if (overdub_.channel() >= 0 && transport_.running()) {
        // What the channel played just now goes into its take.
        overdub_.Process(cv_[overdub_.channel()].dry(), window_, step, phase);
      }
    } else {
      for (int c = 0; c < kNumCvs; ++c) {
        out->voltage[c][i] = out->voltage[c][i - 1];
      }
    }
  }
}

}  // namespace mneme
