#include "storage.h"
#include "epd.h"

#include <SD_MMC.h>
#include <algorithm>
#include <memory>
#include <vector>

#include "esp32s3/rom/tjpgd.h"  // JPEG decoder built into the ESP32-S3 ROM

namespace {

constexpr int PIN_SD_CLK = 3;
constexpr int PIN_SD_CMD = 4;
constexpr int PIN_SD_D0 = 2;
constexpr const char *IMAGE_DIRS[] = {"/", "/img"};

std::vector<String> paths[GROUP_COUNT];
bool mounted = false;

bool hasExtension(String name, std::initializer_list<const char *> extensions) {
  name.toLowerCase();
  for (const char *extension : extensions) {
    if (name.endsWith(extension)) return true;
  }
  return false;
}

Group groupOf(String name) {
  name.toLowerCase();
  return name.startsWith("f_") ? FEMALE : name.startsWith("m_") ? MALE : OTHER;
}

void scanDirectory(const char *path) {
  File dir = SD_MMC.open(path);
  if (!dir || !dir.isDirectory()) return;
  for (File file = dir.openNextFile(); file; file = dir.openNextFile()) {
    const String name = file.name();
    if (file.isDirectory() || name.startsWith(".")) continue;
    if (hasExtension(name, {".bmp", ".jpg", ".jpeg", ".png"})) {
      paths[groupOf(name)].push_back(file.path());
    } else if (!hasExtension(name, {".txt", ".tmp"})) {
      Serial.printf("Ignoring %s (not a JPEG, PNG or BMP)\n", file.path());
    }
  }
}

// ---- BMP ----

uint32_t le32(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

bool loadBmp(File &file, Image &image) {
  uint8_t header[54];
  if (file.read(header, sizeof(header)) != sizeof(header) || header[0] != 'B' || header[1] != 'M') {
    Serial.println("  not a BMP file");
    return false;
  }
  const uint32_t offset = le32(header + 10);
  const int32_t width = int32_t(le32(header + 18));
  const int32_t signedHeight = int32_t(le32(header + 22));
  const int bits = header[28] | header[29] << 8;
  const uint32_t compression = le32(header + 30);

  // A negative height means the rows are stored top to bottom.
  const bool topDown = signedHeight < 0;
  const int64_t height = topDown ? -int64_t(signedHeight) : signedHeight;
  if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
    Serial.println("  unsupported BMP size");
    return false;
  }
  if ((bits != 24 && bits != 32) || compression != 0) {
    Serial.println("  only uncompressed 24/32-bit BMP is supported");
    return false;
  }

  const int pixelBytes = bits / 8;
  const size_t rowBytes = (size_t(width) * pixelBytes + 3) & ~size_t(3);
  std::unique_ptr<uint8_t, decltype(&free)> row(static_cast<uint8_t *>(ps_malloc(rowBytes)), free);
  if (!row || !image.allocate(width, height)) {
    Serial.println("  image is too large for the memory");
    return false;
  }
  if (!file.seek(offset)) return false;
  for (int y = 0; y < height; ++y) {
    if (file.read(row.get(), rowBytes) != rowBytes) {
      Serial.println("  BMP file is truncated");
      return false;
    }
    const uint8_t *in = row.get();
    uint8_t *out = image.at(0, topDown ? y : height - 1 - y);
    for (int x = 0; x < width; ++x, in += pixelBytes, out += 3) {
      out[0] = in[2];
      out[1] = in[1];
      out[2] = in[0];
    }
  }
  return true;
}

// ---- JPEG ----

struct JpegJob {
  File &file;
  Image &image;
};

UINT jpegRead(JDEC *decoder, BYTE *buffer, UINT length) {
  File &file = static_cast<JpegJob *>(decoder->device)->file;
  if (buffer) return file.read(buffer, length);
  // No buffer means: skip this many bytes.
  return file.seek(file.position() + length) ? length : 0;
}

UINT jpegWrite(JDEC *decoder, void *bitmap, JRECT *rect) {
  Image &image = static_cast<JpegJob *>(decoder->device)->image;
  const uint8_t *in = static_cast<const uint8_t *>(bitmap);
  const int blockWidth = rect->right - rect->left + 1;
  const int visible = std::min(blockWidth, image.width - int(rect->left));
  for (int y = rect->top; y <= rect->bottom; ++y, in += blockWidth * 3) {
    if (y < image.height && visible > 0) memcpy(image.at(rect->left, y), in, visible * 3);
  }
  return 1;
}

bool loadJpeg(File &file, Image &image) {
  constexpr size_t WORK_BYTES = 4096;
  std::unique_ptr<uint8_t, decltype(&free)> work(static_cast<uint8_t *>(malloc(WORK_BYTES)), free);
  if (!work) return false;

  JDEC decoder = {};
  JpegJob job{file, image};
  JRESULT result = jd_prepare(&decoder, jpegRead, work.get(), WORK_BYTES, &job);
  if (result == JDR_FMT3) {  // probably progressive
    return file.seek(0) && decodeImage(file, image);
  }
  if (result != JDR_OK) {
    Serial.printf("  cannot decode JPEG (error %d)\n", result);
    return false;
  }

  // The decoder can shrink by 2, 4 or 8. Use that while enough pixels remain.
  int shift = 0;
  const int shortest = std::min(decoder.width, decoder.height);
  while (shift < 3 && (shortest >> (shift + 1)) >= EPD_WIDTH) ++shift;

  if (!image.allocate(decoder.width >> shift, decoder.height >> shift)) {
    Serial.println("  image is too large for the memory");
    return false;
  }
  memset(image.pixels, 0xFF, size_t(image.width) * image.height * 3);
  result = jd_decomp(&decoder, jpegWrite, shift);
  if (result != JDR_OK) {
    Serial.printf("  JPEG data is damaged (error %d)\n", result);
    return false;
  }
  return true;
}

}  // namespace

bool storageScan() {
  for (auto &group : paths) group.clear();
  if (mounted) SD_MMC.end();  // remount, the card may have been swapped
  SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
  mounted = SD_MMC.begin("/sdcard", true /* 1-bit bus */, false /* never format */);
  if (!mounted) {
    Serial.println("SD card is missing or not FAT32 (cards over 32 GB usually come as exFAT)");
    return false;
  }

  for (const char *dir : IMAGE_DIRS) scanDirectory(dir);
  for (auto &group : paths) {
    std::sort(group.begin(), group.end(), [](const String &a, const String &b) { return a.compareTo(b) < 0; });
  }
  Serial.printf("Found images: %d f_, %d m_, %d other\n", storageCount(FEMALE), storageCount(MALE), storageCount(OTHER));
  return true;
}

int storageCount(Group group) { return paths[group].size(); }

const String &storagePath(Group group, int index) { return paths[group][index]; }

bool storageLoad(const String &path, Image &image) {
  Serial.printf("Loading %s\n", path.c_str());
  File file = SD_MMC.open(path);
  if (!file) {
    Serial.println("  cannot open file");
    return false;
  }
  if (hasExtension(path, {".bmp"})) return loadBmp(file, image);
  if (hasExtension(path, {".png"})) return decodeImage(file, image);
  return loadJpeg(file, image);
}
