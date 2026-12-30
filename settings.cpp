#include "settings.h"
#include "config.h"

#include <SD_MMC.h>

Settings settings;

namespace {

constexpr const char *CONFIG_PATH = "/config.txt";
constexpr const char *README_PATH = "/README.txt";

struct Entry {
  const char *comment;  // written above the setting, may be null
  const char *key;
  String Settings::*value;
  const char *fallback;
};

const Entry ENTRIES[] = {
  {"WiFi (2.4 GHz only). Upper and lower case matter", "wifi_ssid", &Settings::wifiSsid, WIFI_SSID},
  {nullptr, "wifi_password", &Settings::wifiPassword, WIFI_PASSWORD},
  {"LLM endpoint (OpenAI-compatible, http only). The URL includes the port and\n# usually ends with /v1",
   "llm_url", &Settings::llmUrl, LLM_URL},
  {nullptr, "llm_api_key", &Settings::llmApiKey, LLM_API_KEY},
  {nullptr, "llm_model", &Settings::llmModel, LLM_MODEL},
  {"Whisper speech to text endpoint. Empty URL or key = same as the LLM", "whisper_url", &Settings::whisperUrl,
   WHISPER_URL},
  {nullptr, "whisper_api_key", &Settings::whisperApiKey, WHISPER_API_KEY},
  {nullptr, "stt_model", &Settings::sttModel, STT_MODEL},
  {"Piper text to speech endpoint. Empty URL or key = same as the LLM", "piper_url", &Settings::piperUrl, PIPER_URL},
  {nullptr, "piper_api_key", &Settings::piperApiKey, PIPER_API_KEY},
  {nullptr, "tts_model", &Settings::ttsModel, TTS_MODEL},
  {"Language: en or de", "language", &Settings::language, LANGUAGE},
  {"Voices for f_ and m_ images in both languages. The server must know these names", "voice_female_en", &Settings::voiceFemaleEn, VOICE_FEMALE_EN},
  {nullptr, "voice_male_en", &Settings::voiceMaleEn, VOICE_MALE_EN},
  {nullptr, "voice_female_de", &Settings::voiceFemaleDe, VOICE_FEMALE_DE},
  {nullptr, "voice_male_de", &Settings::voiceMaleDe, VOICE_MALE_DE},
  {"Instructions for the LLM, on one line. Empty = built-in text", "prompt", &Settings::prompt, ""},
  {"Volume 0 to 100, microphone gain 0 to 37 (dB)", "volume", &Settings::volume, SPEAKER_VOLUME},
  {nullptr, "microphone_gain", &Settings::microphoneGain, MICROPHONE_GAIN},
};

const char README[] = R"(AI VOICE - voice assistant with images
======================================

The device shows an image from this card and answers spoken questions.
The image decides whether a female or a male voice answers.


FIRST START
-----------
Open config.txt on this card and enter at least:

  wifi_ssid, wifi_password   your WiFi network (2.4 GHz)
  llm_url                    address of your OpenAI-compatible server
  llm_api_key                its API key, if it needs one
  llm_model                  name of the language model

The server must also offer speech recognition and voices. If other servers do
that, enter them as whisper_url and piper_url with their API keys. Then restart
the device.


IMAGES
------
The start of the file name selects the voice:

  f_...   female voice, for example f_anna.jpg
  m_...   male voice, for example m_paul.png

- Put the images directly on the card or in the folder "img".
- Formats: .jpg, .png and uncompressed .bmp (24 or 32 bit).
- 400 x 400 pixels is ideal. Other sizes are cropped to a square. The display
  is round, so the corners of the square are not visible. Very large
  PNGs and progressive JPEGs do not fit into the memory and are skipped.
- Images without f_ or m_ are only shown if there are no f_ and m_ images.
- The order is alphabetical.
- The card must be formatted with FAT32 (not exFAT).


BUTTONS
-------
BOOT short  next image of the same group (f_ to f_, m_ to m_)
BOOT long   switch between f_ and m_, both image and voice
KEY short   ask a question: speak after the beep. The recording ends after a
            pause of 1.5 seconds or when KEY is pressed again. A second beep
            confirms the end. Two low tones instead mean that no speech was
            heard, so nothing is sent.
KEY long    switch continuous listening on or off. Three rising tones mean
            on, three falling tones mean off.

"Long" means holding the button for about one second. Any button interrupts an
answer. The voice changes at once, the image takes about 20 seconds.

Continuous listening answers everything that sounds like speech, including
conversations or a television in the room. The recordings are sent to the
server entered in config.txt.


SETTINGS
--------
All settings are in config.txt: WiFi, servers, language, voices, volume.
Restart the device after a change. If you delete config.txt, the device creates
a new one with default values at the next start. The same applies to this file.

Caution: anyone with this card can read the WiFi password and the API key.


TROUBLESHOOTING
---------------
High tone, low tone, "WiFi issue": there is no WiFi connection. The display
shows the reason. The device keeps trying and brings the image back once it is
connected.

Two low tones: something else went wrong or nothing was understood. Often the
server cannot be reached, or its address, key or model in config.txt is wrong.
The serial monitor (115200 baud) shows the exact reason.
)";

