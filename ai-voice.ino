// Voice assistant for the Waveshare ESP32-S3-ePaper-1.69-ER2.
//
// Shows images from the Micro SD card and answers spoken questions, with a
// female voice for images named f_... and a male voice for m_...
//
//                                                         serial monitor
//   BOOT short  next image of the same group              n
//   BOOT long   switch between f_ and m_                  g
//   KEY short   ask a question; again: stop recording     k
//   KEY long    switch continuous listening on or off     l
//                                                         ?typed question
//
// The settings are in config.txt on the SD card, their defaults in config.h.

#include <WiFi.h>
#include "agent.h"
#include "audio.h"
#include "buttons.h"
#include "config.h"
#include "epd.h"
#include "image.h"
#include "listener.h"
#include "message.h"
#include "pmu.h"
#include "settings.h"
#include "storage.h"
#include "wifi_issue_wav.h"
#include "wlan.h"

// Crop fills the whole panel; Contain shows the whole image with white borders.
constexpr FitMode FIT_MODE = FitMode::Crop;

SET_LOOP_TASK_STACK_SIZE(16 * 1024);  // the PNG decoder needs more than the default 8 KB

static Group group = OTHER;
static int position[GROUP_COUNT] = {};  // selected image of each group
static bool audioReady = false;
static bool continuous = false;

// ---- Display task: a refresh takes 20 s, talking continues meanwhile ----

// All frames are in PSRAM, because WiFi needs the internal memory.
static uint8_t *imageFrame;    // the selected image
static uint8_t *messageFrame;  // hides the image while messageShown is set
static uint8_t *panelFrame;    // what the display task sends to the panel
static bool messageShown = false;
// Guards the first two frames and messageShown, which only the main task changes.
static SemaphoreHandle_t frameLock;
static TaskHandle_t displayTask;

static void runDisplay(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    delay(300);  // something newer may follow at once, such as a WiFi message
    ulTaskNotifyTake(pdTRUE, 0);
    xSemaphoreTake(frameLock, portMAX_DELAY);
    memcpy(panelFrame, messageShown ? messageFrame : imageFrame, EPD_FRAME_BYTES);
    xSemaphoreGive(frameLock);
    Serial.println(epdShow(panelFrame) ? "Display updated" : "Display refresh failed");
  }
}

static void display(const Image &image) {
  xSemaphoreTake(frameLock, portMAX_DELAY);
  const bool rendered = renderImage(image, FIT_MODE, imageFrame);
  if (rendered) messageShown = false;
  xSemaphoreGive(frameLock);
  if (rendered) {
    xTaskNotifyGive(displayTask);
  } else {
    Serial.println("Out of memory while rendering");
  }
}

static void displayMessage(const char *title, const String &text) {
  xSemaphoreTake(frameLock, portMAX_DELAY);
  renderMessage(title, text, messageFrame);
  messageShown = true;
  xSemaphoreGive(frameLock);
  xTaskNotifyGive(displayTask);
}

static void removeMessage() {
  if (!messageShown) return;
  xSemaphoreTake(frameLock, portMAX_DELAY);
  messageShown = false;
  xSemaphoreGive(frameLock);
  xTaskNotifyGive(displayTask);
}

// ---- Images ----

static void errorTone() {
  if (!audioReady) return;
  playTone(520, 150);  // the small speaker hardly plays anything lower than this
  playTone(390, 300);
}

static const String &voice() { return group == MALE ? settings.voiceMale() : settings.voiceFemale(); }

// Selects the image `step` after the selected one of a group, skipping
// unreadable files. Changes nothing if the group has no usable image.
static bool selectImage(Group wanted, int step) {
  const int count = storageCount(wanted);
  Image image;
  for (int tried = 0; tried < count; ++tried) {
    const int index = (position[wanted] + step + tried) % count;
    const String &path = storagePath(wanted, index);
    if (!storageLoad(path, image)) continue;
    group = wanted;
    position[wanted] = index;
    forgetConversation();
    Serial.printf("[%d/%d] %s, voice %s\n", index + 1, count, path.c_str(), voice().c_str());
    display(image);
    return true;
  }
  return false;
}

static void selectFirstImage() {
  for (int &index : position) index = 0;
  if (selectImage(FEMALE, 0) || selectImage(MALE, 0) || selectImage(OTHER, 0)) return;
  Serial.println("No usable images on the SD card, showing the test card");
  group = OTHER;
  Image image;
  if (makeTestCard(image)) display(image);
}

static void nextImage() {
  int steps = 1;
  for (Event event; peekEvent(event) && event == Event::BootShort; ++steps) nextEvent(event);
  if (selectImage(group, steps)) return;
  storageScan();  // the card was inserted or swapped
  selectFirstImage();
}

static void switchGroup() {
  const Group other = group == MALE ? FEMALE : MALE;
  if (selectImage(other, 0)) return;
  Serial.printf("No usable %s images on the SD card\n", other == MALE ? "m_" : "f_");
  errorTone();
}

// ---- WiFi problems ----

static bool wifiChecked = false;   // the first connection has succeeded or failed
static bool wifiReported = false;  // the current problem has been reported

static void reportWifi() {
  // Continuous listening would otherwise repeat this after everything it hears.
  if (continuous && wifiReported) return;
  const String problem = wlanProblem();
  Serial.printf("WiFi issue: %s\n", problem.c_str());
  if (!wifiReported) displayMessage("WiFi issue", problem);
  wifiChecked = wifiReported = true;
  if (!audioReady) return;
  playTone(1320, 200);
  playTone(440, 350);
  SpeakerStream speaker(eventWaiting);
  speaker.write(WIFI_ISSUE_WAV, sizeof(WIFI_ISSUE_WAV));
}

