#ifndef NET_H
#define NET_H

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>
#include <functional>
#include <vector>

#include "config.h"

struct NetInfo {
  String ssid;
  int rssi = 0;
  bool secured = false;
};

class NetworkManager {
 public:
  enum class State { Setup, Connecting, Connected };
  using StateCallback = std::function<void(State)>;
  using MessageCallback = std::function<void(const String&)>;
  using BinaryCallback = std::function<void(uint8_t clientNum, uint8_t* data, size_t length)>;
  using WsEventCallback = std::function<void(int clientCount)>;

  NetworkManager();

  // Регистрирует HTTP-маршруты и либо подключается к сохранённой сети,
  // либо поднимает точку доступа с веб-порталом настройки.
  void begin(StateCallback onStateChange, MessageCallback onMessage,
             BinaryCallback onBinary = {}, WsEventCallback onWsEvent = {});
  void loop();

  State state() const { return state_; }
  String statusText() const { return message_; }
  String connectingSsid() const { return pendingSsid_; }
  String apSsid() const { return apSsid_; }
  String apPassword() const { return apPass_; }
  String ipAddress() const;
  int clientCount();

  // Рассылка текстового сообщения всем WS-клиентам (acked для sprite-загрузок).
  String monitorSnapshot = "{\"metrics\":[]}";
  void sendWsText(const String& text);

  // Применяет POSIX-имя часового пояса и перезапускает NTP. Пустое значение = UTC0.
  void applyTimeZone(const String& tz);

 private:
  void generateApPassword();
  void enterSetup(const String& error = String());
  void startStation(const String& ssid, const String& pass);
  void startConnect(const String& ssid, const String& pass);
  void finishConnect();
  void stopAp();
  void startServers();
  void stopServers();
  void setState(State state);

  void handleRoot();
  void handleWifiPage();
  void handleUiPage();
  void handleUiConfig();
  void handleSpriteRaw();
  void handleScan();
  void handleConnect();
  void handleStatus();
  void handleForget();
  void handleWebSocket(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

  WebSocketsServer webSocket_;
  WebServer http_;
  DNSServer dns_;
  Preferences prefs_;
  std::vector<NetInfo> nets_;

  StateCallback onStateChange_;
  MessageCallback onMessage_;
  BinaryCallback onBinary_;
  WsEventCallback onWsEvent_;

  State state_ = State::Setup;
  String message_;
  String pendingSsid_;
  String pendingPass_;
  String apSsid_ = WIFI_AP_SSID;
  String apPass_;

  uint32_t connectStart_ = 0;
  uint32_t lostSince_ = 0;
  uint32_t apShutdownAt_ = 0;
  bool connecting_ = false;
  bool dnsRunning_ = false;
  bool apRunning_ = false;
  bool serversRunning_ = false;
  bool httpRunning_ = false;
  bool scanRunning_ = false;
};

#endif
