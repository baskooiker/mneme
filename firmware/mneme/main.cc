// Mneme: gesture recorder and percussion generator for Mutable Instruments
// Marbles. Connects the app to the original Marbles drivers.

#include <algorithm>

#include <stm32f4xx_conf.h>

#include "marbles/drivers/adc.h"
#include "marbles/drivers/clock_inputs.h"
#include "marbles/drivers/dac.h"
#include "marbles/drivers/gate_outputs.h"
#include "marbles/drivers/leds.h"
#include "marbles/drivers/rng.h"
#include "marbles/drivers/switches.h"
#include "marbles/drivers/system.h"
#include "marbles/io_buffer.h"
#include "marbles/settings.h"

#include "mneme/app.h"
#include "mneme/take_storage.h"

using namespace marbles;
using namespace std;
using namespace stmlib;

// The gates rise a little after the CVs have changed.
const size_t kGateDelay = 2;

Adc adc;
ClockInputs clock_inputs;
Dac dac;
GateOutputs gate_outputs;
IOBuffer io_buffer;
Leds leds;
Rng rng;
Settings settings;
Switches switches;

mneme::App app;

bool gate_tail[kNumGateOutputs][kGateDelay];
uint8_t light_pwm;

extern "C" {

int __errno;

void NMI_Handler() { }
void HardFault_Handler() { while (1); }
void MemManage_Handler() { while (1); }
void BusFault_Handler() { while (1); }
void UsageFault_Handler() { while (1); }
void SVC_Handler() { }
void DebugMon_Handler() { }
void PendSV_Handler() { }

void SysTick_Handler() {
  IWDG_ReloadCounter();
  switches.Debounce();

  light_pwm = (light_pwm + 1) & 15;
  static const LedColor colors[] = {
    LED_COLOR_OFF, LED_COLOR_GREEN, LED_COLOR_YELLOW, LED_COLOR_RED
  };
  for (int i = 0; i < LED_LAST; ++i) {
    const mneme::Light& light = app.light(i);
    leds.set(Led(i), light.level > light_pwm ? colors[light.color] : LED_COLOR_OFF);
  }
  leds.Write();
}

}

// Cycle counter, which keeps running while the flash is being erased.
volatile uint32_t& kDemcr = *reinterpret_cast<volatile uint32_t*>(0xe000edfc);
volatile uint32_t& kDwtCtrl = *reinterpret_cast<volatile uint32_t*>(0xe0001000);
volatile uint32_t& kDwtCount = *reinterpret_cast<volatile uint32_t*>(0xe0001004);

IOBuffer::Slice FillBuffer(size_t size) {
  IOBuffer::Slice s = io_buffer.NextSlice(size);
  gate_outputs.Write(s);
  clock_inputs.Read(s, size);
  if (io_buffer.new_block()) {
    const uint16_t* values = adc.values();
    copy(&values[0], &values[ADC_CHANNEL_LAST * 2], &s.block->adc_value[0]);
    adc.Convert();
    clock_inputs.ReadNormalization(s.block);
  }
  return s;
}

inline uint16_t DacCode(int index, float voltage) {
  const float scale = settings.calibration_data().dac_scale[index];
  const float offset = settings.calibration_data().dac_offset[index];
  return ClipU16(static_cast<int32_t>(voltage * scale + offset));
}

void Process(IOBuffer::Block* block, size_t size) {
  mneme::AppInput in;
  mneme::AppOutput out;
  in.adc = &block->adc_value[0];
  in.clock = block->input[0];
  in.reset = block->input[1];
  in.clock_patched = block->input_patched[0];
  in.reset_patched = block->input_patched[1];
  for (int i = 0; i < SWITCH_LAST; ++i) {
    in.button[i] = switches.pressed(Switch(i));
  }
  app.Process(in, &out);

  for (size_t c = 0; c < kNumCvOutputs; ++c) {
    for (size_t i = 0; i < size; ++i) {
      block->cv_output[c][i] = DacCode(c, out.voltage[c][i]);
    }
  }
  for (size_t g = 0; g < kNumGateOutputs; ++g) {
    for (size_t i = 0; i < kGateDelay; ++i) {
      block->gate_output[g][i] = gate_tail[g][i];
      gate_tail[g][i] = out.gate[g][size - kGateDelay + i];
    }
    for (size_t i = kGateDelay; i < size; ++i) {
      block->gate_output[g][i] = out.gate[g][i - kGateDelay];
    }
  }
}

void Save() {
  bool save_settings = app.TakeSettingsRequest();
  bool save_takes = app.TakeSaveRequest();
  if (!save_settings && !save_takes) {
    return;
  }
  uint32_t start = kDwtCount;
  if (save_settings || save_takes) {
    app.settings().Pack(settings.mutable_state()->padding);
    settings.SaveState();
  }
  if (save_takes) {
    mneme::TakeStorage::Save(app.mutable_takes());
  }
  // Keep time with the clock that went on during the erase.
  float samples = static_cast<float>(kDwtCount - start) *
      (mneme::kSampleRate / static_cast<float>(F_CPU));
  if (samples > 160.0f) {
    app.Skip(samples);
  }
}

void Init() {
  System sys;
  sys.Init(true);
  settings.Init();

  kDemcr |= 1 << 24;
  kDwtCount = 0;
  kDwtCtrl |= 1;

  clock_inputs.Init();
  dac.Init(static_cast<int>(mneme::kSampleRate), 1);
  rng.Init();
  gate_outputs.Init();
  io_buffer.Init();
  adc.Init(false);
  leds.Init();
  switches.Init();

  uint32_t seed = 0x4d4e4d45;
  for (int i = 0; i < 100000; ++i) {
    if (rng.readable()) {
      seed ^= rng.data();
      break;
    }
  }
  CalibrationData* calibration = settings.mutable_calibration_data();
  app.Init(seed, calibration->adc_scale, calibration->adc_offset);

  mneme::AppSettings app_settings = app.settings();
  if (app_settings.Unpack(settings.state().padding)) {
    app.ApplySettings(app_settings);
  }
  mneme::TakeStorage::Load(app.mutable_takes());

  sys.StartTimers();
  dac.Start(&FillBuffer);
}

int main(void) {
  Init();
  while (1) {
    io_buffer.Process(&Process);
    Save();
  }
}
