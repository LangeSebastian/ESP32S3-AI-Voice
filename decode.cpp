// Decodes the formats that the JPEG decoder in the ROM cannot: PNG and
// progressive JPEG. Needs far more memory than the ROM decoder.

#include "image.h"

#define STBI_MALLOC(size) ps_malloc(size)
#define STBI_REALLOC(pointer, size) ps_realloc(pointer, size)
#define STBI_FREE(pointer) free(pointer)
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic ignored "-Wunused-function"
#include "src/stb/stb_image.h"

bool decodeImage(Stream &file, Image &image) {
  stbi_io_callbacks callbacks = {};
  callbacks.read = [](void *user, char *data, int size) {
    return int(static_cast<Stream *>(user)->readBytes(data, size));
  };
  callbacks.skip = [](void *user, int count) {
    while (count-- > 0) static_cast<Stream *>(user)->read();
  };
  callbacks.eof = [](void *user) { return int(static_cast<Stream *>(user)->available() <= 0); };

  int width, height, channels;
  uint8_t *pixels = stbi_load_from_callbacks(&callbacks, &file, &width, &height, &channels, 4);
  if (!pixels) {
    Serial.printf("  cannot decode image: %s\n", stbi_failure_reason());
    return false;
  }
  // Drop the alpha channel in place, blending with white.
  const uint8_t *in = pixels;
  uint8_t *out = pixels;
  for (size_t i = 0; i < size_t(width) * height; ++i, in += 4) {
    const int alpha = in[3];
    for (int c = 0; c < 3; ++c) *out++ = (in[c] * alpha + 255 * (255 - alpha)) / 255;
  }
  image.release();
  image.pixels = pixels;
  image.width = width;
  image.height = height;
  return true;
}
