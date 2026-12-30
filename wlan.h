#pragma once
#include <Arduino.h>

void wlanBegin();

// Also tries again from time to time while there is no connection.
bool wlanConnected();

// True once connecting has taken too long or cannot work at all.
bool wlanGaveUp();

// Explains in English why there is no connection.
String wlanProblem();