// Reports a failed start, and brings the image back once there is a connection.
// Later interruptions are only reported when the connection is needed.
static void checkWifi() {
  if (wlanConnected()) {
    wifiChecked = true;
    wifiReported = false;
    removeMessage();
  } else if (!wifiChecked && wlanGaveUp()) {
    reportWifi();
  }
}

static bool online() {
  while (!wlanConnected() && !wlanGaveUp()) delay(50);  // just switched on
  if (!wlanConnected()) {
    reportWifi();
    return false;
  }
  checkWifi();
  return true;
}

// Ends listening for a button, and to remove the message after a reconnection.
static bool listeningInterrupted() { return eventWaiting() || (wlanConnected() && messageShown); }

// ---- Conversation ----

static bool answer(const String &question) {
  Serial.printf("You: %s\n", question.c_str());
  const uint32_t started = millis();
  String reply;
  if (!askModel(question, reply)) return false;
  Serial.printf("Agent: %s (%lu ms)\n", reply.c_str(), (unsigned long)(millis() - started));

  SpeakerStream speaker(eventWaiting);  // any button interrupts the answer
  return speak(reply, voice(), defaultVoice(group == MALE), speaker) || speaker.wasStopped();
}

static bool answerRecording() {
  const uint32_t started = millis();
  String question;
  if (!transcribeRecording(question)) return false;
  Serial.printf("Recognised in %lu ms\n", (unsigned long)(millis() - started));
  if (question.isEmpty()) {
    Serial.println("Heard no words");
    return continuous;  // normal while listening all the time, so no error tone
  }
  return answer(question);
}

static bool answerTyped() { return answer(typedQuestion()); }

// Runs a conversation step with WiFi power saving off, which would cause gaps.
static void converse(bool (*step)()) {
  WiFi.setSleep(false);
  if (online() && !step()) errorTone();
  WiFi.setSleep(true);
}

static void listen() {
  Heard heard = listenForSpeech(listeningInterrupted);
  Event event;
  if (heard == Heard::InterruptedSpeech && peekEvent(event) && event == Event::KeyShort) {
    nextEvent(event);  // KEY during a question means: that was all
    heard = Heard::Speech;
  }
  switch (heard) {
    case Heard::Speech:
      if (!continuous) playTone(660, 100);  // confirms the end of the recording
      Serial.printf("Recorded %.1f s\n", float(recordedCount()) / AUDIO_SAMPLE_RATE);
      converse(answerRecording);
      break;
    case Heard::Failed:
      Serial.println("Recording failed");
      continuous = false;
      errorTone();
      break;
    case Heard::Interrupted:
      if (!continuous && peekEvent(event) && event == Event::KeyShort) {
        nextEvent(event);
        Serial.println("Cancelled, heard no speech");
        errorTone();
      }
      break;
    case Heard::InterruptedSpeech:
      break;
  }
  recordRelease();  // decoding images needs the memory
}

static void askQuestion() {
  if (continuous) return;  // already listening; the press only interrupted the answer
  if (!online()) return;
  Serial.println("Listening");
  playTone(880, 100);
  listen();
}

static void toggleContinuous() {
  if (!continuous && !online()) return;
  continuous = !continuous;
  Serial.printf("Continuous listening %s\n", continuous ? "on" : "off");
  static const int UP[] = {660, 880, 1320}, DOWN[] = {1320, 880, 660};
  for (int frequency : continuous ? UP : DOWN) playTone(frequency, 120);
}

// ---- Main ----

static void handle(Event event) {
  switch (event) {
    case Event::BootShort: nextImage(); break;
    case Event::BootLong: switchGroup(); break;
    case Event::KeyShort: if (audioReady) askQuestion(); break;
    case Event::KeyLong: if (audioReady) toggleContinuous(); break;
    case Event::Typed: if (audioReady) converse(answerTyped); break;
  }
}

void setup() {
  Serial.begin(115200);
  // First of all, because a stuck power key leaves only 6 seconds.
  const bool powerReady = pmuBegin();
  const bool keyIgnored = IGNORE_POWER_KEY && powerReady && pmuUpdate(0x22, 0x02, 0);
  delay(1500);  // give the USB serial port time to enumerate
  Serial.printf("\nAI voice, PSRAM: %u KB\n", (unsigned)(ESP.getPsramSize() / 1024));

  for (uint8_t **frame : {&imageFrame, &messageFrame, &panelFrame}) {
    *frame = static_cast<uint8_t *>(ps_malloc(EPD_FRAME_BYTES));
  }
  if (!imageFrame || !messageFrame || !panelFrame) {
    Serial.println("Out of memory: is PSRAM set to OPI?");
    for (;;) delay(1000);
  }

  if (!powerReady) Serial.println("Cannot reach the power chip (AXP2101)");
  if (IGNORE_POWER_KEY) Serial.println(keyIgnored ? "Power key ignored" : "Cannot switch the power key off");

  buttonsBegin();
  settingsLoad(storageScan());
  audioReady = audioBegin();
  Serial.println(audioReady ? "Audio ready" : "Audio setup failed");

  wlanBegin();
  epdBegin();
  frameLock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(runDisplay, "display", 8192, nullptr, 1, &displayTask, 0);
  selectFirstImage();
}

void loop() {
  checkWifi();
  Event event;
  if (nextEvent(event)) {
    handle(event);
  } else if (continuous) {
    listen();
  } else {
    delay(10);
  }
}