// Writes a temporary file first, so that switching off does not leave half a file.
void createFile(const char *path, void (*write)(Print &)) {
  if (SD_MMC.exists(path)) return;
  const String temporary = String(path) + ".tmp";
  File file = SD_MMC.open(temporary, FILE_WRITE);
  if (file) write(file);
  const bool ok = file && file.getWriteError() == 0;
  file.close();
  if (ok && SD_MMC.rename(temporary, path)) {
    Serial.printf("Created %s on the SD card\n", path);
  } else {
    Serial.printf("Cannot write %s to the SD card\n", path);
  }
}

void writeConfig(Print &out) {
  out.print("# Settings for AI Voice, see README.txt.\n"
            "# Restart the device after a change. Lines starting with # are comments.\n");
  for (const Entry &entry : ENTRIES) {
    if (entry.comment) out.printf("\n# %s\n", entry.comment);
    out.printf("%s = %s\n", entry.key, entry.fallback);
  }
}

void parseLine(String line) {
  if (line.startsWith("\xEF\xBB\xBF")) line.remove(0, 3);  // added by some editors
  line.trim();
  if (line.isEmpty() || line.startsWith("#")) return;
  const int equals = line.indexOf('=');
  String key = line.substring(0, max(equals, 0));
  String value = line.substring(equals + 1);
  key.trim();
  value.trim();
  for (const Entry &entry : ENTRIES) {
    if (key == entry.key) {
      settings.*entry.value = value;
      return;
    }
  }
  // Does not print the line, it could contain a password.
  Serial.printf("config.txt: ignoring unknown setting \"%s\"\n", key.c_str());
}

// Accepts addresses without http:// or with a slash at the end.
void cleanUrl(String &url) {
  if (url.isEmpty()) return;
  if (url.indexOf("://") < 0) url = "http://" + url;
  while (url.endsWith("/")) url.remove(url.length() - 1);
}

}  // namespace

const char *defaultVoice(bool male) {
  if (settings.german()) return male ? VOICE_MALE_DE : VOICE_FEMALE_DE;
  return male ? VOICE_MALE_EN : VOICE_FEMALE_EN;
}

void settingsLoad(bool cardMounted) {
  if (cardMounted) {
    createFile(CONFIG_PATH, writeConfig);
    createFile(README_PATH, [](Print &out) { out.print(README); });
    File file = SD_MMC.open(CONFIG_PATH);
    while (file && file.available()) parseLine(file.readStringUntil('\n'));
  }

  for (const Entry &entry : ENTRIES) {
    String &value = settings.*entry.value;
    if (value.isEmpty()) value = entry.fallback;
  }
  settings.language.toLowerCase();
  if (settings.language != "en" && settings.language != "de") {
    Serial.printf("config.txt: language must be en or de, using %s\n", LANGUAGE);
    settings.language = LANGUAGE;
  }
  for (String *url : {&settings.llmUrl, &settings.whisperUrl, &settings.piperUrl}) cleanUrl(*url);
  if (settings.llmUrl.isEmpty()) Serial.println("config.txt: llm_url is empty");
  if (settings.llmModel.isEmpty()) Serial.println("config.txt: llm_model is empty");
  if (settings.whisperUrl.isEmpty()) settings.whisperUrl = settings.llmUrl;
  if (settings.whisperApiKey.isEmpty()) settings.whisperApiKey = settings.llmApiKey;
  if (settings.piperUrl.isEmpty()) settings.piperUrl = settings.llmUrl;
  if (settings.piperApiKey.isEmpty()) settings.piperApiKey = settings.llmApiKey;
  if (settings.prompt.isEmpty()) settings.prompt = settings.german() ? PROMPT_DE : PROMPT_EN;
  Serial.printf("Settings: WiFi \"%s\", model %s, language %s\n", settings.wifiSsid.c_str(),
                settings.llmModel.c_str(), settings.language.c_str());
  Serial.printf("LLM: %s\nWhisper: %s\nPiper: %s\n", settings.llmUrl.c_str(), settings.whisperUrl.c_str(),
                settings.piperUrl.c_str());
}
