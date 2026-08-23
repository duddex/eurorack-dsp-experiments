// Interactive terminal drum sequencer: edit a step grid while it plays through
// the Windows multimedia API, using the Peaks drum models.

#include <conio.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "audio/wave_out.h"
#include "drums/drum_kit.h"
#include "stmlib/utils/random.h"

namespace {

// The Peaks drum models hardcode their envelope timings for 48kHz.
const uint32_t kSampleRate = 48000;
const size_t kNumBlocks = 3;

const size_t kLineWidth = 72;
const SHORT kNumLines = 13;
const SHORT kRulerY = 2;
const SHORT kGridY = 3;
const SHORT kStatusY = 8;
const SHORT kHelpY = 10;
const SHORT kGridX = 8;
const SHORT kCellWidth = 2;

const WORD kAttrCursor =
    BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE;
const WORD kAttrPlayhead = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
const WORD kAttrDim = FOREGROUND_INTENSITY;

double g_bpm = 120.0;
long g_steps = 16;
double g_gate_length = 0.5;
double g_master_gain = 0.5;
double g_latency_ms = 45.0;
uint32_t g_seed = 1;
std::string g_initial_pattern[drums::VOICE_COUNT];

std::string g_pattern[drums::VOICE_COUNT];
bool g_muted[drums::VOICE_COUNT] = { false, false, false, false };
double g_gain[drums::VOICE_COUNT];

long g_cursor_voice = 0;
long g_cursor_step = 0;
long g_playing_step = 0;
bool g_playing = true;
volatile bool g_running = true;

HANDLE g_console = NULL;
WORD g_default_attr = 0;
SHORT g_origin_y = 0;
bool g_cursor_was_visible = true;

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
      "An interactive step sequencer for the Peaks drum models. The grid plays\n"
      "through the default audio device at %u Hz while you edit it.\n"
      "\n"
      "Options:\n"
      "  -t, --tempo BPM        Initial tempo (default: 120)\n"
      "  -s, --steps N          Steps in the grid, 1..32 (default: 16)\n"
      "  -g, --gate FRACTION    Gate length as a fraction of a step "
      "(default: 0.5)\n"
      "      --master GAIN      Output gain (default: 0.5)\n"
      "      --latency MS       Output latency (default: 45)\n"
      "      --seed N           Seed of the noise generator (default: 1)\n"
      "      --VOICE PATTERN    Initial pattern for bd, sd, hh or fm\n"
      "  -h, --help             Show this message\n"
      "\n"
      "Keys:\n"
      "  arrows        move the cursor\n"
      "  space         toggle the step under the cursor\n"
      "  a / g         set an accent / ghost hit\n"
      "  1..9          set an explicit velocity\n"
      "  c / C         clear the current row / the whole grid\n"
      "  m             mute or unmute the current voice\n"
      "  p             pause or resume the transport\n"
      "  - / +         tempo down / up by 1 BPM\n"
      "  [ / ]         tempo down / up by 5 BPM\n"
      "  q or Esc      quit\n"
      "\n"
      "On exit the grid is printed as a drumloop command line, so a pattern\n"
      "worked out here can be rendered to a WAV file.\n",
      program, kSampleRate);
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

const char* NextArgument(int argc, char** argv, int* i, const char* option) {
  if (*i + 1 >= argc) {
    fprintf(stderr, "error: %s requires a value\n", option);
    exit(1);
  }
  return argv[++(*i)];
}

// Repeats source until it is exactly g_steps long.
std::string FitPattern(const std::string& source) {
  std::string result;
  if (source.empty()) {
    result.assign(static_cast<size_t>(g_steps), '.');
    return result;
  }
  for (long i = 0; i < g_steps; ++i) {
    result += source[static_cast<size_t>(i) % source.size()];
  }
  return result;
}

void DrawLine(SHORT y, const std::string& text) {
  std::string padded = text;
  padded.resize(kLineWidth, ' ');
  COORD at;
  at.X = 0;
  at.Y = static_cast<SHORT>(g_origin_y + y);
  DWORD written = 0;
  std::vector<WORD> attributes(kLineWidth, g_default_attr);
  WriteConsoleOutputCharacterA(
      g_console, padded.c_str(), static_cast<DWORD>(kLineWidth), at, &written);
  WriteConsoleOutputAttribute(
      g_console, &attributes[0], static_cast<DWORD>(kLineWidth), at, &written);
}

