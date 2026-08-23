#include "audio/wave_out.h"

#include <windows.h>
#include <mmsystem.h>

#include <cstring>
#include <vector>

namespace audio {

namespace {

// Long enough to avoid busy waiting, short enough that a missed event
// notification cannot stall playback.
const DWORD kWaitTimeoutMs = 20;

}  // namespace

struct WaveOut::Impl {
  Impl() : device(NULL), event(NULL), next(0), block_size(0) { }

  HWAVEOUT device;
  HANDLE event;
  std::vector<WAVEHDR> headers;
  std::vector<std::vector<int16_t> > buffers;
  size_t next;
  size_t block_size;
};

WaveOut::WaveOut() : impl_(NULL), last_error_(NULL) { }

WaveOut::~WaveOut() {
  Close();
}

bool WaveOut::Open(uint32_t sample_rate, size_t block_size, size_t num_blocks) {
  Close();
  if (block_size == 0 || num_blocks < 2) {
    last_error_ = "invalid buffer configuration";
    return false;
  }

  Impl* p = new Impl;
  p->block_size = block_size;
  p->headers.resize(num_blocks);
  p->buffers.resize(num_blocks);
  for (size_t i = 0; i < num_blocks; ++i) {
    p->buffers[i].resize(block_size, 0);
    memset(&p->headers[i], 0, sizeof(WAVEHDR));
  }

  p->event = CreateEventA(NULL, FALSE, FALSE, NULL);
  if (!p->event) {
    delete p;
    last_error_ = "cannot create synchronization event";
    return false;
  }

  WAVEFORMATEX format;
  memset(&format, 0, sizeof(format));
  format.wFormatTag = WAVE_FORMAT_PCM;
  format.nChannels = 1;
  format.nSamplesPerSec = sample_rate;
  format.wBitsPerSample = 16;
  format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8;
  format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

  const MMRESULT result = waveOutOpen(
      &p->device,
      WAVE_MAPPER,
      &format,
      reinterpret_cast<DWORD_PTR>(p->event),
      0,
      CALLBACK_EVENT);
  if (result != MMSYSERR_NOERROR) {
    CloseHandle(p->event);
    delete p;
    last_error_ = result == MMSYSERR_NODRIVER
        ? "no audio output device"
        : (result == MMSYSERR_ALLOCATED
            ? "audio device is in use by another application"
            : "cannot open audio device");
    return false;
  }

  impl_ = p;
  last_error_ = NULL;
  return true;
}

bool WaveOut::Write(const int16_t* samples) {
  if (!impl_) {
    last_error_ = "device is not open";
    return false;
  }
  Impl* p = impl_;
  WAVEHDR* header = &p->headers[p->next];

  while (header->dwFlags & WHDR_INQUEUE) {
    WaitForSingleObject(p->event, kWaitTimeoutMs);
  }
  if (header->dwFlags & WHDR_PREPARED) {
    waveOutUnprepareHeader(p->device, header, sizeof(WAVEHDR));
  }

  std::vector<int16_t>& buffer = p->buffers[p->next];
  memcpy(&buffer[0], samples, p->block_size * sizeof(int16_t));

  memset(header, 0, sizeof(WAVEHDR));
  header->lpData = reinterpret_cast<LPSTR>(&buffer[0]);
  header->dwBufferLength =
      static_cast<DWORD>(p->block_size * sizeof(int16_t));

  if (waveOutPrepareHeader(p->device, header, sizeof(WAVEHDR)) !=
      MMSYSERR_NOERROR) {
    last_error_ = "cannot prepare audio buffer";
    return false;
  }
  if (waveOutWrite(p->device, header, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
    last_error_ = "cannot queue audio buffer";
    return false;
  }

  p->next = (p->next + 1) % p->headers.size();
  return true;
}

void WaveOut::Drain() {
  if (!impl_) {
    return;
  }
  Impl* p = impl_;
  for (size_t i = 0; i < p->headers.size(); ++i) {
    while (p->headers[i].dwFlags & WHDR_INQUEUE) {
      WaitForSingleObject(p->event, kWaitTimeoutMs);
    }
  }
}

void WaveOut::Close() {
  if (!impl_) {
    return;
  }
  Impl* p = impl_;
  waveOutReset(p->device);
  for (size_t i = 0; i < p->headers.size(); ++i) {
    if (p->headers[i].dwFlags & WHDR_PREPARED) {
      waveOutUnprepareHeader(p->device, &p->headers[i], sizeof(WAVEHDR));
    }
  }
  waveOutClose(p->device);
  CloseHandle(p->event);
  delete p;
  impl_ = NULL;
}

}  // namespace audio
