#pragma once
#include <Arduino.h>

enum class Event : uint8_t { BootShort, BootLong, KeyShort, KeyLong, Typed };

// Watches the buttons in the background, so that no press is lost while the
// main loop is busy. A long press is reported while the button is still held.
// The serial monitor does the same: n, g, k, l, or ? followed by a question.
void buttonsBegin();

bool nextEvent(Event &event);
bool peekEvent(Event &event);
bool eventWaiting();

// The question that belongs to Event::Typed.
const char *typedQuestion();
