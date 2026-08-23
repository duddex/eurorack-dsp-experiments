// Command line numbers station simulator built on the Mutable Instruments Peaks
// number station model (eurorack/peaks/number_station). Writes a 16-bit mono
// 48kHz WAV file.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "peaks/number_station/number_station.h"
#include "stmlib/utils/random.h"

namespace {

// The Peaks model hardcodes its filter and envelope timings for 48kHz.
const uint32_t kSampleRate = 48000;

// NumberStation::Process() renders four samples per iteration of its inner
// loop, so every chunk length handed to it must be a multiple of four.
const size_t kBlockAlignment = 4;

bool g_voice = true;
long g_groups = 8;
long g_digits_per_group = 5;
long g_repeat = 1;
double g_slot_ms = 900.0;
double g_gate_ms = 400.0;
double g_group_pause_ms = 1200.0;
double g_intro_ms = 2000.0;
double g_tail_ms = 1500.0;
double g_master_gain = 1.0;
bool g_normalize = true;
uint32_t g_seed = 1;
uint16_t g_parameters[4] = { 32768, 65535, 32768, 32768 };
std::string g_output = "numbers_station.wav";

void PrintUsage(const char* program) {
  printf(
      "Usage: %s [options]\n"
      "\n"
      "Renders a shortwave numbers station transmission with the Peaks number\n"
      "station model to a 16-bit mono WAV file at %u Hz.\n"
      "\n"
      "Options:\n"
      "  -o, --output FILE      Output file (default: %s)\n"
      "  -m, --mode MODE        'voice' for spoken digits, 'tone' for a\n"
      "                         tone-based transmission (default: voice)\n"
      "  -n, --groups N         Number of digit groups (default: 8)\n"
      "  -d, --digits N         Digits per group (default: 5)\n"
      "  -r, --repeat N         Times each group is repeated (default: 1)\n"
      "      --slot MS          Length of one digit slot (default: 900)\n"
      "      --gate MS          Gate length inside a slot (default: 400)\n"
      "      --pause MS         Silence between groups (default: 1200)\n"
      "      --intro MS         Carrier noise before the first group "
      "(default: 2000)\n"
      "      --tail MS          Carrier noise after the last group "
      "(default: 1500)\n"
      "      --tone N           Pitch, 0..65535 (default: 32768)\n"
      "      --transition N     Probability of a new digit per slot, 0..65535\n"
      "                         (default: 65535)\n"
      "      --noise N          Amount of static, 0..65535 (default: 32768)\n"
      "      --distortion N     Amount of distortion, 0..65535 "
      "(default: 32768)\n"
      "      --master GAIN      Gain applied to the render (default: 1.0)\n"
      "      --no-normalize     Do not peak-normalize the output\n"
      "      --seed N           Seed of the random generator (default: 1)\n"
      "  -h, --help             Show this message\n"
      "\n"
      "In voice mode the station reads digits 0..9 from the sample bank baked\n"
      "into the Peaks firmware. In tone mode it emits one of four pitches,\n"
      "the way some stations transmitted before recorded speech.\n"
      "\n"
      "The transmitted digits are printed as they are rendered.\n"
      "\n"
      "Example:\n"
      "  %s -n 10 -d 5 -r 2 --noise 45000 --transition 60000 -o spy.wav\n",
      program, kSampleRate, g_output.c_str(), program);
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

bool ParseParameter(const char* text, uint16_t* value) {
  long v = 0;
  if (!ParseLong(text, &v) || v < 0 || v > 65535) {
    return false;
  }
  *value = static_cast<uint16_t>(v);
  return true;
}

size_t MillisecondsToBlocks(double milliseconds) {
  const double samples = milliseconds * 1e-3 * kSampleRate;
  size_t n = static_cast<size_t>(samples + 0.5);
  n -= n % kBlockAlignment;
  return n;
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

void RenderSlot(
    peaks::NumberStation* station,
    size_t num_samples,
    size_t gate_samples,
    std::vector<int16_t>* pcm) {
  if (num_samples == 0) {
    return;
  }
  std::vector<peaks::GateFlags> gates(num_samples, peaks::GATE_FLAG_LOW);
  if (gate_samples > 0) {
    if (gate_samples > num_samples) {
      gate_samples = num_samples;
    }
    gates[0] = peaks::GATE_FLAG_RISING | peaks::GATE_FLAG_HIGH;
    for (size_t i = 1; i < gate_samples; ++i) {
      gates[i] = peaks::GATE_FLAG_HIGH;
    }
    if (gate_samples < num_samples) {
      gates[gate_samples] = peaks::GATE_FLAG_FALLING;
    }
  }
  std::vector<int16_t> chunk(num_samples, 0);
  station->Process(&gates[0], &chunk[0], num_samples);
  pcm->insert(pcm->end(), chunk.begin(), chunk.end());
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    const char* value = NULL;
    if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
      PrintUsage(argv[0]);
      return 0;
    }
    if (!strcmp(arg, "--no-normalize")) {
      g_normalize = false;
      continue;
    }

    // Every remaining option takes a value.
    if (i + 1 >= argc) {
      fprintf(stderr, "error: %s requires a value\n", arg);
      return 1;
    }
    value = argv[++i];

    if (!strcmp(arg, "-o") || !strcmp(arg, "--output")) {
      g_output = value;
    } else if (!strcmp(arg, "-m") || !strcmp(arg, "--mode")) {
      if (!strcmp(value, "voice")) {
        g_voice = true;
      } else if (!strcmp(value, "tone")) {
        g_voice = false;
      } else {
        fprintf(stderr, "error: mode must be 'voice' or 'tone'\n");
        return 1;
      }
    } else if (!strcmp(arg, "-n") || !strcmp(arg, "--groups")) {
      if (!ParseLong(value, &g_groups) || g_groups < 1 || g_groups > 1000) {
        fprintf(stderr, "error: groups must be between 1 and 1000\n");
        return 1;
      }
    } else if (!strcmp(arg, "-d") || !strcmp(arg, "--digits")) {
      if (!ParseLong(value, &g_digits_per_group) ||
          g_digits_per_group < 1 || g_digits_per_group > 100) {
        fprintf(stderr, "error: digits must be between 1 and 100\n");
        return 1;
      }
    } else if (!strcmp(arg, "-r") || !strcmp(arg, "--repeat")) {
      if (!ParseLong(value, &g_repeat) || g_repeat < 1 || g_repeat > 10) {
        fprintf(stderr, "error: repeat must be between 1 and 10\n");
        return 1;
      }
    } else if (!strcmp(arg, "--slot")) {
      if (!ParseDouble(value, &g_slot_ms) ||
          g_slot_ms < 50.0 || g_slot_ms > 10000.0) {
        fprintf(stderr, "error: slot must be between 50 and 10000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--gate")) {
      if (!ParseDouble(value, &g_gate_ms) ||
          g_gate_ms < 1.0 || g_gate_ms > 10000.0) {
        fprintf(stderr, "error: gate must be between 1 and 10000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--pause")) {
      if (!ParseDouble(value, &g_group_pause_ms) ||
          g_group_pause_ms < 0.0 || g_group_pause_ms > 30000.0) {
        fprintf(stderr, "error: pause must be between 0 and 30000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--intro")) {
      if (!ParseDouble(value, &g_intro_ms) ||
          g_intro_ms < 0.0 || g_intro_ms > 30000.0) {
        fprintf(stderr, "error: intro must be between 0 and 30000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--tail")) {
      if (!ParseDouble(value, &g_tail_ms) ||
          g_tail_ms < 0.0 || g_tail_ms > 30000.0) {
        fprintf(stderr, "error: tail must be between 0 and 30000 ms\n");
        return 1;
      }
    } else if (!strcmp(arg, "--tone")) {
      if (!ParseParameter(value, &g_parameters[0])) {
        fprintf(stderr, "error: tone must be between 0 and 65535\n");
        return 1;
      }
    } else if (!strcmp(arg, "--transition")) {
      if (!ParseParameter(value, &g_parameters[1])) {
        fprintf(stderr, "error: transition must be between 0 and 65535\n");
        return 1;
      }
    } else if (!strcmp(arg, "--noise")) {
      if (!ParseParameter(value, &g_parameters[2])) {
        fprintf(stderr, "error: noise must be between 0 and 65535\n");
        return 1;
      }
    } else if (!strcmp(arg, "--distortion")) {
      if (!ParseParameter(value, &g_parameters[3])) {
        fprintf(stderr, "error: distortion must be between 0 and 65535\n");
        return 1;
      }
    } else if (!strcmp(arg, "--master")) {
      if (!ParseDouble(value, &g_master_gain) ||
          g_master_gain <= 0.0 || g_master_gain > 8.0) {
        fprintf(stderr, "error: master gain must be in ]0, 8]\n");
        return 1;
      }
    } else if (!strcmp(arg, "--seed")) {
      long seed = 0;
      if (!ParseLong(value, &seed) || seed < 0) {
        fprintf(stderr, "error: seed must be a positive integer\n");
        return 1;
      }
      g_seed = static_cast<uint32_t>(seed);
    } else {
      fprintf(stderr, "error: unknown option '%s'\n", arg);
      fprintf(stderr, "Run '%s --help' for usage.\n", argv[0]);
      return 1;
    }
  }

  if (g_gate_ms > g_slot_ms) {
    fprintf(stderr, "error: gate (%.0f ms) cannot exceed slot (%.0f ms)\n",
            g_gate_ms, g_slot_ms);
    return 1;
  }

  stmlib::Random::Seed(g_seed);

  peaks::NumberStation station;
  // Init() leaves part of the state untouched, which is harmless on the module
  // where RAM starts zeroed but not on a host stack.
  memset(static_cast<void*>(&station), 0, sizeof(station));
  station.Init();
  station.set_voice(g_voice);
  station.Configure(g_parameters, peaks::CONTROL_MODE_FULL);

  const size_t slot_samples = MillisecondsToBlocks(g_slot_ms);
  const size_t gate_samples = MillisecondsToBlocks(g_gate_ms);
  const size_t pause_samples = MillisecondsToBlocks(g_group_pause_ms);
  const size_t intro_samples = MillisecondsToBlocks(g_intro_ms);
  const size_t tail_samples = MillisecondsToBlocks(g_tail_ms);

  std::vector<int16_t> pcm;
  RenderSlot(&station, intro_samples, 0, &pcm);

  printf("Transmission:\n");
  for (long group = 0; group < g_groups; ++group) {
    for (long pass = 0; pass < g_repeat; ++pass) {
      printf("  %3ld", group + 1);
      if (g_repeat > 1) {
        printf(".%ld", pass + 1);
      }
      printf(":");
      for (long digit = 0; digit < g_digits_per_group; ++digit) {
        RenderSlot(&station, slot_samples, gate_samples, &pcm);
        printf(" %u", static_cast<unsigned>(station.digit()));
      }
      printf("\n");
      RenderSlot(&station, pause_samples, 0, &pcm);
    }
  }
  RenderSlot(&station, tail_samples, 0, &pcm);

  double peak = 0.0;
  for (size_t i = 0; i < pcm.size(); ++i) {
    const double a = fabs(static_cast<double>(pcm[i]));
    if (a > peak) {
      peak = a;
    }
  }

  double scale = g_master_gain;
  if (g_normalize && peak > 0.0) {
    scale *= 32767.0 * 0.891 / peak;
  }

  size_t clipped = 0;
  for (size_t i = 0; i < pcm.size(); ++i) {
    double s = static_cast<double>(pcm[i]) * scale;
    if (s > 32767.0) {
      s = 32767.0;
      ++clipped;
    } else if (s < -32767.0) {
      s = -32767.0;
      ++clipped;
    }
    pcm[i] = static_cast<int16_t>(s > 0.0 ? s + 0.5 : s - 0.5);
  }

  if (!WriteWav(g_output.c_str(), pcm)) {
    return 1;
  }

  printf("\n%s mode, %ld group(s) of %ld digit(s), %.2f s -> %s\n",
         g_voice ? "voice" : "tone", g_groups, g_digits_per_group,
         static_cast<double>(pcm.size()) / kSampleRate, g_output.c_str());
  if (clipped) {
    printf("warning: %u samples clipped, lower --master\n",
           static_cast<unsigned>(clipped));
  }
  return 0;
}
