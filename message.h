#pragma once
#include <Arduino.h>

// Draws a title and a text, centred on a white frame for the round panel. The
// text is wrapped at spaces; \n starts a new line. Only ASCII, other characters
// appear as "?".
void renderMessage(const char *title, const String &text, uint8_t *frame);
