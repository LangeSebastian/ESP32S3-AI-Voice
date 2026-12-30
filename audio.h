#pragma once
#include <Arduino.h>

constexpr uint32_t AUDIO_SAMPLE_RATE = 24000;  // 16-bit mono

// Needs pmuBegin() first.
bool audioBegin();

// ---- Recording ----
// Takes nearly all free PSRAM, enough for about two minutes, until recordRelease().
void recordStart();
void recordRelease();
bool recordChunk();  // waits for 20 ms of sound; false when the buffer is full
bool recordFull();
void recordKeepLast(size_t count);  // drops older samples from time to time
// RECORD_MARGIN bytes before and after the samples are free for other use, so
// that an upload can be put together without copying the recording.
constexpr size_t RECORD_MARGIN = 2048;
int16_t *recordedSamples();
size_t recordedCount();

// ---- Playback ----
void playTone(int frequency, int milliseconds);

// Plays the 16-bit mono WAV file written to it, at any sample rate. Once shouldStop returns true it refuses
// further data, which ends the download that feeds it.
class SpeakerStream : public Stream {
public:
  explicit SpeakerStream(bool (*shouldStop)()) : shouldStop(shouldStop) {}
  size_t write(const uint8_t *data, size_t length) override;
  size_t write(uint8_t value) override { return write(&value, 1); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  bool wasStopped() const { return stopped; }

private:
  bool (*shouldStop)();
  bool stopped = false;
  uint8_t header[256];
  size_t headerBytes = 0;
  uint32_t step = 0;  // input samples per output sample * 65536; 0 while reading the header
  uint32_t phase = 0;
  int16_t previous = 0;
  bool haveLowByte = false;  // network packets may split a sample
  uint8_t lowByte = 0;

  bool readHeader(uint8_t value);
};