void SetAttributeAt(SHORT x, SHORT y, WORD attribute) {
  COORD at;
  at.X = x;
  at.Y = static_cast<SHORT>(g_origin_y + y);
  DWORD written = 0;
  WriteConsoleOutputAttribute(g_console, &attribute, 1, at, &written);
}

void Redraw() {
  char line[160];

  snprintf(line, sizeof(line), "  drumseq  %.1f BPM  %ld steps  %s",
           g_bpm, g_steps, g_playing ? "playing" : "paused");
  DrawLine(0, line);
  DrawLine(1, "");

  std::string ruler(kGridX, ' ');
  for (long step = 0; step < g_steps; ++step) {
    if (step % 4 == 0) {
      ruler += static_cast<char>('1' + (step / 4) % 9);
    } else {
      ruler += '.';
    }
    ruler += ' ';
  }
  DrawLine(kRulerY, ruler);

  for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
    std::string row;
    row += (static_cast<long>(v) == g_cursor_voice) ? '>' : ' ';
    row += ' ';
    row += drums::kVoices[v].short_name;
    row += ' ';
    row += g_muted[v] ? 'M' : ' ';
    row.resize(kGridX, ' ');
    for (long step = 0; step < g_steps; ++step) {
      row += g_pattern[v][static_cast<size_t>(step)];
      row += ' ';
    }
    DrawLine(static_cast<SHORT>(kGridY + v), row);
  }

  snprintf(line, sizeof(line), "  master %.2f   latency %.0f ms", g_master_gain,
           g_latency_ms);
  DrawLine(kStatusY, line);
  DrawLine(kHelpY,
           "  [space] toggle  [a] accent  [g] ghost  [1-9] velocity  "
           "[c/C] clear");
  DrawLine(static_cast<SHORT>(kHelpY + 1),
           "  [arrows] move  [m] mute  [p] pause  [-/+] [[/]] tempo  "
           "[q] quit");

  for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
    const SHORT y = static_cast<SHORT>(kGridY + v);
    if (g_muted[v]) {
      for (long step = 0; step < g_steps; ++step) {
        SetAttributeAt(static_cast<SHORT>(kGridX + step * kCellWidth), y,
                       kAttrDim);
      }
    }
    if (g_playing) {
      SetAttributeAt(
          static_cast<SHORT>(kGridX + g_playing_step * kCellWidth), y,
          kAttrPlayhead);
    }
  }
  SetAttributeAt(
      static_cast<SHORT>(kGridX + g_cursor_step * kCellWidth),
      static_cast<SHORT>(kGridY + g_cursor_voice),
      kAttrCursor);
}

bool BeginScreen() {
  g_console = GetStdHandle(STD_OUTPUT_HANDLE);
  if (g_console == INVALID_HANDLE_VALUE || g_console == NULL) {
    return false;
  }
  CONSOLE_SCREEN_BUFFER_INFO info;
  if (!GetConsoleScreenBufferInfo(g_console, &info)) {
    return false;
  }
  g_default_attr = info.wAttributes;

  // Scroll enough room into view, then anchor the display above the cursor.
  for (SHORT i = 0; i < kNumLines; ++i) {
    printf("\n");
  }
  fflush(stdout);
  if (!GetConsoleScreenBufferInfo(g_console, &info)) {
    return false;
  }
  g_origin_y = static_cast<SHORT>(info.dwCursorPosition.Y - kNumLines);

  CONSOLE_CURSOR_INFO cursor;
  if (GetConsoleCursorInfo(g_console, &cursor)) {
    g_cursor_was_visible = cursor.bVisible != FALSE;
    cursor.bVisible = FALSE;
    SetConsoleCursorInfo(g_console, &cursor);
  }
  return true;
}

void EndScreen() {
  CONSOLE_CURSOR_INFO cursor;
  if (GetConsoleCursorInfo(g_console, &cursor)) {
    cursor.bVisible = g_cursor_was_visible ? TRUE : FALSE;
    SetConsoleCursorInfo(g_console, &cursor);
  }
  COORD at;
  at.X = 0;
  at.Y = static_cast<SHORT>(g_origin_y + kNumLines);
  SetConsoleCursorPosition(g_console, at);
}

