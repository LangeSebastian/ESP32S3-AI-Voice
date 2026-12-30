#include "message.h"
#include "epd.h"
#include "font.h"

namespace {

// The panel is round: only a circle of the square frame is visible.
constexpr int RADIUS = EPD_WIDTH / 2 - 12;
constexpr int TITLE_TOP = 60;

// How many characters fit into the circle in a line starting at y = top.
int columnsAt(int top, int scale) {
  const int distance = max(abs(top - EPD_HEIGHT / 2), abs(top + FONT_HEIGHT * scale - EPD_HEIGHT / 2));
  if (distance >= RADIUS) return 0;
  return 2 * sqrtf(RADIUS * RADIUS - distance * distance) / (FONT_WIDTH * scale);
}

void drawChar(uint8_t *frame, int left, int top, char c, int scale, EpdColor color) {
  if (c < FONT_FIRST || c > FONT_LAST) c = '?';
  const uint16_t *rows = FONT[c - FONT_FIRST];
  for (int y = 0; y < FONT_HEIGHT * scale; ++y) {
    for (int x = 0; x < FONT_WIDTH * scale; ++x) {
      if (!(rows[y / scale] >> (FONT_WIDTH - 1 - x / scale) & 1)) continue;
      const int px = left + x, py = top + y;
      if (px >= EPD_WIDTH || py >= EPD_HEIGHT) continue;
      uint8_t &packed = frame[(py * EPD_WIDTH + px) / 2];
      packed = (px & 1) ? (packed & 0xF0) | color : (packed & 0x0F) | (color << 4);
    }
  }
}

// Centres every line. Returns the y position below the text.
int drawText(uint8_t *frame, int top, const String &text, int scale, EpdColor color) {
  const int length = text.length();
  for (int start = 0; start < length;) {
    if (text[start] == '\n') {  // an empty line, half as high
      ++start;
      top += FONT_HEIGHT * scale / 2;
      continue;
    }
    const int columns = columnsAt(top, scale);
    if (columns == 0) break;  // no room left
    int end = text.indexOf('\n', start);
    if (end < 0) end = length;
    int next = end + 1;
    if (end - start > columns) {
      const int space = text.lastIndexOf(' ', start + columns);
      end = space > start ? space : start + columns;
      next = space > start ? space + 1 : end;
    }
    const int left = (EPD_WIDTH - (end - start) * FONT_WIDTH * scale) / 2;
    for (int i = start; i < end; ++i) {
      drawChar(frame, left + (i - start) * FONT_WIDTH * scale, top, text[i], scale, color);
    }
    start = next;
    top += FONT_HEIGHT * scale;
  }
  return top;
}

}  // namespace

void renderMessage(const char *title, const String &text, uint8_t *frame) {
  memset(frame, EPD_WHITE << 4 | EPD_WHITE, EPD_FRAME_BYTES);
  const int top = drawText(frame, TITLE_TOP, title, 2, EPD_RED);
  drawText(frame, top + FONT_HEIGHT / 2, text, 1, EPD_BLACK);
}
