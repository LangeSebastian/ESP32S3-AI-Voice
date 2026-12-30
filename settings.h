#pragma once
#include <Arduino.h>

struct Settings {
  String wifiSsid, wifiPassword;
  String llmUrl, llmApiKey, llmModel;
  String whisperUrl, whisperApiKey, sttModel;
  String piperUrl, piperApiKey, ttsModel;
  String language;  // "en" or "de"
  String voiceFemaleEn, voiceMaleEn, voiceFemaleDe, voiceMaleDe;
  String prompt;
  String volume, microphoneGain;

  bool german() const { return language == "de"; }
  const String &voiceFemale() const { return german() ? voiceFemaleDe : voiceFemaleEn; }
  const String &voiceMale() const { return german() ? voiceMaleDe : voiceMaleEn; }
};

extern Settings settings;

// The default voice for the current language.
const char *defaultVoice(bool male);

// Reads /config.txt from the SD card. Creates it and /README.txt if they do not
// exist; existing files are never changed. Without a card the defaults apply.
void settingsLoad(bool cardMounted);
