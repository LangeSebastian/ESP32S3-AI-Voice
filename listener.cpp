#include "listener.h"
#include "audio.h"

#include <algorithm>
#include <math.h>

namespace {

constexpr int CHUNK_MS = 20;  // what recordChunk() records
constexpr size_t SAMPLES_PER_CHUNK = AUDIO_SAMPLE_RATE * CHUNK_MS / 1000;

constexpr float MIN_LEVEL = 100;  // quieter sounds are never speech
constexpr float START_FACTOR = 3.5f;
constexpr float END_FACTOR = 2.0f;
constexpr int START_CHUNKS = 6;                           // 120 ms, longer than a click
constexpr int PAUSE_CHUNKS = 1500 / CHUNK_MS;             // a pause this long ends the recording
constexpr int ADAPT_CHUNKS = 5000 / CHUNK_MS;             // see below
constexpr int SKIPPED_CHUNKS = 200 / CHUNK_MS;            // the speaker may still be fading out
constexpr size_t PREROLL = AUDIO_SAMPLE_RATE * 6 / 10;    // kept from before the speech was noticed

float noise = 40;  // background level, remembered between recordings

float lastChunkLevel() {
  const int16_t *chunk = recordedSamples() + recordedCount() - SAMPLES_PER_CHUNK;
  float sum = 0;
  for (size_t i = 0; i < SAMPLES_PER_CHUNK; ++i) sum += float(chunk[i]) * chunk[i];
  return sqrtf(sum / SAMPLES_PER_CHUNK);
}

}  // namespace

Heard listenForSpeech(bool (*interrupted)()) {
  recordStart();
  for (int i = 0; i < SKIPPED_CHUNKS; ++i) {
    if (!recordChunk()) return Heard::Failed;
  }
  recordStart();

  bool speaking = false;
  int loud = 0, quiet = 0, spoken = 0;
  float quietest = INFINITY;
  for (;;) {
    if (interrupted()) return speaking ? Heard::InterruptedSpeech : Heard::Interrupted;
    if (!recordChunk()) return speaking && recordFull() ? Heard::Speech : Heard::Failed;

    const float level = lastChunkLevel();
    if (!speaking) {
      if (level > std::max(MIN_LEVEL, noise * START_FACTOR)) {
        if (++loud == START_CHUNKS) speaking = true;
      } else {
        loud = std::max(0, loud - 1);
        noise += (level - noise) * (level < noise ? 0.2f : 0.02f);
      }
      if (!speaking) recordKeepLast(PREROLL);
    } else {
      // Speech has short gaps. If it was never quiet for 5 seconds, the background
      // got louder, for example a fan, and would hide the end of the speech.
      quietest = std::min(quietest, level);
      if (++spoken % ADAPT_CHUNKS == 0) {
        noise = std::max(noise, quietest);
        quietest = INFINITY;
      }
      quiet = level > std::max(MIN_LEVEL * 0.7f, noise * END_FACTOR) ? 0 : quiet + 1;
      if (quiet >= PAUSE_CHUNKS) return Heard::Speech;
    }
  }
}
