// Driver for the 1.69" six-colour panel. The register sequence follows
// Waveshare's Arduino example 05_SD_Test (EPD_1in69e.cpp, Apache-2.0).
//
// The panel has two controllers, each driving half of the pixels, with a chip
// select each. Its supply comes from ALDO2 of the AXP2101 power chip.

#include "epd.h"
#include "pmu.h"

namespace {

constexpr uint8_t PIN_BUSY = 6;
constexpr uint8_t PIN_RST = 7;
constexpr uint8_t PIN_DC = 8;
constexpr uint8_t PIN_CS0 = 9;
constexpr uint8_t PIN_CS1 = 10;
constexpr uint8_t PIN_SCLK = 11;
constexpr uint8_t PIN_MOSI = 12;
constexpr uint8_t PIN_MS = 13;

constexpr uint32_t BUSY_TIMEOUT_MS = 90000;

enum Chip : uint8_t { PRIMARY = 1, SECONDARY = 2, BOTH = 3 };

// ---- Power ----

bool setPower(bool on) {
  // ALDO2 voltage in 100 mV steps from 500 mV, then its enable bit.
  if (on && !pmuUpdate(0x93, 0x1F, (3300 - 500) / 100)) return false;
  return pmuUpdate(0x90, 0x02, on ? 0x02 : 0x00);
}

// ---- Bus (bit-banged: the data line is also used for reading) ----

void select(Chip chip, bool active) {
  if (chip & PRIMARY) digitalWrite(PIN_CS0, active ? LOW : HIGH);
  if (chip & SECONDARY) digitalWrite(PIN_CS1, active ? LOW : HIGH);
}

void shiftOutByte(uint8_t value) {
  for (int bit = 7; bit >= 0; --bit) {
    digitalWrite(PIN_MOSI, (value >> bit) & 1);
    digitalWrite(PIN_SCLK, HIGH);
    digitalWrite(PIN_SCLK, LOW);
  }
}

void sendData(Chip chip, uint8_t value) {
  digitalWrite(PIN_DC, HIGH);
  select(chip, true);
  shiftOutByte(value);
  select(chip, false);
}

void command(Chip chip, uint8_t reg, std::initializer_list<uint8_t> data = {}) {
  digitalWrite(PIN_DC, LOW);
  select(chip, true);
  shiftOutByte(reg);
  select(chip, false);
  for (uint8_t value : data) sendData(chip, value);
}

uint8_t readPrimary() {
  uint8_t value = 0;
  digitalWrite(PIN_DC, HIGH);
  select(PRIMARY, true);
  pinMode(PIN_MOSI, INPUT);
  for (int bit = 0; bit < 8; ++bit) {
    value = (value << 1) | digitalRead(PIN_MOSI);
    digitalWrite(PIN_SCLK, HIGH);
    digitalWrite(PIN_SCLK, LOW);
  }
  pinMode(PIN_MOSI, OUTPUT);
  select(PRIMARY, false);
  return value;
}

bool waitReady(const char *step) {
  const uint32_t started = millis();
  while (digitalRead(PIN_BUSY) == LOW) {
    if (millis() - started > BUSY_TIMEOUT_MS) {
      Serial.printf("Display timeout: %s\n", step);
      return false;
    }
    delay(10);
  }
  delay(10);
  return true;
}

void reset() {
  digitalWrite(PIN_RST, HIGH);
  delay(30);
  digitalWrite(PIN_RST, LOW);
  delay(30);
  digitalWrite(PIN_RST, HIGH);
  delay(10);
}

// ---- Panel sequences ----

bool initPanel() {
  select(BOTH, false);
  delay(100);
  reset();
  if (!waitReady("reset")) return false;
  digitalWrite(PIN_MS, HIGH);
  reset();
  digitalWrite(PIN_MS, LOW);
  if (!waitReady("second reset")) return false;

  // Measure the temperature and pass it on to both controllers.
  command(BOTH, 0x00, {0x0F, 0x69});
  command(PRIMARY, 0x40);
  delay(100);
  if (!waitReady("temperature")) return false;
  const uint8_t temperature = readPrimary();
  readPrimary();  // fraction

  digitalWrite(PIN_MS, HIGH);
  command(BOTH, 0x00, {0x0F, 0x69});
  command(BOTH, 0x01, {0x00});
  command(BOTH, 0xE0, {0x03});
  command(BOTH, 0xE5, {temperature});
  if (!waitReady("set temperature")) return false;

  command(BOTH, 0x04);
  if (!waitReady("power on")) return false;
  command(BOTH, 0x02, {0x00});
  if (!waitReady("power off")) return false;
  digitalWrite(PIN_MS, LOW);

  // Read this panel's factory calibration.
  command(BOTH, 0xF0);
  for (int i = 0; i < 208; ++i) readPrimary();
  const uint8_t vcom = readPrimary();

  uint8_t power[5];
  command(BOTH, 0xF5, {0xA5});
  command(BOTH, 0x94);
  readPrimary();
  for (uint8_t &value : power) value = readPrimary();
  command(BOTH, 0xF5, {0x00});
  Serial.printf("Panel: %d C, VCOM %u, power %u %u %u %u %u\n", int8_t(temperature), vcom,
                power[0], power[1], power[2], power[3], power[4]);

  digitalWrite(PIN_MS, HIGH);
  reset();
  digitalWrite(PIN_MS, LOW);

  command(BOTH, 0x66, {0x49, 0x55, 0x13, 0x5D, 0x05, 0x10});
  command(BOTH, 0x13, {0x00, 0x00});
  command(BOTH, 0xE0, {0x01});
  command(BOTH, 0x00, {0x13, 0xE9});
  // The primary controller supplies power; the secondary must not boost it.
  command(PRIMARY, 0x01, {0x0F, power[0], power[1], power[2], power[3], power[4]});
  command(SECONDARY, 0x01, {0x00, 0x00});
  command(BOTH, 0x06, {0xD7, 0xDE, 0x12});
  command(BOTH, 0x61, {0x00, 0xC8, 0x01, 0x90});  // 200 x 400 per controller
  command(BOTH, 0x82, {vcom});
  command(BOTH, 0xE3, {0x01});
  command(BOTH, 0xE9, {0x01});
  return true;
}

void sendFrame(const uint8_t *frame) {
  // Odd pixels go to the primary controller, even pixels to the secondary.
  command(PRIMARY, 0x00, {0x13, 0xE9});
  command(PRIMARY, 0x10);
  delay(10);
  for (size_t i = 0; i < EPD_FRAME_BYTES; i += 2) {
    sendData(PRIMARY, (frame[i] << 4) | (frame[i + 1] & 0x0F));
  }
  command(SECONDARY, 0x00, {0x17, 0xE9});
  command(SECONDARY, 0x10);
  delay(10);
  for (size_t i = 0; i < EPD_FRAME_BYTES; i += 2) {
    sendData(SECONDARY, (frame[i] & 0xF0) | (frame[i + 1] >> 4));
  }
}

bool refresh() {
  command(BOTH, 0x04);
  if (!waitReady("power on")) return false;
  delay(10);
  command(BOTH, 0x12, {0x00});
  delay(10);
  const bool refreshed = waitReady("refresh");
  command(BOTH, 0x02, {0x00});
  return waitReady("power off") && refreshed;
}

void sleepPanel() {
  digitalWrite(PIN_RST, LOW);
  delay(1);
  digitalWrite(PIN_RST, HIGH);
  delay(10);
  command(SECONDARY, 0x07, {0xA5});
  delay(50);
  command(PRIMARY, 0x07, {0xA5});
  delay(100);
}

}  // namespace

void epdBegin() {
  pinMode(PIN_BUSY, INPUT_PULLUP);
  for (uint8_t pin : {PIN_RST, PIN_DC, PIN_CS0, PIN_CS1, PIN_SCLK, PIN_MOSI, PIN_MS}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
}

bool epdShow(const uint8_t *frame) {
  if (!setPower(true)) {
    Serial.println("Cannot switch on the display supply (AXP2101)");
    return false;
  }
  bool ok = initPanel();
  if (ok) {
    sendFrame(frame);
    ok = refresh();
  }
  sleepPanel();
  if (!setPower(false)) Serial.println("Cannot switch off the display supply (AXP2101)");
  delay(2000);  // let the supply discharge before the panel may be powered again
  return ok;
}
