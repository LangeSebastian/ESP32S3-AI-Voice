#include "agent.h"
#include "audio.h"
#include "settings.h"

#include <HTTPClient.h>
#include <cJSON.h>
#include <deque>
#include <memory>

namespace {

constexpr size_t MAX_HISTORY = 12;  // messages: six questions with answers
constexpr int MAX_ANSWER_TOKENS = 300;

struct Message {
  const char *role;
  String content;
};
std::deque<Message> history;

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

Json newJson() { return Json(cJSON_CreateObject(), cJSON_Delete); }

String toString(const Json &json) {
  char *text = cJSON_PrintUnformatted(json.get());
  String result(text ? text : "");
  cJSON_free(text);
  return result;
}

// Returns the HTTP status, or a value below 1 if there was no answer.
int post(HTTPClient &http, const String &url, const char *contentType, const uint8_t *body, size_t length,
          const String &apiKey) {
  http.setReuse(false);
  http.setConnectTimeout(5000);
  http.setTimeout(60000);
  if (!http.begin(url)) {
    Serial.printf("Invalid URL: %s\n", url.c_str());
    return 0;
  }
  http.addHeader("Content-Type", contentType);
  if (!apiKey.isEmpty()) http.addHeader("Authorization", "Bearer " + apiKey);
  const int status = http.POST(const_cast<uint8_t *>(body), length);
  if (status == HTTP_CODE_OK) return status;
  Serial.printf("%s failed: %s\n", url.c_str(),
                status < 0 ? HTTPClient::errorToString(status).c_str()
                           : (String(status) + " " + http.getString()).c_str());
  return status;
}

int postJson(HTTPClient &http, const String &url, const Json &json, const String &apiKey) {
  const String body = toString(json);
  return post(http, url, "application/json", reinterpret_cast<const uint8_t *>(body.c_str()), body.length(), apiKey);
}

void addMessage(cJSON *messages, const char *role, const char *content) {
  cJSON *message = cJSON_CreateObject();
  cJSON_AddStringToObject(message, "role", role);
  cJSON_AddStringToObject(message, "content", content);
  cJSON_AddItemToArray(messages, message);
}

struct __attribute__((packed)) WavHeader {
  char riff[4] = {'R', 'I', 'F', 'F'};
  uint32_t fileBytes;
  char wave[8] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
  uint32_t formatBytes = 16;
  uint16_t format = 1;  // PCM
  uint16_t channels = 1;
  uint32_t sampleRate;
  uint32_t byteRate;
  uint16_t frameBytes = 2;
  uint16_t bits = 16;
  char data[4] = {'d', 'a', 't', 'a'};
  uint32_t dataBytes;
};
static_assert(sizeof(WavHeader) == 44);

}  // namespace

bool transcribeRecording(String &text) {
  const String head =
    "--ai-voice\r\n"
    "Content-Disposition: form-data; name=\"model\"\r\n\r\n" + settings.sttModel + "\r\n"
    "--ai-voice\r\n"
    "Content-Disposition: form-data; name=\"language\"\r\n\r\n" + settings.language + "\r\n"
    "--ai-voice\r\n"
    "Content-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\n"
    "Content-Type: audio/wav\r\n\r\n";
  const String tail = "\r\n--ai-voice--\r\n";

  WavHeader wav;
  wav.dataBytes = recordedCount() * sizeof(int16_t);
  wav.fileBytes = wav.dataBytes + sizeof(wav) - 8;
  wav.sampleRate = AUDIO_SAMPLE_RATE;
  wav.byteRate = AUDIO_SAMPLE_RATE * sizeof(int16_t);

  if (head.length() + sizeof(wav) > RECORD_MARGIN) {
    Serial.println("The setting stt_model is too long");
    return false;
  }
  uint8_t *samples = reinterpret_cast<uint8_t *>(recordedSamples());
  uint8_t *body = samples - sizeof(wav) - head.length();
  memcpy(body, head.c_str(), head.length());
  memcpy(samples - sizeof(wav), &wav, sizeof(wav));
  memcpy(samples + wav.dataBytes, tail.c_str(), tail.length());
  const size_t length = head.length() + sizeof(wav) + wav.dataBytes + tail.length();

  HTTPClient http;
  if (post(http, settings.whisperUrl + "/audio/transcriptions", "multipart/form-data; boundary=ai-voice", body, length,
            settings.whisperApiKey) != HTTP_CODE_OK) {
    return false;
  }
  const Json reply(cJSON_Parse(http.getString().c_str()), cJSON_Delete);
  const char *result = cJSON_GetStringValue(cJSON_GetObjectItem(reply.get(), "text"));
  if (!result) {
    Serial.println("Unexpected answer from the speech recognition");
    return false;
  }
  text = result;
  text.trim();
  return true;
}

bool askModel(const String &question, String &answer) {
  const Json request = newJson();
  cJSON_AddStringToObject(request.get(), "model", settings.llmModel.c_str());
  cJSON_AddNumberToObject(request.get(), "max_tokens", MAX_ANSWER_TOKENS);
  cJSON *messages = cJSON_AddArrayToObject(request.get(), "messages");
  addMessage(messages, "system", settings.prompt.c_str());
  for (const Message &message : history) addMessage(messages, message.role, message.content.c_str());
  addMessage(messages, "user", question.c_str());

  HTTPClient http;
  if (postJson(http, settings.llmUrl + "/chat/completions", request, settings.llmApiKey) != HTTP_CODE_OK) return false;
  const Json reply(cJSON_Parse(http.getString().c_str()), cJSON_Delete);
  const cJSON *choice = cJSON_GetArrayItem(cJSON_GetObjectItem(reply.get(), "choices"), 0);
  const char *content = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(choice, "message"), "content"));
  if (!content || !*content) {
    Serial.println("The language model sent no answer");
    return false;
  }
  answer = content;
  history.push_back({"user", question});
  history.push_back({"assistant", answer});
  while (history.size() > MAX_HISTORY) history.pop_front();
  return true;
}

void forgetConversation() { history.clear(); }

bool speak(const String &text, const String &voice, const String &fallback, Stream &output) {
  const Json request = newJson();
  cJSON_AddStringToObject(request.get(), "model", settings.ttsModel.c_str());
  cJSON_AddStringToObject(request.get(), "voice", voice.c_str());
  cJSON_AddStringToObject(request.get(), "input", text.c_str());
  cJSON_AddStringToObject(request.get(), "response_format", "wav");

  int status;
  {
    HTTPClient http;
    status = postJson(http, settings.piperUrl + "/audio/speech", request, settings.piperApiKey);
    if (status == HTTP_CODE_OK) return http.writeToStream(&output) >= 0;
  }
  if (status < 1 || voice == fallback) return false;
  Serial.printf("Trying the voice %s instead of %s\n", fallback.c_str(), voice.c_str());
  cJSON_ReplaceItemInObject(request.get(), "voice", cJSON_CreateString(fallback.c_str()));
  HTTPClient http;
  return postJson(http, settings.piperUrl + "/audio/speech", request, settings.piperApiKey) == HTTP_CODE_OK &&
         http.writeToStream(&output) >= 0;
}
