#include "wlan.h"
#include "settings.h"

#include <WiFi.h>

namespace {

constexpr uint32_t CONNECT_TIMEOUT_MS = 15000;
constexpr uint32_t RETRY_MS = 30000;

uint32_t startedAt = 0;
// Set by the WiFi task, too. The WiFi library repeats most failed attempts itself.
volatile uint32_t triedAt = 0;
volatile uint8_t lastReason = 0;

void onDisconnected(arduino_event_id_t, arduino_event_info_t info) {
  const uint8_t reason = info.wifi_sta_disconnected.reason;
  triedAt = millis();
  // Our own disconnect before a new attempt, says nothing about the problem.
  if (reason == WIFI_REASON_ASSOC_LEAVE || reason == WIFI_REASON_STA_LEAVING) return;
  if (reason != lastReason) {
    Serial.printf("WiFi disconnected: %s\n", WiFi.disconnectReasonName(wifi_err_reason_t(reason)));
  }
  lastReason = reason;
}

void onAddress(arduino_event_id_t) {
  lastReason = 0;
  Serial.printf("WiFi connected, address %s\n", WiFi.localIP().toString().c_str());
}

}  // namespace

void wlanBegin() {
  startedAt = triedAt = millis();
  WiFi.onEvent(onAddress, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.onEvent(onDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  if (!settings.wifiSsid.isEmpty()) WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
}

bool wlanConnected() {
  if (WiFi.status() == WL_CONNECTED) {
    triedAt = millis();
    return true;
  }
  if (!settings.wifiSsid.isEmpty() && millis() - triedAt > RETRY_MS) {
    triedAt = millis();
    WiFi.reconnect();
  }
  return false;
}

bool wlanGaveUp() { return settings.wifiSsid.isEmpty() || millis() - startedAt > CONNECT_TIMEOUT_MS; }

String wlanProblem() {
  if (settings.wifiSsid.isEmpty()) {
    return "No network is set.\n\nEnter wifi_ssid and wifi_password in config.txt on the SD card, then restart.";
  }
  const String network = "Network: " + settings.wifiSsid + "\n\n";
  switch (lastReason) {
    case 0:
      return network + "The network gave no address. Check the router.";
    case WIFI_REASON_NO_AP_FOUND:
      return network + "Network not found. Check wifi_ssid in config.txt: upper and lower case matter. "
                       "Only 2.4 GHz works. The router may also be too far away.";
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
      return network + "Login failed. Check wifi_password in config.txt.";
    default:
      return network + "Connection failed. Check the router and config.txt.\n\nReason: " +
             WiFi.disconnectReasonName(wifi_err_reason_t(lastReason));
  }
}
