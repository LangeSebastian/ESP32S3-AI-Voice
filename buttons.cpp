#include "buttons.h"

namespace {

constexpr uint32_t POLL_MS = 10;
constexpr uint32_t DEBOUNCE_MS = 30;
constexpr uint32_t LONG_MS = 800;

struct Button {
  uint8_t pin;
  Event shortPress, longPress;
  uint32_t heldMs = 0;
  uint32_t releasedMs = 0;
};

QueueHandle_t events;
char question[256];

void send(Event event) { xQueueSend(events, &event, 0); }

void poll(Button &button) {
  if (digitalRead(button.pin) == LOW) {
    button.releasedMs = 0;
    const uint32_t before = button.heldMs;
    button.heldMs += POLL_MS;
    if (before < LONG_MS && button.heldMs >= LONG_MS) send(button.longPress);
  } else if (button.heldMs > 0) {
    button.releasedMs += POLL_MS;
    if (button.releasedMs < DEBOUNCE_MS) return;  // may be contact bounce
    if (button.heldMs >= DEBOUNCE_MS && button.heldMs < LONG_MS) send(button.shortPress);
    button.heldMs = 0;
  }
}

void pollSerial() {
  switch (Serial.available() ? Serial.read() : -1) {
    case 'n': send(Event::BootShort); break;
    case 'g': send(Event::BootLong); break;
    case 'k': send(Event::KeyShort); break;
    case 'l': send(Event::KeyLong); break;
    case '?': {
      String line = Serial.readStringUntil('\n');
      line.trim();
      strlcpy(question, line.c_str(), sizeof(question));
      if (question[0]) send(Event::Typed);
      break;
    }
  }
}

void run(void *) {
  Button boot{0, Event::BootShort, Event::BootLong};
  Button key{1, Event::KeyShort, Event::KeyLong};
  pinMode(boot.pin, INPUT_PULLUP);
  pinMode(key.pin, INPUT_PULLUP);
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(POLL_MS));
    poll(boot);
    poll(key);
    pollSerial();
  }
}

}  // namespace

void buttonsBegin() {
  events = xQueueCreate(16, sizeof(Event));
  // Above the main loop, which can be busy for a second while decoding images.
  xTaskCreatePinnedToCore(run, "buttons", 4096, nullptr, 2, nullptr, 1);
}

bool nextEvent(Event &event) { return xQueueReceive(events, &event, 0) == pdTRUE; }

bool peekEvent(Event &event) { return xQueuePeek(events, &event, 0) == pdTRUE; }

bool eventWaiting() { return uxQueueMessagesWaiting(events) > 0; }

const char *typedQuestion() { return question; }
