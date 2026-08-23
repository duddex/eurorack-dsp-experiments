#include "drums/drum_kit.h"

#include <cstring>

namespace drums {

const VoiceInfo kVoices[VOICE_COUNT] = {
  { "bass drum", "BD", "bd", "frequency,punch,tone,decay",
    "X..x..X...X..x..", 1.00, { 32768, 40000, 32768, 32768 } },
  { "snare drum", "SD", "sd", "frequency,tone,snappy,decay",
    "....X.......X...", 0.80, { 32768, 20000, 32768, 32768 } },
  { "high hat", "HH", "hh", "(none)",
    "x.o.x.o.x.o.x.o.", 0.45, { 0, 0, 0, 0 } },
  { "fm drum", "FM", "fm", "frequency,fm-amount,decay,noise",
    "................", 0.70, { 25000, 8192, 65535, 0 } },
};

double VelocityFromChar(char c) {
  switch (c) {
    case 'X': return 1.0;
    case 'x': return 0.85;
    case 'o': return 0.5;
    case '.': case '-': case '_': case '0': case ' ': return 0.0;
    default: break;
  }
  if (c >= '1' && c <= '9') {
    return static_cast<double>(c - '0') / 9.0;
  }
  return -1.0;
}

peaks::GateFlags GateState::Next(
    bool trigger, double level, size_t gate_samples) {
  peaks::GateFlags flags;
  if (trigger) {
    flags = peaks::GATE_FLAG_RISING | peaks::GATE_FLAG_HIGH;
    remaining = gate_samples;
    velocity = level;
  } else if (remaining > 0) {
    flags = peaks::GATE_FLAG_HIGH;
  } else if (previous_high) {
    flags = peaks::GATE_FLAG_FALLING;
  } else {
    flags = peaks::GATE_FLAG_LOW;
  }
  if (remaining > 0) {
    --remaining;
  }
  previous_high = (flags & peaks::GATE_FLAG_HIGH) != 0;
  return flags;
}

namespace {

// The Peaks voices leave part of their state uninitialized in Init(), which is
// harmless on the module but not when the objects live on a host stack.
template<typename T>
void ResetVoice(T* voice) {
  memset(static_cast<void*>(voice), 0, sizeof(T));
  voice->Init();
}

}  // namespace

void DrumKit::Init() {
  ResetVoice(&bd_);
  ResetVoice(&sd_);
  ResetVoice(&hh_);
  ResetVoice(&fm_);
  fm_.set_sd_range(false);
  for (size_t i = 0; i < VOICE_COUNT; ++i) {
    Configure(static_cast<VoiceId>(i), kVoices[i].default_parameters);
  }
}

void DrumKit::Configure(VoiceId id, const uint16_t* parameters) {
  // Peaks takes a mutable pointer although it only reads from it.
  uint16_t copy[4] = { parameters[0], parameters[1], parameters[2],
                       parameters[3] };
  switch (id) {
    case VOICE_BD: bd_.Configure(copy, peaks::CONTROL_MODE_FULL); break;
    case VOICE_SD: sd_.Configure(copy, peaks::CONTROL_MODE_FULL); break;
    case VOICE_HH: hh_.Configure(copy, peaks::CONTROL_MODE_FULL); break;
    case VOICE_FM: fm_.Configure(copy, peaks::CONTROL_MODE_FULL); break;
    default: break;
  }
}

void DrumKit::Process(
    VoiceId id, const peaks::GateFlags* gates, int16_t* out, size_t size) {
  switch (id) {
    case VOICE_BD: bd_.Process(gates, out, size); break;
    case VOICE_SD: sd_.Process(gates, out, size); break;
    case VOICE_HH: hh_.Process(gates, out, size); break;
    case VOICE_FM: fm_.Process(gates, out, size); break;
    default: break;
  }
}

}  // namespace drums
