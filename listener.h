#pragma once
#include <Arduino.h>

enum class Heard {
  Speech,             // someone spoke and paused; see recordedSamples()
  Interrupted,        // interrupted before anyone spoke
  InterruptedSpeech,  // interrupted while someone was speaking
  Failed,
};

// Records until someone has spoken and then paused. Speech is what is clearly
// louder than the background noise, which is measured all the time.
// There is no time limit, apart from the memory: about two minutes of speech.
Heard listenForSpeech(bool (*interrupted)());
