// Blocking 16-bit mono playback through the Windows multimedia API (waveOut).

#ifndef AUDIO_WAVE_OUT_H_
#define AUDIO_WAVE_OUT_H_

#include <cstddef>
#include <cstdint>

namespace audio {

class WaveOut {
 public:
  WaveOut();
  ~WaveOut();

  // num_blocks buffers of block_size samples are queued to the device; the
  // product of the two sets the output latency.
  bool Open(uint32_t sample_rate, size_t block_size, size_t num_blocks);

  // Blocks until a device buffer becomes free, then queues one block of
  // block_size samples.
  bool Write(const int16_t* samples);

  // Waits for everything already queued to finish playing.
  void Drain();

  void Close();

  const char* last_error() const { return last_error_; }

 private:
  struct Impl;
  Impl* impl_;
  const char* last_error_;

  WaveOut(const WaveOut&);
  void operator=(const WaveOut&);
};

}  // namespace audio

#endif  // AUDIO_WAVE_OUT_H_
