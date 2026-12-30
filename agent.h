#pragma once
#include <Arduino.h>

// Each call blocks until the server has answered and logs its own errors.

// Speech to text for the current recording, whose margins are overwritten. The
// text is empty if nothing was said.
bool transcribeRecording(String &text);

// Sends the question with the conversation so far to the language model.
bool askModel(const String &question, String &answer);
void forgetConversation();

// Text to speech: writes a 16-bit mono WAV file to output while it arrives.
// If the server rejects the voice, the fallback is used instead.
bool speak(const String &text, const String &voice, const String &fallback, Stream &output);
