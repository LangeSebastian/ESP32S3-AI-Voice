// Microphone (ES7210) and speaker (ES8311), using the codec drivers from
// Waveshare's Arduino example 03_Audio_Test in src/.

#include "audio.h"
#include "pmu.h"
#include "settings.h"

#include <math.h>
#include "src/codec_board/codec_init.h"
#include "src/esp_codec_dev/include/esp_codec_dev.h"

namespace {

constexpr size_t RESERVED_PSRAM = 512 * 1024;  // left for network and answers
constexpr size_t CHUNK_FRAMES = AUDIO_SAMPLE_RATE / 50;

esp_codec_dev_handle_t speaker = nullptr;
esp_codec_dev_handle_t microphone = nullptr;
uint8_t *recordBuffer = nullptr;
int16_t *samples = nullptr;  // inside recordBuffer
size_t maxSamples = 0;
size_t sampleCount = 0;

bool playFrames(int16_t *stereo, size_t frames) {
  return esp_codec_dev_write(speaker, stereo, frames * 2 * sizeof(int16_t)) == ESP_CODEC_DEV_OK;
}

}  // namespace

bool audioBegin() {
  // The codecs are supplied by ALDO1: 3.3 V, then its enable bit.
  if (!pmuUpdate(0x92, 0x1F, (3300 - 500) / 100) || !pmuUpdate(0x90, 0x01, 0x01)) return false;
  delay(20);

  codec_init_cfg_t config = {};
  config.in_mode = CODEC_I2S_MODE_STD;
  config.out_mode = CODEC_I2S_MODE_STD;
  if (init_codec(&config) != 0) return false;
  speaker = get_playback_handle();
  microphone = get_record_handle();
  if (!speaker || !microphone) return false;

  esp_codec_dev_sample_info_t format = {};
  format.sample_rate = AUDIO_SAMPLE_RATE;
  format.channel = 2;
  format.bits_per_sample = 16;
  return esp_codec_dev_open(speaker, &format) == ESP_CODEC_DEV_OK &&
         esp_codec_dev_open(microphone, &format) == ESP_CODEC_DEV_OK &&
         esp_codec_dev_set_in_gain(microphone, constrain(settings.microphoneGain.toInt(), 0, 37)) == ESP_CODEC_DEV_OK &&
         esp_codec_dev_set_out_vol(speaker, constrain(settings.volume.toInt(), 0, 100)) == ESP_CODEC_DEV_OK;
}

void recordStart() {
  sampleCount = 0;
  if (recordBuffer) return;
  const size_t available = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
  if (available < 2 * RESERVED_PSRAM) return;  // recordChunk() will fail
  const size_t bytes = available - RESERVED_PSRAM;
  recordBuffer = static_cast<uint8_t *>(ps_malloc(bytes));
  if (!recordBuffer) return;
  samples = reinterpret_cast<int16_t *>(recordBuffer + RECORD_MARGIN);
  maxSamples = (bytes - 2 * RECORD_MARGIN) / sizeof(int16_t);
}

void recordRelease() {
  free(recordBuffer);
  recordBuffer = nullptr;
  samples = nullptr;
  maxSamples = sampleCount = 0;
}

bool recordChunk() {
  if (recordFull()) return false;
  int16_t stereo[CHUNK_FRAMES * 2];
  if (esp_codec_dev_read(microphone, stereo, sizeof(stereo)) != ESP_CODEC_DEV_OK) return false;
  // The microphone is on the left channel, the right one is silent.
  for (size_t i = 0; i < CHUNK_FRAMES; ++i) samples[sampleCount++] = stereo[i * 2];
  return true;
}

bool recordFull() { return sampleCount + CHUNK_FRAMES > maxSamples; }

void recordKeepLast(size_t count) {
  if (sampleCount < count * 2) return;  // moving the samples each time would be slow
  memmove(samples, samples + sampleCount - count, count * sizeof(int16_t));
  sampleCount = count;
}

int16_t *recordedSamples() { return samples; }

size_t recordedCount() { return sampleCount; }

void playTone(int frequency, int milliseconds) {
  const size_t total = AUDIO_SAMPLE_RATE / 1000 * milliseconds;
  int16_t stereo[CHUNK_FRAMES * 2];
  for (size_t done = 0; done < total;) {
    const size_t frames = min(CHUNK_FRAMES, total - done);
    for (size_t i = 0; i < frames; ++i, ++done) {
      const float fade = sinf(PI * done / total);  // avoids clicks
      stereo[i * 2] = stereo[i * 2 + 1] = 8000 * fade * sinf(2 * PI * frequency * done / AUDIO_SAMPLE_RATE);
    }
    if (!playFrames(stereo, frames)) return;
  }
}

// Collects the WAV header up to the start of the samples. False if it is invalid.
bool SpeakerStream::readHeader(uint8_t value) {
  if (headerBytes == sizeof(header)) return false;
  header[headerBytes++] = value;
  // The samples start after "data" and a 4-byte length, which streaming servers
  // do not know yet and which is therefore ignored.
  if (headerBytes < 44 || memcmp(header + headerBytes - 8, "data", 4) != 0) return true;
  uint32_t rate;
  memcpy(&rate, header + 24, sizeof(rate));
  const bool mono16 = memcmp(header, "RIFF", 4) == 0 && header[22] == 1 && header[34] == 16;
  if (!mono16 || rate < 8000 || rate > 48000) return false;
  step = (uint64_t(rate) << 16) / AUDIO_SAMPLE_RATE;
  return true;
}

size_t SpeakerStream::write(const uint8_t *data, size_t length) {
  int16_t stereo[CHUNK_FRAMES * 2];
  size_t frames = 0;
  for (size_t used = 0; used < length; ++used) {
    const uint8_t value = data[used];
    if (step == 0) {
      if (!readHeader(value)) {
        Serial.println("The speech server did not send a 16-bit mono WAV file");
        return 0;
      }
      continue;
    }
    haveLowByte = !haveLowByte;
    if (haveLowByte) {
      lowByte = value;
      continue;
    }

    // Linear interpolation from the previous to this sample.
    const int16_t sample = int16_t(lowByte | value << 8);
    for (; phase < 65536; phase += step) {
      stereo[frames * 2] = stereo[frames * 2 + 1] = previous + int64_t(sample - previous) * phase / 65536;
      if (++frames == CHUNK_FRAMES) {
        stopped = stopped || shouldStop();
        if (stopped || !playFrames(stereo, frames)) return 0;
        frames = 0;
      }
    }
    phase -= 65536;
    previous = sample;
  }
  stopped = stopped || shouldStop();
  if (stopped || (frames && !playFrames(stereo, frames))) return 0;
  return length;
}
