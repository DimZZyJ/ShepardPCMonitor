#include "net.h"
#include "config.h"
#include <algorithm>
#include <esp_system.h>
#include <esp_wifi.h>

namespace {

const char CONTROL_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Shepard Display</title>
<style>
body{font-family:sans-serif;background:#12151c;color:#e8eef7;margin:0;padding:16px}
h1{font-size:18px;color:#4fd6ff;margin:0 0 4px}
#state{font-size:13px;color:#91a0b5;margin-bottom:14px}
textarea{width:100%;height:110px;box-sizing:border-box;background:#1d2430;color:#e8eef7;
 border:1px solid #33405a;border-radius:6px;padding:10px;font-size:15px}
.row{display:flex;gap:8px;margin-top:10px;flex-wrap:wrap}
button,a.btn{background:#2563a6;color:#fff;border:0;border-radius:6px;padding:10px 14px;
 cursor:pointer;text-decoration:none;font-size:14px}
button.secondary,a.btn.secondary{background:#394356}
label.color{display:flex;align-items:center;gap:8px;font-size:14px;color:#91a0b5;
 background:#394356;border-radius:6px;padding:0 14px;cursor:pointer}
input[type=color]{width:40px;height:34px;padding:0;border:1px solid #33405a;border-radius:4px;
 background:none;cursor:pointer}
</style>
</head>
<body>
<h1>Shepard Display</h1>
<div id="state">Соединение...</div>
<textarea id="msg" placeholder="Введите текст и нажмите «Отправить»"></textarea>
<div class="row">
  <button onclick="send()">Отправить</button>
  <button class="secondary" onclick="sendCmd(JSON.stringify({clear:true}))">Очистить</button>
  <label class="color">Цвет текста <input type="color" id="color" value="#ffffff"></label>
  <a class="btn secondary" href="/wifi">Wi-Fi</a>
</div>
<script>
const state = document.getElementById('state');
const msg = document.getElementById('msg');
const ws = new WebSocket('ws://' + location.hostname + ':81/');
ws.onopen = () => state.textContent = 'Подключено к ' + location.hostname;
ws.onclose = () => state.textContent = 'Нет соединения';
ws.onerror = () => state.textContent = 'Ошибка WebSocket';
function sendCmd(s){ if (ws.readyState === 1) ws.send(s); }
document.getElementById('color').addEventListener('change', e => {
  sendCmd(JSON.stringify({color: e.target.value}));
  msg.style.color = e.target.value;
});
function send(){
  const text = msg.value;
  if (!text) return;
  sendCmd(JSON.stringify({text: text}));
  msg.select();
}
msg.addEventListener('keydown', e => {
  if (e.ctrlKey && e.key === 'Enter') send();
});
</script>
</body>
</html>
)HTML";

const char SETUP_PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wi-Fi — Shepard Display</title>
<style>
body{font-family:sans-serif;background:#12151c;color:#e8eef7;margin:0;padding:16px;max-width:520px}
h1{font-size:18px;color:#4fd6ff;margin:0 0 2px}
h2{font-size:15px;color:#91a0b5;font-weight:normal;margin:0 0 14px}
.card{background:#1a202b;border:1px solid #2c374a;border-radius:8px;padding:12px;margin-bottom:12px}
.status{font-size:13px;color:#b8c6da;margin-bottom:12px;min-height:18px}
.status.ok{color:#5ce08a}.status.err{color:#ff7b72}
button{background:#2563a6;color:#fff;border:0;border-radius:6px;padding:10px 14px;
 cursor:pointer;font-size:14px}
button.secondary{background:#394356}
label{display:block;font-size:13px;color:#91a0b5;margin:10px 0 4px}
input{width:100%;box-sizing:border-box;background:#121722;color:#e8eef7;border:1px solid #33405a;
 border-radius:6px;padding:10px;font-size:15px}
.checkbox{display:flex;align-items:center;gap:8px;margin:8px 0}
.checkbox input{width:auto}
#nets{display:flex;flex-direction:column;gap:6px;margin-top:10px}
button.net{background:#232c3a;text-align:left;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
button.net.sel{background:#2563a6}
.hint{font-size:12px;color:#71829a;line-height:1.5}
a{color:#4fd6ff}
</style>
</head>
<body>
<h1>Shepard Display</h1>
<h2>Настройка Wi-Fi</h2>
<div id="status" class="status">Загрузка...</div>

<div class="card">
  <button id="rescan" class="secondary" type="button">Обновить список сетей</button>
  <div id="nets"></div>
</div>

<div class="card">
  <label for="ssid">Сеть (SSID)</label>
  <input id="ssid" maxlength="32" autocomplete="off" placeholder="Выберите сеть или введите вручную">
  <label for="pass">Пароль</label>
  <input id="pass" type="password" maxlength="63" autocomplete="new-password">
  <div class="checkbox"><input id="show" type="checkbox"><span>Показать пароль</span></div>
  <div class="row">
    <button id="connectBtn" type="button">Подключиться</button>
    <button id="forgetBtn" class="secondary" type="button">Забыть сеть</button>
  </div>
</div>

<p class="hint">
  Для первой настройки подключитесь к точке доступа <b id="apSsid">Shepard-Setup</b>,
  затем откройте <b id="apIp">http://192.168.4.1/</b>.<br>
  После подключения устройство покажет новый IP на экране и останется доступно по
  <b>http://&lt;ip&gt;/</b>. Сменить сеть можно на этой же странице.
</p>

<script>
const $ = id => document.getElementById(id);
function setStatus(text, kind){ $('status').textContent = text; $('status').className = 'status ' + (kind || ''); }

async function scan(){
  setStatus('Сканирование сетей...');
  try {
    const r = await fetch('/scan');
    const data = await r.json();
    if (!Array.isArray(data)) {
      if (data.status === 'busy') { setStatus('Сейчас идёт подключение, попробуйте позже', 'err'); return; }
      setStatus('Сканирование сетей...');
      setTimeout(scan, 1200);
      return;
    }
    const nets = data;
    const list = $('nets');
    list.innerHTML = '';
    if (!nets.length) { setStatus('Сети не найдены. Введите SSID вручную.', 'err'); return; }
    nets.forEach(n => {
      const b = document.createElement('button');
      b.type = 'button'; b.className = 'net';
      b.textContent = (n.secured ? '[пасс] ' : '') + n.ssid + '  ' + n.rssi + ' dBm';
      b.onclick = () => {
        $('ssid').value = n.ssid;
        $('pass').value = '';
        list.querySelectorAll('button').forEach(x => x.classList.remove('sel'));
        b.classList.add('sel');
      };
      list.appendChild(b);
    });
    setStatus('Найдено сетей: ' + nets.length, 'ok');
  } catch (e) { setStatus('Не удалось просканировать сети', 'err'); }
}

async function connect(){
  const ssid = $('ssid').value.trim();
  if (!ssid) { setStatus('Выберите сеть или введите SSID', 'err'); return; }
  setStatus('Подключение к ' + ssid + '...');
  const body = new URLSearchParams();
  body.set('ssid', ssid);
  body.set('pass', $('pass').value);
  try {
    await fetch('/connect', {method: 'POST', body: body});
    setTimeout(poll, 800);
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

async function poll(){
  try {
    const s = await (await fetch('/status')).json();
    $('apSsid').textContent = s.ap;
    $('apIp').textContent = 'http://' + s.apIp + '/';
    if (s.state === 'connecting') { setTimeout(poll, 1200); return; }
    if (s.state === 'connected') {
      setStatus('Подключено! IP: ' + s.ip + ' — откройте http://' + s.ip + '/', 'ok');
      return;
    }
    if (s.message) setStatus(s.message, 'err');
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

async function forget(){
  if (!confirm('Забыть сохранённую сеть и включить точку доступа?')) return;
  try {
    await fetch('/forget', {method: 'POST'});
    setStatus('Сеть забыта, включена точка доступа Shepard-Setup', 'ok');
    setTimeout(scan, 1000);
  } catch (e) { setStatus('Нет связи с устройством', 'err'); }
}

$('show').onchange = e => { $('pass').type = e.target.checked ? 'text' : 'password'; };
$('rescan').onclick = scan;
$('connectBtn').onclick = connect;
$('forgetBtn').onclick = forget;
scan();
poll();
</script>
</body>
</html>
)HTML";

String jsonEscape(const String& value) {
  String out;
  out.reserve(value.length() + 4);
  for (int i = 0; i < value.length(); i++) {
    const char c = value[i];
    if (c == '"' || c == '\\') out += '\\';
    else if (c == '\n') { out += "\\n"; continue; }
    else if (c == '\r') { out += "\\r"; continue; }
    else if (c == '\t') { out += "\\t"; continue; }
    out += c;
  }
  return out;
}

}  // namespace

NetworkManager::NetworkManager() : webSocket_(WS_PORT), http_(HTTP_PORT) {}

void NetworkManager::generateApPassword() {
  static const char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  const size_t n = sizeof(kAlphabet) - 1;
  apPass_ = "";
  apPass_.reserve(WIFI_AP_PASS_LEN);
  // esp_random() даёт случайное число от аппаратного RNG ESP32.
  for (int i = 0; i < WIFI_AP_PASS_LEN; i++) {
    apPass_ += kAlphabet[esp_random() % n];
  }
}

void NetworkManager::begin(StateCallback onStateChange, MessageCallback onMessage) {
  onStateChange_ = std::move(onStateChange);
  onMessage_ = std::move(onMessage);

  http_.on("/", [this]() { handleRoot(); });
  http_.on("/wifi", [this]() { handleWifiPage(); });
  http_.on("/scan", [this]() { handleScan(); });
  http_.on("/connect", HTTP_POST, [this]() { handleConnect(); });
  http_.on("/status", [this]() { handleStatus(); });
  http_.on("/forget", HTTP_POST, [this]() { handleForget(); });
  http_.onNotFound([this]() {
    // Captive portal: любой неизвестный запрос ведёт на страницу настройки.
    if (state_ != State::Connected) handleWifiPage();
    else http_.send(404, "text/plain; charset=utf-8", "Not found");
  });

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);

  generateApPassword();

  prefs_.begin(PREFS_NS, true);
  const String ssid = prefs_.getString("ssid", "");
  const String pass = prefs_.getString("pass", "");
  prefs_.end();

  // Явно поднимаем Wi-Fi стек до любых сетевых операций.
  WiFi.mode(WIFI_STA);
  delay(100);
  WiFi.setSleep(false);

  // Имя устройства в списке клиентов роутера (DHCP Hostname).
  WiFi.setHostname(DEVICE_NAME);

  http_.begin();
  httpRunning_ = true;

  if (ssid.length()) {
    startStation(ssid, pass);
  } else {
    enterSetup();
  }
}

void NetworkManager::startStation(const String& ssid, const String& pass) {
  WiFi.mode(WIFI_STA);
  delay(50);
  WiFi.setSleep(false);
  startConnect(ssid, pass);
}

void NetworkManager::startConnect(const String& ssid, const String& pass) {
  pendingSsid_ = ssid;
  pendingPass_ = pass;
  connectStart_ = millis();
  connecting_ = true;
  lostSince_ = 0;
  message_ = "Подключение к " + ssid;

  // При попытке подключения из портала оставляем AP поднятым (AP_STA),
  // чтобы страница не пропадала. При старте со сохранёнными данными AP ещё нет.
  if (apRunning_) {
    WiFi.mode(WIFI_AP_STA);
  } else {
    WiFi.mode(WIFI_STA);
  }
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  WiFi.begin(ssid.c_str(), pass.c_str());
  setState(State::Connecting);
}

void NetworkManager::enterSetup(const String& error) {
  connecting_ = false;
  stopServers();
  stopAp();

  if (!apPass_.length()) generateApPassword();

  // Не используем disconnect(true) — на части ядер это выключает WiFi/стек и
  // приводит к assert в tcpip. Просто переключаем режим.
  WiFi.mode(WIFI_AP);
  delay(100);
  WiFi.setSleep(false);

  const bool ok = WiFi.softAP(apSsid_.c_str(), apPass_.c_str(), 1, 0, 4);
  delay(150);  // дать softAP стабилизироваться до старта DNS/HTTP-обработки
  if (!ok) {
    Serial.println(F("[WiFi] Ошибка запуска точки доступа"));
  }

  const IPAddress apIp = WiFi.softAPIP();
  dns_.start(53, "*", apIp);
  dnsRunning_ = true;
  apRunning_ = true;
  apShutdownAt_ = 0;
  message_ = error;
  setState(State::Setup);
  Serial.printf("[WiFi] Режим настройки: SSID=%s PASS=%s URL=http://%s/\n",
                apSsid_.c_str(), apPass_.c_str(), apIp.toString().c_str());
}

void NetworkManager::finishConnect() {
  connecting_ = false;
  prefs_.begin(PREFS_NS, false);
  prefs_.putString("ssid", pendingSsid_);
  prefs_.putString("pass", pendingPass_);
  prefs_.end();

  // Небольшая задержка перед выключением AP: веб-страница успевает показать новый IP.
  apShutdownAt_ = apRunning_ ? (millis() + AP_SHUTDOWN_DELAY_MS) : 0;
  if (dnsRunning_) {
    dns_.stop();
    dnsRunning_ = false;
  }

  startServers();
  message_ = "";
  setState(State::Connected);
  Serial.print(F("[WiFi] Подключено: "));
  Serial.println(WiFi.SSID());
  Serial.print(F("[WiFi] IP: "));
  Serial.println(WiFi.localIP());
}

void NetworkManager::stopAp() {
  if (dnsRunning_) {
    dns_.stop();
    dnsRunning_ = false;
  }
  if (apRunning_) {
    WiFi.softAPdisconnect(true);
    apRunning_ = false;
  }
  apShutdownAt_ = 0;
}

void NetworkManager::startServers() {
  if (serversRunning_) return;
  webSocket_.begin();
  webSocket_.onEvent([this](uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    handleWebSocket(num, type, payload, length);
  });
  serversRunning_ = true;
  Serial.printf("[WS] ws://%s:%u/\n", WiFi.localIP().toString().c_str(), WS_PORT);
}

void NetworkManager::stopServers() {
  if (!serversRunning_) return;
  webSocket_.close();
  serversRunning_ = false;
}

void NetworkManager::setState(State state) {
  state_ = state;
  if (onStateChange_) onStateChange_(state);
}

void NetworkManager::loop() {
  // В режиме настройки показываем стабильный экран и обслуживаем только HTTP/DNS,
  // чтобы не было мерцания/перерисовок и лишней нагрузки.
  if (state_ == State::Setup && !connecting_) {
    if (dnsRunning_) dns_.processNextRequest();
    if (httpRunning_) http_.handleClient();
    delay(2);
    return;
  }

  if (dnsRunning_) dns_.processNextRequest();
  if (httpRunning_) http_.handleClient();
  if (serversRunning_) webSocket_.loop();

  if (apShutdownAt_ && millis() >= apShutdownAt_) {
    stopAp();
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    Serial.println(F("[WiFi] Точка доступа выключена"));
  }

  if (connecting_) {
    if (WiFi.status() == WL_CONNECTED) {
      finishConnect();
    } else if (millis() - connectStart_ > WIFI_TIMEOUT_MS) {
      WiFi.disconnect(false, false);
      delay(100);
      enterSetup("Не удалось подключиться к " + pendingSsid_ + ". Проверьте пароль.");
    }
    return;
  }

  if (state_ == State::Connected && WiFi.status() != WL_CONNECTED) {
    if (lostSince_ == 0) lostSince_ = millis();
    else if (millis() - lostSince_ > 4000) enterSetup("Wi-Fi соединение потеряно");
  } else {
    lostSince_ = 0;
  }
}

String NetworkManager::ipAddress() const {
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
  return apRunning_ ? WiFi.softAPIP().toString() : String("нет сети");
}

int NetworkManager::clientCount() {
  return serversRunning_ ? webSocket_.connectedClients() : 0;
}

void NetworkManager::handleRoot() {
  if (state_ == State::Connected) {
    http_.send_P(200, "text/html; charset=utf-8", CONTROL_PAGE);
  } else {
    http_.send_P(200, "text/html; charset=utf-8", SETUP_PAGE);
  }
}

void NetworkManager::handleWifiPage() {
  http_.send_P(200, "text/html; charset=utf-8", SETUP_PAGE);
}

void NetworkManager::handleScan() {
  // Неблокирующее сканирование: первый запрос запускает scan, последующие опрашивают результат.
  if (connecting_) {
    http_.send(200, "application/json; charset=utf-8", "{\"status\":\"busy\"}");
    return;
  }

  const int16_t state = WiFi.scanComplete();
  if (state == WIFI_SCAN_RUNNING) {
    http_.send(200, "application/json; charset=utf-8", "{\"status\":\"scanning\"}");
    return;
  }

  if (state >= 0) {
    nets_.clear();
    nets_.reserve(state);
    for (int i = 0; i < state; i++) {
      NetInfo info;
      info.ssid = WiFi.SSID(i);
      info.rssi = WiFi.RSSI(i);
      info.secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
      if (info.ssid.length()) nets_.push_back(info);
    }
    std::sort(nets_.begin(), nets_.end(),
              [](const NetInfo& a, const NetInfo& b) { return a.rssi > b.rssi; });
    WiFi.scanDelete();
    scanRunning_ = false;

    String json = "[";
    for (size_t i = 0; i < nets_.size(); i++) {
      if (i) json += ',';
      json += "{\"ssid\":\"" + jsonEscape(nets_[i].ssid) + "\",\"rssi\":" +
              String(nets_[i].rssi) + ",\"secured\":" +
              (nets_[i].secured ? "true" : "false") + "}";
    }
    json += ']';
    http_.send(200, "application/json; charset=utf-8", json);
    return;
  }

  // Нет активного сканирования и нет готового результата — запускаем.
  nets_.clear();
  if (apRunning_) WiFi.mode(WIFI_AP_STA);
  WiFi.scanNetworks(/*async=*/true, /*hidden=*/true);
  scanRunning_ = true;
  http_.send(200, "application/json; charset=utf-8", "{\"status\":\"scanning\"}");
}

void NetworkManager::handleConnect() {
  if (!http_.hasArg("ssid")) {
    http_.send(400, "application/json; charset=utf-8", "{\"error\":\"no ssid\"}");
    return;
  }
  String ssid = http_.arg("ssid");
  ssid.trim();
  if (!ssid.length() || ssid.length() > APP_MAX_SSID_LEN) {
    http_.send(400, "application/json; charset=utf-8", "{\"error\":\"bad ssid\"}");
    return;
  }
  String pass = http_.hasArg("pass") ? http_.arg("pass") : String("");
  if (pass.length() > APP_MAX_PASS_LEN) pass = pass.substring(0, APP_MAX_PASS_LEN);

  Serial.printf("[WiFi] Запрос на подключение: %s\n", ssid.c_str());
  startConnect(ssid, pass);
  http_.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void NetworkManager::handleStatus() {
  const char* stateStr = state_ == State::Connected   ? "connected"
                         : state_ == State::Connecting ? "connecting"
                                                       : "setup";
  const String apIp = apRunning_ ? WiFi.softAPIP().toString() : String("192.168.4.1");
  const String json = "{\"state\":\"" + String(stateStr) + "\",\"message\":\"" +
                      jsonEscape(message_) + "\",\"ssid\":\"" +
                      jsonEscape(state_ == State::Connecting ? pendingSsid_ : WiFi.SSID()) +
                      "\",\"ip\":\"" + ipAddress() + "\",\"ap\":\"" +
                      jsonEscape(apSsid_) + "\",\"apIp\":\"" + apIp + "\"}";
  http_.send(200, "application/json; charset=utf-8", json);
}

void NetworkManager::handleForget() {
  prefs_.begin(PREFS_NS, false);
  prefs_.putString("ssid", "");
  prefs_.putString("pass", "");
  prefs_.end();

  http_.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
  enterSetup("Сеть забыта. Подключитесь к точке доступа Shepard-Setup.");
}

void NetworkManager::handleWebSocket(uint8_t num, WStype_t type, uint8_t* payload,
                                     size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      const IPAddress ip = webSocket_.remoteIP(num);
      Serial.printf("[WS] Клиент %u подключился с %u.%u.%u.%u\n", num, ip[0], ip[1], ip[2], ip[3]);
      webSocket_.sendTXT(num, "connected");
      break;
    }
    case WStype_TEXT: {
      String text;
      text.reserve(length);
      for (size_t i = 0; i < length; i++) text += static_cast<char>(payload[i]);
      if (onMessage_) onMessage_(text);
      break;
    }
    case WStype_DISCONNECTED:
      Serial.printf("[WS] Клиент %u отключился\n", num);
      break;
    default:
      break;
  }
}
