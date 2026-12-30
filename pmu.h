#pragma once
#include <Arduino.h>

// Starts the I2C bus and connects to the AXP2101 power chip. The bus is shared
// with the audio codecs, whose driver does not work together with Wire.
bool pmuBegin();

// Changes the register bits selected by mask.
bool pmuUpdate(uint8_t reg, uint8_t mask, uint8_t value);
