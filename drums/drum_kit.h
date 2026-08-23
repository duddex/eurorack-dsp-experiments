// The four Peaks drum voices behind one interface, plus the pattern
// conventions shared by the drum tools.

#ifndef DRUMS_DRUM_KIT_H_
#define DRUMS_DRUM_KIT_H_

#include <cstddef>
#include <cstdint>

#include "peaks/drums/bass_drum.h"
#include "peaks/drums/fm_drum.h"
#include "peaks/drums/high_hat.h"
#include "peaks/drums/snare_drum.h"
#include "peaks/gate_processor.h"

namespace drums {

enum VoiceId {
  VOICE_BD,
  VOICE_SD,
  VOICE_HH,
  VOICE_FM,
  VOICE_COUNT
};

struct VoiceInfo {
  const char* name;
  const char* short_name;
  const char* option;
  const char* parameter_names;
  const char* default_pattern;
  double default_gain;
  uint16_t default_parameters[4];
};

extern const VoiceInfo kVoices[VOICE_COUNT];

// Returns the velocity of a pattern character, or -1.0 if it is not valid.
double VelocityFromChar(char c);

// Per-voice gate state, kept across block boundaries so a gate started near
// the end of one block continues correctly into the next.
struct GateState {
  GateState() : remaining(0), previous_high(false), velocity(0.0) { }

  peaks::GateFlags Next(bool trigger, double level, size_t gate_samples);

  size_t remaining;
  bool previous_high;
  double velocity;
};

class DrumKit {
 public:
  DrumKit() { }
  ~DrumKit() { }

  void Init();
  void Configure(VoiceId id, const uint16_t* parameters);
  void Process(
      VoiceId id, const peaks::GateFlags* gates, int16_t* out, size_t size);

 private:
  peaks::BassDrum bd_;
  peaks::SnareDrum sd_;
  peaks::HighHat hh_;
  peaks::FmDrum fm_;

  DrumKit(const DrumKit&);
  void operator=(const DrumKit&);
};

}  // namespace drums

#endif  // DRUMS_DRUM_KIT_H_
