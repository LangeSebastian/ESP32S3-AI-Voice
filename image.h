#pragma once
#include <Arduino.h>

// An RGB888 image in PSRAM.
struct Image {
  int width = 0;
  int height = 0;
  uint8_t *pixels = nullptr;

  Image() = default;
  Image(const Image &) = delete;
  Image &operator=(const Image &) = delete;
  ~Image() { release(); }

  bool allocate(int w, int h);
  void release();
  uint8_t *at(int x, int y) const { return pixels + (size_t(y) * width + x) * 3; }
};

// Decodes a PNG or any JPEG (decode.cpp).
bool decodeImage(Stream &file, Image &image);

enum class FitMode { Crop, Contain };

// Scales the image to the panel and dithers it into a packed panel frame.
bool renderImage(const Image &source, FitMode mode, uint8_t *frame);

// Colour gradient, grey ramp and the six panel colours.
bool makeTestCard(Image &image);
