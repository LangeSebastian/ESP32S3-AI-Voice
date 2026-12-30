#pragma once
#include "image.h"

// Chosen by the start of the file name: f_, m_ or neither.
enum Group : uint8_t { FEMALE, MALE, OTHER, GROUP_COUNT };

// (Re)mounts the SD card and lists the images in its top folder and in /img.
// False without a usable card.
bool storageScan();
int storageCount(Group group);
const String &storagePath(Group group, int index);

// Decodes a JPEG, a PNG or an uncompressed 24/32-bit BMP.
bool storageLoad(const String &path, Image &image);
