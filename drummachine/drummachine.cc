// Realtime drum machine: streams the Mutable Instruments Peaks drum models to
// the speakers through the Windows multimedia API, looping until stopped.

#include <conio.h>
#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "audio/wave_out.h"

#include "peaks/drums/bass_drum.h"
#include "peaks/drums/fm_drum.h"
#include "peaks/drums/high_hat.h"
#include "peaks/drums/snare_drum.h"
#include "stmlib/utils/random.h"

namespace {

// The Peaks drum models hardcode their envelope timings for 48kHz.
const uint32_t kSampleRate = 48000;
const size_t kNumBlocks = 3;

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

  // Streaming state.
  size_t gate_remaining;
  bool previous_high;
  double velocity;
};

Voice g_voices[VOICE_COUNT] = {
  { "bass drum", "bd", "frequency,punch,tone,decay",
    "X..x..X...X..x..", 1.00, { 32768, 40000, 32768, 32768 }, 0, false, 0.0 },
  { "snare drum", "sd", "frequency,tone,snappy,decay",
    "....X.......X...", 0.80, { 32768, 20000, 32768, 32768 }, 0, false, 0.0 },
  { "high hat", "hh", "(none)",
    "x.o.x.o.x.o.x.o.", 0.45, { 0, 0, 0, 0 }, 0, false, 0.0 },
  { "fm drum", "fm", "frequency,fm-amount,decay,noise",
    "", 0.70, { 25000, 8192, 65535, 0 }, 0, false, 0.0 },
};

struct DrumKit {
  peaks::BassDrum bd;
  peaks::SnareDrum sd;
  peaks::HighHat hh;
  peaks::FmDrum fm;
};

double g_bpm = 120.0;
long g_steps_per_bar = 16;
double g_gate_length = 0.5;
double g_master_gain = 0.5;
double g_duration_s = 0.0;
double g_latency_ms = 60.0;
uint32_t g_seed = 1;

volatile bool g_running = true;

BOOL WINAPI ConsoleHandler(DWORD signal) {
  if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT ||
      signal == CTRL_CLOSE_EVENT) {
    g_running = false;
    return TRUE;
  }
  return FALSE;
}

