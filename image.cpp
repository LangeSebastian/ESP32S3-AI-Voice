#include "image.h"
#include "epd.h"

#include <algorithm>

bool Image::allocate(int w, int h) {
  release();
  if (w <= 0 || h <= 0) return false;
  pixels = static_cast<uint8_t *>(ps_malloc(size_t(w) * h * 3));
  if (!pixels) return false;
  width = w;
  height = h;
  return true;
}

void Image::release() {
  free(pixels);
  pixels = nullptr;
  width = height = 0;
}

namespace {

struct PanelColor {
  uint8_t code;
  uint8_t pure[3];   // how prepared images encode this colour
  int16_t actual[3]; // roughly how it looks on the panel, used for dithering
};

// The "actual" values are approximations for this type of six-colour panel,
// not measurements of this board. Tune them if photos have a colour cast.
constexpr PanelColor PALETTE[] = {
  {EPD_BLACK, {0, 0, 0}, {25, 30, 33}},
  {EPD_WHITE, {255, 255, 255}, {232, 232, 232}},
  {EPD_YELLOW, {255, 255, 0}, {239, 222, 68}},
  {EPD_RED, {255, 0, 0}, {178, 19, 24}},
  {EPD_BLUE, {0, 0, 255}, {33, 87, 186}},
  {EPD_GREEN, {0, 255, 0}, {18, 95, 32}},
};

// Source values are squeezed into the brightness range the panel can show.
constexpr int PANEL_DARK = 30;
constexpr int PANEL_LIGHT = 232;

const PanelColor *pureMatch(const uint8_t *rgb) {
  for (const auto &color : PALETTE) {
    if (memcmp(rgb, color.pure, 3) == 0) return &color;
  }
  return nullptr;
}

const PanelColor &nearest(const int *rgb) {
  const PanelColor *best = &PALETTE[0];
  int bestDistance = INT32_MAX;
  for (const auto &color : PALETTE) {
    const int dr = rgb[0] - color.actual[0];
    const int dg = rgb[1] - color.actual[1];
    const int db = rgb[2] - color.actual[2];
    const int distance = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
    if (distance < bestDistance) {
      bestDistance = distance;
      best = &color;
    }
  }
  return *best;
}

// Averages source pixels when shrinking, repeats them when enlarging. A
// 400 x 400 source passes through unchanged.
void resample(const Image &src, FitMode mode, Image &dst) {
  int srcX = 0, srcY = 0, srcW = src.width, srcH = src.height;
  int dstX = 0, dstY = 0, dstW = dst.width, dstH = dst.height;

  if (mode == FitMode::Crop) {
    srcW = srcH = std::min(src.width, src.height);  // the panel is square
    srcX = (src.width - srcW) / 2;
    srcY = (src.height - srcH) / 2;
  } else {
    const int longest = std::max(src.width, src.height);
    dstW = std::max(1, dst.width * src.width / longest);
    dstH = std::max(1, dst.height * src.height / longest);
    dstX = (dst.width - dstW) / 2;
    dstY = (dst.height - dstH) / 2;
    memset(dst.pixels, 0xFF, size_t(dst.width) * dst.height * 3);
  }

  for (int y = 0; y < dstH; ++y) {
    const int y0 = srcY + y * srcH / dstH;
    const int y1 = std::max(y0 + 1, srcY + (y + 1) * srcH / dstH);
    for (int x = 0; x < dstW; ++x) {
      const int x0 = srcX + x * srcW / dstW;
      const int x1 = std::max(x0 + 1, srcX + (x + 1) * srcW / dstW);
      uint32_t sum[3] = {0, 0, 0};
      for (int sy = y0; sy < y1; ++sy) {
        const uint8_t *p = src.at(x0, sy);
        for (int sx = x0; sx < x1; ++sx, p += 3) {
          for (int c = 0; c < 3; ++c) sum[c] += p[c];
        }
      }
      const uint32_t count = uint32_t(y1 - y0) * (x1 - x0);
      uint8_t *out = dst.at(dstX + x, dstY + y);
      for (int c = 0; c < 3; ++c) out[c] = (sum[c] + count / 2) / count;
    }
  }
}

// Serpentine Floyd-Steinberg. Pixels that already are a pure panel colour are
// copied as they are, so images prepared for this panel stay untouched.
void dither(const Image &image, uint8_t *frame) {
  // Accumulated error in 1/16 units, one spare pixel on both sides.
  static int16_t errors[2][EPD_WIDTH + 2][3];
  memset(errors, 0, sizeof(errors));

  for (int y = 0; y < EPD_HEIGHT; ++y) {
    auto *thisRow = errors[y & 1];
    auto *nextRow = errors[(y + 1) & 1];
    memset(nextRow, 0, sizeof(errors[0]));

    const int dir = (y & 1) ? -1 : 1;
    int x = dir > 0 ? 0 : EPD_WIDTH - 1;
    for (int n = 0; n < EPD_WIDTH; ++n, x += dir) {
      const uint8_t *rgb = image.at(x, y);
      const PanelColor *color = pureMatch(rgb);
      if (!color) {
        int wanted[3];
        for (int c = 0; c < 3; ++c) {
          const int level = PANEL_DARK + rgb[c] * (PANEL_LIGHT - PANEL_DARK) / 255;
          wanted[c] = constrain(level + thisRow[x + 1][c] / 16, 0, 255);
        }
        color = &nearest(wanted);
        for (int c = 0; c < 3; ++c) {
          const int error = wanted[c] - color->actual[c];
          thisRow[x + 1 + dir][c] += error * 7;
          nextRow[x + 1 - dir][c] += error * 3;
          nextRow[x + 1][c] += error * 5;
          nextRow[x + 1 + dir][c] += error;
        }
      }
      uint8_t &packed = frame[(y * EPD_WIDTH + x) / 2];
      packed = (x & 1) ? (packed & 0xF0) | color->code : (packed & 0x0F) | (color->code << 4);
    }
  }
}

}  // namespace

