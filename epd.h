#pragma once
#include <Arduino.h>

constexpr int EPD_WIDTH = 400;
constexpr int EPD_HEIGHT = 400;
constexpr size_t EPD_FRAME_BYTES = EPD_WIDTH * EPD_HEIGHT / 2;  // 4 bits per pixel

enum EpdColor : uint8_t {
  EPD_BLACK = 0,
  EPD_WHITE = 1,
  EPD_YELLOW = 2,
  EPD_RED = 3,
  EPD_BLUE = 5,
  EPD_GREEN = 6,
};

// Needs pmuBegin() first.
void epdBegin();

// Powers the panel up, shows the frame and powers the panel down again. The
// left pixel of each pair is in the high nibble. Blocks for the whole refresh.
bool epdShow(const uint8_t *frame);
