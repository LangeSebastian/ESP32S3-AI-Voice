// Default settings. They are written to config.txt on the SD card if that file
// does not exist yet. After that, config.txt is what counts; a default is only
// used for settings that are missing or empty there. Do not enter addresses,
// passwords or API keys here: they belong in config.txt only.
#pragma once

// ---- WiFi (2.4 GHz) ----
#define WIFI_SSID ""
#define WIFI_PASSWORD ""

// ---- Language model (OpenAI-compatible, plain http) ----
#define LLM_URL ""
#define LLM_API_KEY ""
#define LLM_MODEL ""

// ---- Speech recognition and voices (OpenAI-compatible) ----
// An empty URL or key means: the same as for the language model.
#define WHISPER_URL ""
#define WHISPER_API_KEY ""
#define STT_MODEL "whisper-1"
#define PIPER_URL ""
#define PIPER_API_KEY ""
#define TTS_MODEL "tts-1"

// ---- Language: "en" or "de" ----
#define LANGUAGE "en"

// Also used when the server rejects the voice set in config.txt.
#define VOICE_FEMALE_EN "alloy"
#define VOICE_MALE_EN "onyx"
#define VOICE_FEMALE_DE "nova"
#define VOICE_MALE_DE "onyx"

#define PROMPT_EN                                                                 \
  "You are a friendly voice assistant. Always answer in English. Your answer is " \
  "read out loud, so use one to three short sentences of plain spoken text, "     \
  "without lists, Markdown or emoji."
#define PROMPT_DE                                                                 \
  "Du bist ein freundlicher Sprachassistent. Antworte immer auf Deutsch. Deine "  \
  "Antwort wird vorgelesen: Verwende ein bis drei kurze Sätze in gesprochener "   \
  "Sprache, ohne Listen, Markdown oder Emojis."

// ---- Power key ----
// 0: normal behaviour, holding the power key switches the device off.
// 1: the power key is ignored. Only needed for a board whose key is stuck: its
// power chip would otherwise switch it off after 6 seconds.
#define IGNORE_POWER_KEY 0

// ---- Sound ----
#define SPEAKER_VOLUME "85"   // 0 to 100
#define MICROPHONE_GAIN "37"  // dB, 0 to 37
