// Command line drum loop renderer built on the Mutable Instruments Peaks
// drum models (eurorack/peaks/drums). Writes a 16-bit mono 48kHz WAV file.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "peaks/drums/bass_drum.h"
#include "peaks/drums/fm_drum.h"
#include "peaks/drums/high_hat.h"
#include "peaks/drums/snare_drum.h"
#include "stmlib/utils/random.h"

namespace {

// The Peaks drum models hardcode their envelope timings for 48kHz.
const uint32_t kSampleRate = 48000;

enum VoiceId {
  VOICE_BD,
  VOICE_SD,
  VOICE_HH,
  VOICE_FM,
  VOICE_COUNT
};

struct Voice {
  const char* name;
  const char* option;
  const char* parameter_names;
  std::string pattern;
  double gain;
  uint16_t parameters[4];
};

Voice g_voices[VOICE_COUNT] = {
  { "bass drum", "bd", "frequency,punch,tone,decay",
    "X..x..X...X..x..", 1.00, { 32768, 40000, 32768, 32768 } },
  { "snare drum", "sd", "frequency,tone,snappy,decay",
    "....X.......X...", 0.80, { 32768, 20000, 32768, 32768 } },
  { "high hat", "hh", "(none)",
    "x.o.x.o.x.o.x.o.", 0.45, { 0, 0, 0, 0 } },
  { "fm drum", "fm", "frequency,fm-amount,decay,noise",
    "", 0.70, { 25000, 8192, 65535, 0 } },
};

double g_bpm = 120.0;
long g_bars = 2;
long g_steps_per_bar = 16;
double g_gate_length = 0.5;
double g_tail_ms = 500.0;
double g_master_gain = 1.0;
bool g_normalize = true;
uint32_t g_seed = 1;
std::string g_output = "drumloop.wav";

void PrintUsage(const char* program) {
  printf(
      "Usage: %s [options]\n"
      "\n"
      "Renders a drum loop with the Peaks drum models to a 16-bit mono WAV\n"
      "file at %u Hz.\n"
      "\n"
      "Options:\n"
      "  -o, --output FILE      Output file (default: %s)\n"
      "  -t, --tempo BPM        Tempo in beats per minute (default: 120)\n"
      "  -b, --bars N           Number of 4/4 bars to render (default: 2)\n"
      "  -s, --steps N          Steps per bar (default: 16)\n"
      "  -g, --gate FRACTION    Gate length as a fraction of a step "
      "(default: 0.5)\n"
      "      --tail MS          Extra time rendered after the last step "
      "(default: 500)\n"
      "      --master GAIN      Master gain applied after mixing "
      "(default: 1.0)\n"
      "      --no-normalize     Do not peak-normalize the mix\n"
      "      --seed N           Seed of the noise generator (default: 1)\n"
      "  -h, --help             Show this message\n"
      "\n"
      "Per voice options (VOICE is bd, sd, hh or fm):\n"
      "      --VOICE PATTERN    Step pattern, repeated to fill the loop\n"
      "      --VOICE-gain GAIN  Voice gain in the mix\n"
      "      --VOICE-params A,B,C,D\n"
      "                         Four Peaks parameters, each 0..65535\n"
      "\n"
      "Pattern characters:\n"
      "  X        accent hit (velocity 1.0)\n"
      "  x        normal hit (velocity 0.85)\n"
      "  o        ghost hit (velocity 0.5)\n"
      "  1..9     hit with velocity n/9\n"
      "  . - _ 0  rest\n"
      "\n"
      "Defaults per voice:\n",
      program, kSampleRate, g_output.c_str());
  for (size_t i = 0; i < VOICE_COUNT; ++i) {
    const Voice& v = g_voices[i];
    printf("  %-2s  %-10s  gain %.2f  pattern \"%s\"\n      params: %s = "
           "%u,%u,%u,%u\n",
           v.option, v.name, v.gain, v.pattern.c_str(), v.parameter_names,
           v.parameters[0], v.parameters[1], v.parameters[2], v.parameters[3]);
  }
  printf(
      "\n"
      "Example:\n"
      "  %s -t 92 -b 4 --bd \"X..x..X...X..x..\" --sd \"....X.......X..o\" \\\n"
      "      --hh \"xoxoxoxoxoxoxoxo\" -o funk.wav\n",
      program);
}

// Returns the velocity of a pattern character, or -1.0 if it is not valid.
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

bool ParseDouble(const char* text, double* value) {
  char* end = NULL;
  double v = strtod(text, &end);
  if (end == text || *end != '\0') {
    return false;
  }
  *value = v;
  return true;
}

bool ParseLong(const char* text, long* value) {
  char* end = NULL;
  long v = strtol(text, &end, 10);
  if (end == text || *end != '\0') {
    return false;
  }
  *value = v;
  return true;
}

bool ParseParameters(const char* text, uint16_t* values) {
  const char* p = text;
  for (size_t i = 0; i < 4; ++i) {
    char* end = NULL;
    unsigned long v = strtoul(p, &end, 10);
    if (end == p || v > 65535) {
      return false;
    }
    values[i] = static_cast<uint16_t>(v);
    p = end;
    if (i < 3) {
      if (*p != ',') {
        return false;
      }
      ++p;
    }
  }
  return *p == '\0';
}

bool ValidatePattern(const Voice& voice) {
  for (size_t i = 0; i < voice.pattern.size(); ++i) {
    if (VelocityFromChar(voice.pattern[i]) < 0.0) {
      fprintf(stderr, "error: invalid character '%c' in %s pattern\n",
              voice.pattern[i], voice.name);
      return false;
    }
  }
  return true;
}

void WriteU32(FILE* f, uint32_t value) {
  uint8_t bytes[4] = {
      static_cast<uint8_t>(value),
      static_cast<uint8_t>(value >> 8),
      static_cast<uint8_t>(value >> 16),
      static_cast<uint8_t>(value >> 24) };
  fwrite(bytes, 1, sizeof(bytes), f);
}

void WriteU16(FILE* f, uint16_t value) {
  uint8_t bytes[2] = {
      static_cast<uint8_t>(value),
      static_cast<uint8_t>(value >> 8) };
  fwrite(bytes, 1, sizeof(bytes), f);
}

bool WriteWav(const char* path, const std::vector<int16_t>& samples) {
  FILE* f = fopen(path, "wb");
  if (!f) {
    fprintf(stderr, "error: cannot open %s for writing\n", path);
    return false;
  }
  const uint32_t data_bytes = static_cast<uint32_t>(samples.size() * 2);
  fwrite("RIFF", 1, 4, f);
  WriteU32(f, 36 + data_bytes);
  fwrite("WAVE", 1, 4, f);
  fwrite("fmt ", 1, 4, f);
  WriteU32(f, 16);
  WriteU16(f, 1);  // PCM.
  WriteU16(f, 1);  // Mono.
  WriteU32(f, kSampleRate);
  WriteU32(f, kSampleRate * 2);
  WriteU16(f, 2);
  WriteU16(f, 16);
  fwrite("data", 1, 4, f);
  WriteU32(f, data_bytes);
  for (size_t i = 0; i < samples.size(); ++i) {
    WriteU16(f, static_cast<uint16_t>(samples[i]));
  }
  bool ok = ferror(f) == 0;
  if (fclose(f) != 0) {
    ok = false;
  }
  if (!ok) {
    fprintf(stderr, "error: failed to write %s\n", path);
  }
  return ok;
}

// The Peaks voices leave part of their state uninitialized in Init(), which is
// harmless on the module but not when the objects live on a host stack.
template<typename T>
void ResetVoice(T* voice) {
  memset(static_cast<void*>(voice), 0, sizeof(T));
  voice->Init();
}

void RenderVoice(
    VoiceId id,
    const std::vector<peaks::GateFlags>& gates,
    std::vector<int16_t>* out) {
  uint16_t* parameters = g_voices[id].parameters;
  switch (id) {
    case VOICE_BD: {
      peaks::BassDrum drum;
      ResetVoice(&drum);
      drum.Configure(parameters, peaks::CONTROL_MODE_FULL);
      drum.Process(&gates[0], &(*out)[0], out->size());
      break;
    }
    case VOICE_SD: {
      peaks::SnareDrum drum;
      ResetVoice(&drum);
      drum.Configure(parameters, peaks::CONTROL_MODE_FULL);
      drum.Process(&gates[0], &(*out)[0], out->size());
      break;
    }
    case VOICE_HH: {
      peaks::HighHat drum;
      ResetVoice(&drum);
      drum.Process(&gates[0], &(*out)[0], out->size());
      break;
    }
    case VOICE_FM: {
      peaks::FmDrum drum;
      ResetVoice(&drum);
      drum.set_sd_range(false);
      drum.Configure(parameters, peaks::CONTROL_MODE_FULL);
      drum.Process(&gates[0], &(*out)[0], out->size());
      break;
    }
    default:
      break;
  }
}

const char* NextArgument(int argc, char** argv, int* i, const char* option) {
  if (*i + 1 >= argc) {
    fprintf(stderr, "error: %s requires a value\n", option);
    exit(1);
  }
  return argv[++(*i)];
}

bool ParseVoiceArgument(int argc, char** argv, int* i, bool* error) {
  for (size_t v = 0; v < VOICE_COUNT; ++v) {
    char pattern_option[16];
    char gain_option[24];
    char params_option[24];
    snprintf(pattern_option, sizeof(pattern_option), "--%s",
             g_voices[v].option);
    snprintf(gain_option, sizeof(gain_option), "--%s-gain",
             g_voices[v].option);
    snprintf(params_option, sizeof(params_option), "--%s-params",
             g_voices[v].option);

    if (!strcmp(argv[*i], pattern_option)) {
      g_voices[v].pattern = NextArgument(argc, argv, i, pattern_option);
      return true;
    }
    if (!strcmp(argv[*i], gain_option)) {
      const char* value = NextArgument(argc, argv, i, gain_option);
      if (!ParseDouble(value, &g_voices[v].gain) || g_voices[v].gain < 0.0) {
        fprintf(stderr, "error: invalid gain '%s'\n", value);
        *error = true;
      }
      return true;
    }
    if (!strcmp(argv[*i], params_option)) {
      const char* value = NextArgument(argc, argv, i, params_option);
      if (!ParseParameters(value, g_voices[v].parameters)) {
        fprintf(stderr,
                "error: %s expects four values 0..65535 (%s), got '%s'\n",
                params_option, g_voices[v].parameter_names, value);
        *error = true;
      }
      return true;
    }
  }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    bool error = false;
    if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
      PrintUsage(argv[0]);
      return 0;
    } else if (!strcmp(arg, "-o") || !strcmp(arg, "--output")) {
      g_output = NextArgument(argc, argv, &i, arg);
    } else if (!strcmp(arg, "-t") || !strcmp(arg, "--tempo")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_bpm) || g_bpm < 20.0 || g_bpm > 400.0) {
        fprintf(stderr, "error: tempo must be between 20 and 400\n");
        return 1;
      }
    } else if (!strcmp(arg, "-b") || !strcmp(arg, "--bars")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseLong(value, &g_bars) || g_bars < 1 || g_bars > 256) {
        fprintf(stderr, "error: bars must be between 1 and 256\n");
        return 1;
      }
    } else if (!strcmp(arg, "-s") || !strcmp(arg, "--steps")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseLong(value, &g_steps_per_bar) ||
          g_steps_per_bar < 1 || g_steps_per_bar > 64) {
        fprintf(stderr, "error: steps must be between 1 and 64\n");
        return 1;
      }
    } else if (!strcmp(arg, "-g") || !strcmp(arg, "--gate")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_gate_length) ||
          g_gate_length <= 0.0 || g_gate_length > 1.0) {
        fprintf(stderr, "error: gate must be in ]0, 1]\n");
        return 1;
      }
    } else if (!strcmp(arg, "--tail")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_tail_ms) ||
          g_tail_ms < 0.0 || g_tail_ms > 10000.0) {
        fprintf(stderr, "error: tail must be between 0 and 10000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--master")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_master_gain) ||
          g_master_gain <= 0.0 || g_master_gain > 8.0) {
        fprintf(stderr, "error: master gain must be in ]0, 8]\n");
        return 1;
      }
    } else if (!strcmp(arg, "--no-normalize")) {
      g_normalize = false;
    } else if (!strcmp(arg, "--seed")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      long seed = 0;
      if (!ParseLong(value, &seed) || seed < 0) {
        fprintf(stderr, "error: seed must be a positive integer\n");
        return 1;
      }
      g_seed = static_cast<uint32_t>(seed);
    } else if (ParseVoiceArgument(argc, argv, &i, &error)) {
      if (error) {
        return 1;
      }
    } else {
      fprintf(stderr, "error: unknown option '%s'\n", arg);
      fprintf(stderr, "Run '%s --help' for usage.\n", argv[0]);
      return 1;
    }
  }

  for (size_t v = 0; v < VOICE_COUNT; ++v) {
    if (!ValidatePattern(g_voices[v])) {
      return 1;
    }
  }

  stmlib::Random::Seed(g_seed);

  const double samples_per_step =
      60.0 / g_bpm * 4.0 / static_cast<double>(g_steps_per_bar) * kSampleRate;
  const size_t total_steps =
      static_cast<size_t>(g_bars) * static_cast<size_t>(g_steps_per_bar);
  const size_t loop_samples =
      static_cast<size_t>(total_steps * samples_per_step + 0.5);
  const size_t tail_samples =
      static_cast<size_t>(g_tail_ms * 1e-3 * kSampleRate + 0.5);
  const size_t total_samples = loop_samples + tail_samples;
  const size_t gate_samples =
      static_cast<size_t>(samples_per_step * g_gate_length + 0.5) + 1;

  std::vector<double> mix(total_samples, 0.0);
  std::vector<peaks::GateFlags> gates(total_samples, peaks::GATE_FLAG_LOW);
  std::vector<double> velocity(total_samples, 0.0);
  std::vector<int16_t> voice_out(total_samples, 0);

  for (size_t v = 0; v < VOICE_COUNT; ++v) {
    const Voice& voice = g_voices[v];
    if (voice.pattern.empty() || voice.gain <= 0.0) {
      continue;
    }

    std::fill(gates.begin(), gates.end(),
              static_cast<peaks::GateFlags>(peaks::GATE_FLAG_LOW));
    std::fill(velocity.begin(), velocity.end(), 0.0);

    size_t num_hits = 0;
    for (size_t step = 0; step < total_steps; ++step) {
      const double v_level =
          VelocityFromChar(voice.pattern[step % voice.pattern.size()]);
      if (v_level <= 0.0) {
        continue;
      }
      const size_t start =
          static_cast<size_t>(static_cast<double>(step) * samples_per_step +
                              0.5);
      if (start >= total_samples) {
        break;
      }
      size_t end = start + gate_samples;
      if (end > total_samples) {
        end = total_samples;
      }
      gates[start] = peaks::GATE_FLAG_RISING | peaks::GATE_FLAG_HIGH;
      for (size_t i = start + 1; i < end; ++i) {
        gates[i] = peaks::GATE_FLAG_HIGH;
      }
      if (end < total_samples) {
        gates[end] = peaks::GATE_FLAG_FALLING;
      }
      // Later hits overwrite the tail of the previous one.
      for (size_t i = start; i < total_samples; ++i) {
        velocity[i] = v_level;
      }
      ++num_hits;
    }

    RenderVoice(static_cast<VoiceId>(v), gates, &voice_out);
    for (size_t i = 0; i < total_samples; ++i) {
      mix[i] += static_cast<double>(voice_out[i]) * velocity[i] * voice.gain;
    }
    printf("%-10s %3u hits  gain %.2f  pattern \"%s\"\n",
           voice.name, static_cast<unsigned>(num_hits), voice.gain,
           voice.pattern.c_str());
  }

  double peak = 0.0;
  for (size_t i = 0; i < total_samples; ++i) {
    const double a = fabs(mix[i]);
    if (a > peak) {
      peak = a;
    }
  }

  double scale = g_master_gain;
  if (g_normalize && peak > 0.0) {
    scale *= 32767.0 * 0.891 / peak;
  }

  std::vector<int16_t> samples(total_samples, 0);
  size_t clipped = 0;
  for (size_t i = 0; i < total_samples; ++i) {
    double s = mix[i] * scale;
    if (s > 32767.0) {
      s = 32767.0;
      ++clipped;
    } else if (s < -32767.0) {
      s = -32767.0;
      ++clipped;
    }
    samples[i] = static_cast<int16_t>(s > 0.0 ? s + 0.5 : s - 0.5);
  }

  if (!WriteWav(g_output.c_str(), samples)) {
    return 1;
  }

  printf("\n%.2f BPM, %ld bar(s) of %ld steps, %.2f s -> %s\n",
         g_bpm, g_bars, g_steps_per_bar,
         static_cast<double>(total_samples) / kSampleRate, g_output.c_str());
  if (clipped) {
    printf("warning: %u samples clipped, lower --master or the voice gains\n",
           static_cast<unsigned>(clipped));
  }
  return 0;
}