void SetCell(char value) {
  g_pattern[g_cursor_voice][static_cast<size_t>(g_cursor_step)] = value;
}

char Cell() {
  return g_pattern[g_cursor_voice][static_cast<size_t>(g_cursor_step)];
}

// Returns false when the key ends the session.
bool HandleKey(int key) {
  switch (key) {
    case 'q': case 'Q': case 27:
      return false;
    case ' ':
      SetCell(drums::VelocityFromChar(Cell()) > 0.0 ? '.' : 'x');
      break;
    case 'a': case 'A':
      SetCell('X');
      break;
    case 'g': case 'G':
      SetCell('o');
      break;
    case 'x':
      SetCell('x');
      break;
    case '.': case 8: case 127:
      SetCell('.');
      break;
    case 'c':
      g_pattern[g_cursor_voice].assign(static_cast<size_t>(g_steps), '.');
      break;
    case 'C':
      for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
        g_pattern[v].assign(static_cast<size_t>(g_steps), '.');
      }
      break;
    case 'm': case 'M':
      g_muted[g_cursor_voice] = !g_muted[g_cursor_voice];
      break;
    case 'p': case 'P':
      g_playing = !g_playing;
      break;
    case '-': case '_':
      g_bpm = g_bpm > 21.0 ? g_bpm - 1.0 : 20.0;
      break;
    case '+': case '=':
      g_bpm = g_bpm < 399.0 ? g_bpm + 1.0 : 400.0;
      break;
    case '[':
      g_bpm = g_bpm > 25.0 ? g_bpm - 5.0 : 20.0;
      break;
    case ']':
      g_bpm = g_bpm < 395.0 ? g_bpm + 5.0 : 400.0;
      break;
    default:
      if (key >= '1' && key <= '9') {
        SetCell(static_cast<char>(key));
      }
      break;
  }
  return true;
}

void HandleArrow(int code) {
  switch (code) {
    case 72:  // Up.
      g_cursor_voice = (g_cursor_voice + drums::VOICE_COUNT - 1) %
          drums::VOICE_COUNT;
      break;
    case 80:  // Down.
      g_cursor_voice = (g_cursor_voice + 1) % drums::VOICE_COUNT;
      break;
    case 75:  // Left.
      g_cursor_step = (g_cursor_step + g_steps - 1) % g_steps;
      break;
    case 77:  // Right.
      g_cursor_step = (g_cursor_step + 1) % g_steps;
      break;
    default:
      break;
  }
}