void PrintUsage(const char* program) {
  printf(
      "Usage: %s [options]\n"
      "\n"
      "Plays a drum loop through the default audio device with the Peaks drum\n"
      "models, at %u Hz, until a key is pressed or Ctrl+C is received.\n"
      "\n"
      "Options:\n"
      "  -t, --tempo BPM        Tempo in beats per minute (default: 120)\n"
      "  -s, --steps N          Steps per bar (default: 16)\n"
      "  -g, --gate FRACTION    Gate length as a fraction of a step "
      "(default: 0.5)\n"
      "      --master GAIN      Output gain (default: 0.5)\n"
      "      --latency MS       Output latency (default: 60)\n"
      "      --duration SEC     Stop after SEC seconds, 0 plays until stopped\n"
      "                         (default: 0)\n"
      "      --seed N           Seed of the noise generator (default: 1)\n"
      "  -h, --help             Show this message\n"
      "\n"
      "Per voice options (VOICE is bd, sd, hh or fm):\n"
      "      --VOICE PATTERN    Step pattern, repeated to fill the bar\n"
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
      program, kSampleRate);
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
      "  %s -t 96 --hh \"xoxoxoxoxoxoxoxo\" --fm \"........x.......\"\n",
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

// The Peaks voices leave part of their state uninitialized in Init(), which is
// harmless on the module but not when the objects live on a host stack.
template<typename T>
void ResetVoice(T* voice) {
  memset(static_cast<void*>(voice), 0, sizeof(T));
  voice->Init();
}

void InitKit(DrumKit* kit) {
  ResetVoice(&kit->bd);
  kit->bd.Configure(g_voices[VOICE_BD].parameters, peaks::CONTROL_MODE_FULL);
  ResetVoice(&kit->sd);
  kit->sd.Configure(g_voices[VOICE_SD].parameters, peaks::CONTROL_MODE_FULL);
  ResetVoice(&kit->hh);
  ResetVoice(&kit->fm);
  kit->fm.set_sd_range(false);
  kit->fm.Configure(g_voices[VOICE_FM].parameters, peaks::CONTROL_MODE_FULL);
}

void RenderVoice(
    DrumKit* kit,
    VoiceId id,
    const peaks::GateFlags* gates,
    int16_t* out,
    size_t size) {
  switch (id) {
    case VOICE_BD: kit->bd.Process(gates, out, size); break;
    case VOICE_SD: kit->sd.Process(gates, out, size); break;
    case VOICE_HH: kit->hh.Process(gates, out, size); break;
    case VOICE_FM: kit->fm.Process(gates, out, size); break;
    default: break;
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
    } else if (!strcmp(arg, "-t") || !strcmp(arg, "--tempo")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_bpm) || g_bpm < 20.0 || g_bpm > 400.0) {
        fprintf(stderr, "error: tempo must be between 20 and 400\n");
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
    } else if (!strcmp(arg, "--master")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_master_gain) ||
          g_master_gain <= 0.0 || g_master_gain > 8.0) {
        fprintf(stderr, "error: master gain must be in ]0, 8]\n");
        return 1;
      }
    } else if (!strcmp(arg, "--latency")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_latency_ms) ||
          g_latency_ms < 5.0 || g_latency_ms > 500.0) {
        fprintf(stderr, "error: latency must be between 5 and 500 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--duration")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      if (!ParseDouble(value, &g_duration_s) ||
          g_duration_s < 0.0 || g_duration_s > 86400.0) {
        fprintf(stderr, "error: duration must be between 0 and 86400 s\n");
        return 1;
      }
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
    const std::string& pattern = g_voices[v].pattern;
    for (size_t i = 0; i < pattern.size(); ++i) {
      if (VelocityFromChar(pattern[i]) < 0.0) {
        fprintf(stderr, "error: invalid character '%c' in %s pattern\n",
                pattern[i], g_voices[v].name);
        return 1;
      }
    }
  }

  stmlib::Random::Seed(g_seed);

  DrumKit kit;
  InitKit(&kit);

  const double samples_per_step =
      60.0 / g_bpm * 4.0 / static_cast<double>(g_steps_per_bar) * kSampleRate;
  const size_t gate_samples =
      static_cast<size_t>(samples_per_step * g_gate_length + 0.5) + 1;
  const size_t block_size =
      static_cast<size_t>(g_latency_ms * 1e-3 * kSampleRate / kNumBlocks + 0.5);
  const uint64_t duration_samples = g_duration_s > 0.0
      ? static_cast<uint64_t>(g_duration_s * kSampleRate)
      : 0;

  audio::WaveOut device;
  if (!device.Open(kSampleRate, block_size, kNumBlocks)) {
    fprintf(stderr, "error: %s\n", device.last_error());
    return 1;
  }
  SetConsoleCtrlHandler(ConsoleHandler, TRUE);

  printf("%.2f BPM, %ld steps per bar, %.0f ms latency\n",
         g_bpm, g_steps_per_bar, g_latency_ms);
  for (size_t v = 0; v < VOICE_COUNT; ++v) {
    if (!g_voices[v].pattern.empty() && g_voices[v].gain > 0.0) {
      printf("  %-10s gain %.2f  \"%s\"\n", g_voices[v].name, g_voices[v].gain,
             g_voices[v].pattern.c_str());
    }
  }
  printf("\nPlaying, press any key to stop.\n");

  std::vector<peaks::GateFlags> gates(block_size, peaks::GATE_FLAG_LOW);
  std::vector<double> velocity(block_size, 0.0);
  std::vector<int16_t> voice_out(block_size, 0);
  std::vector<double> mix(block_size, 0.0);
  std::vector<int16_t> output(block_size, 0);
  std::vector<uint64_t> step_index(block_size, 0);
  std::vector<unsigned char> step_starts(block_size, 0);

  uint64_t position = 0;
  uint64_t clipped = 0;
  uint64_t previous_step = ~static_cast<uint64_t>(0);
  long displayed_step = -1;

  while (g_running) {
    if (_kbhit()) {
      _getch();
      break;
    }
    if (duration_samples && position >= duration_samples) {
      break;
    }

    // A step starts on the first sample that falls into it, which is not
    // always the rounded step boundary.
    for (size_t i = 0; i < block_size; ++i) {
      const uint64_t step = static_cast<uint64_t>(
          static_cast<double>(position + i) / samples_per_step);
      step_index[i] = step;
      step_starts[i] = step != previous_step ? 1 : 0;
      previous_step = step;
      mix[i] = 0.0;
    }

    for (size_t v = 0; v < VOICE_COUNT; ++v) {
      Voice& voice = g_voices[v];
      if (voice.pattern.empty() || voice.gain <= 0.0) {
        continue;
      }

      for (size_t i = 0; i < block_size; ++i) {
        bool trigger = false;
        if (step_starts[i]) {
          const double level = VelocityFromChar(
              voice.pattern[step_index[i] % voice.pattern.size()]);
          if (level > 0.0) {
            trigger = true;
            voice.velocity = level;
          }
        }

        peaks::GateFlags flags;
        if (trigger) {
          flags = peaks::GATE_FLAG_RISING | peaks::GATE_FLAG_HIGH;
          voice.gate_remaining = gate_samples;
        } else if (voice.gate_remaining > 0) {
          flags = peaks::GATE_FLAG_HIGH;
        } else if (voice.previous_high) {
          flags = peaks::GATE_FLAG_FALLING;
        } else {
          flags = peaks::GATE_FLAG_LOW;
        }
        if (voice.gate_remaining > 0) {
          --voice.gate_remaining;
        }
        voice.previous_high = (flags & peaks::GATE_FLAG_HIGH) != 0;

        gates[i] = flags;
        velocity[i] = voice.velocity;
      }

      RenderVoice(&kit, static_cast<VoiceId>(v), &gates[0], &voice_out[0],
                  block_size);
      for (size_t i = 0; i < block_size; ++i) {
        mix[i] += static_cast<double>(voice_out[i]) * velocity[i] * voice.gain;
      }
    }

    for (size_t i = 0; i < block_size; ++i) {
      double s = mix[i] * g_master_gain;
      if (s > 32767.0) {
        s = 32767.0;
        ++clipped;
      } else if (s < -32767.0) {
        s = -32767.0;
        ++clipped;
      }
      output[i] = static_cast<int16_t>(s > 0.0 ? s + 0.5 : s - 0.5);
    }

    if (!device.Write(&output[0])) {
      fprintf(stderr, "\nerror: %s\n", device.last_error());
      device.Close();
      return 1;
    }
    position += block_size;

    const long step = static_cast<long>(
        static_cast<uint64_t>(position / samples_per_step) % g_steps_per_bar);
    if (step != displayed_step) {
      displayed_step = step;
      printf("\r  step %2ld/%2ld", step + 1, g_steps_per_bar);
      fflush(stdout);
    }
  }

  device.Drain();
  device.Close();

  printf("\r%*s\r", 20, "");
  printf("Stopped after %.2f s.\n",
         static_cast<double>(position) / kSampleRate);
  if (clipped) {
    printf("warning: %llu samples clipped, lower --master or the voice "
           "gains\n", static_cast<unsigned long long>(clipped));
  }
  return 0;
}