bool renderImage(const Image &source, FitMode mode, uint8_t *frame) {
  Image fitted;
  if (!fitted.allocate(EPD_WIDTH, EPD_HEIGHT)) return false;
  resample(source, mode, fitted);
  dither(fitted, frame);
  return true;
}

bool makeTestCard(Image &image) {
  if (!image.allocate(EPD_WIDTH, EPD_HEIGHT)) return false;
  for (int y = 0; y < EPD_HEIGHT; ++y) {
    for (int x = 0; x < EPD_WIDTH; ++x) {
      uint8_t *out = image.at(x, y);
      if (x < 4 || y < 4 || x >= EPD_WIDTH - 4 || y >= EPD_HEIGHT - 4) {
        memset(out, 0, 3);  // border: shows whether all four edges are visible
      } else if (y < 220) {
        // Hue from left to right, fading from white to black downwards.
        const int hue = x * 6 * 256 / EPD_WIDTH;
        const int ramp = hue & 255;
        const int sector = hue >> 8;
        const int up = ramp, down = 255 - ramp;
        const int rgb[3] = {
          sector == 0 || sector == 5 ? 255 : sector == 1 ? down : sector == 4 ? up : 0,
          sector == 1 || sector == 2 ? 255 : sector == 0 ? up : sector == 3 ? down : 0,
          sector == 3 || sector == 4 ? 255 : sector == 2 ? up : sector == 5 ? down : 0,
        };
        for (int c = 0; c < 3; ++c) {
          out[c] = y < 110 ? 255 - (255 - rgb[c]) * y / 110 : rgb[c] * (219 - y) / 109;
        }
      } else if (y < 290) {
        memset(out, x * 255 / (EPD_WIDTH - 1), 3);
      } else {
        memcpy(out, PALETTE[x * 6 / EPD_WIDTH].pure, 3);
      }
    }
  }
  return true;
}