void PrintCommandLine() {
  printf("\nEquivalent drumloop command:\n\n  .\\drumloop.exe -t %.0f -s %ld",
         g_bpm, g_steps);
  for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
    if (g_muted[v]) {
      continue;
    }
    bool empty = true;
    for (size_t i = 0; i < g_pattern[v].size(); ++i) {
      if (drums::VelocityFromChar(g_pattern[v][i]) > 0.0) {
        empty = false;
        break;
      }
    }
    if (!empty) {
      printf(" --%s \"%s\"", drums::kVoices[v].option, g_pattern[v].c_str());
    }
  }
  printf("\n\n");
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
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
      if (!ParseLong(value, &g_steps) || g_steps < 1 || g_steps > 32) {
        fprintf(stderr, "error: steps must be between 1 and 32\n");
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
    } else if (!strcmp(arg, "--seed")) {
      const char* value = NextArgument(argc, argv, &i, arg);
      long seed = 0;
      if (!ParseLong(value, &seed) || seed < 0) {
        fprintf(stderr, "error: seed must be a positive integer\n");
        return 1;
      }
      g_seed = static_cast<uint32_t>(seed);
    } else {
      bool matched = false;
      for (size_t v = 0; v < drums::VOICE_COUNT && !matched; ++v) {
        char option[16];
        snprintf(option, sizeof(option), "--%s", drums::kVoices[v].option);
        if (!strcmp(arg, option)) {
          g_initial_pattern[v] = NextArgument(argc, argv, &i, option);
          matched = true;
        }
      }
      if (!matched) {
        fprintf(stderr, "error: unknown option '%s'\n", arg);
        fprintf(stderr, "Run '%s --help' for usage.\n", argv[0]);
        return 1;
      }
    }
  }

  for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
    const std::string& source = g_initial_pattern[v].empty()
        ? std::string(drums::kVoices[v].default_pattern)
        : g_initial_pattern[v];
    for (size_t i = 0; i < source.size(); ++i) {
      if (drums::VelocityFromChar(source[i]) < 0.0) {
        fprintf(stderr, "error: invalid character '%c' in %s pattern\n",
                source[i], drums::kVoices[v].name);
        return 1;
      }
    }
    g_pattern[v] = FitPattern(source);
    g_gain[v] = drums::kVoices[v].default_gain;
  }

  stmlib::Random::Seed(g_seed);

  drums::DrumKit kit;
  kit.Init();
  drums::GateState gate_state[drums::VOICE_COUNT];

  const size_t block_size =
      static_cast<size_t>(g_latency_ms * 1e-3 * kSampleRate / kNumBlocks + 0.5);

  audio::WaveOut device;
  if (!device.Open(kSampleRate, block_size, kNumBlocks)) {
    fprintf(stderr, "error: %s\n", device.last_error());
    return 1;
  }
  SetConsoleCtrlHandler(ConsoleHandler, TRUE);

  if (!BeginScreen()) {
    fprintf(stderr, "error: cannot access the console\n");
    return 1;
  }

  std::vector<peaks::GateFlags> gates(block_size, peaks::GATE_FLAG_LOW);
  std::vector<double> velocity(block_size, 0.0);
  std::vector<int16_t> voice_out(block_size, 0);
  std::vector<double> mix(block_size, 0.0);
  std::vector<int16_t> output(block_size, 0);
  std::vector<uint64_t> step_index(block_size, 0);
  std::vector<unsigned char> step_starts(block_size, 0);

  uint64_t transport = 0;
  uint64_t clipped = 0;
  uint64_t previous_step = ~static_cast<uint64_t>(0);
  bool dirty = true;

  while (g_running) {
    while (_kbhit()) {
      int key = _getch();
      if (key == 0 || key == 224) {
        HandleArrow(_getch());
      } else if (!HandleKey(key)) {
        g_running = false;
      }
      dirty = true;
    }
    if (!g_running) {
      break;
    }

    const double samples_per_step =
        60.0 / g_bpm * 4.0 / static_cast<double>(g_steps) * kSampleRate;
    const size_t gate_samples =
        static_cast<size_t>(samples_per_step * g_gate_length + 0.5) + 1;

    for (size_t i = 0; i < block_size; ++i) {
      if (g_playing) {
        const uint64_t step = static_cast<uint64_t>(
            static_cast<double>(transport) / samples_per_step);
        step_index[i] = step;
        step_starts[i] = step != previous_step ? 1 : 0;
        previous_step = step;
        ++transport;
      } else {
        step_index[i] = previous_step;
        step_starts[i] = 0;
      }
      mix[i] = 0.0;
    }

    for (size_t v = 0; v < drums::VOICE_COUNT; ++v) {
      if (g_muted[v] || g_gain[v] <= 0.0) {
        continue;
      }
      for (size_t i = 0; i < block_size; ++i) {
        bool trigger = false;
        double level = 0.0;
        if (step_starts[i]) {
          level = drums::VelocityFromChar(
              g_pattern[v][step_index[i] % static_cast<size_t>(g_steps)]);
          trigger = level > 0.0;
        }
        gates[i] = gate_state[v].Next(trigger, level, gate_samples);
        velocity[i] = gate_state[v].velocity;
      }
      kit.Process(static_cast<drums::VoiceId>(v), &gates[0], &voice_out[0],
                  block_size);
      for (size_t i = 0; i < block_size; ++i) {
        mix[i] += static_cast<double>(voice_out[i]) * velocity[i] * g_gain[v];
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

    const long step = g_playing
        ? static_cast<long>(previous_step % static_cast<uint64_t>(g_steps))
        : g_playing_step;
    if (step != g_playing_step) {
      g_playing_step = step;
      dirty = true;
    }
    if (dirty) {
      Redraw();
      dirty = false;
    }

    if (!device.Write(&output[0])) {
      EndScreen();
      fprintf(stderr, "error: %s\n", device.last_error());
      device.Close();
      return 1;
    }
  }

  device.Drain();
  device.Close();
  EndScreen();

  PrintCommandLine();
  if (clipped) {
    printf("warning: %llu samples clipped, lower --master\n",
           static_cast<unsigned long long>(clipped));
  }
  return 0;
}
