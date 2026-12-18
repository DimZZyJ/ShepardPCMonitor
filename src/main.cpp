#include <Arduino.h>
#include <TFT_eSPI.h>
#include <vector>

#include "config.h"
#include "font_render.h"
#include "net.h"
#include "ui.h"

namespace {

enum class Screen { Setup, Connecting, Display };

struct DisplayLine {
  String text;
  uint16_t color;
  uint8_t scale;
  DisplayLine(const String& t, uint16_t c, uint8_t s) : text(t), color(c), scale(s) {}
};

struct DisplayMessage {
  String text;
  uint16_t color;
  uint8_t scale;
  DisplayMessage(const String& t, uint16_t c, uint8_t s) : text(t), color(c), scale(s) {}
};

void appendUtf8(String& out, uint16_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

int findJsonKey(const String& json, const char* key) {
  const String needle = String("\"") + key + "\"";
  return json.indexOf(needle);
}

String jsonString(const String& json, const char* key, bool& found) {
  found = false;
  int pos = findJsonKey(json, key);
  if (pos < 0) return "";
  pos += static_cast<int>(String(key).length()) + 2;
  pos = json.indexOf(':', pos);
  if (pos < 0) return "";
  pos++;
  while (pos < json.length() && isspace(json[pos])) pos++;
  if (pos >= json.length() || json[pos] != '"') return "";
  pos++;

  String result;
  while (pos < json.length()) {
    const char c = json[pos++];
    if (c == '"') {
      found = true;
      break;
    }
    if (c == '\\' && pos < json.length()) {
      const char esc = json[pos++];
      if (esc == 'n') result += '\n';
      else if (esc == 't') result += '\t';
      else if (esc == 'r') result += '\r';
      else if (esc == 'u' && pos + 3 < json.length()) {
        uint16_t cp = 0;
        bool ok = true;
        for (int i = 0; i < 4; i++) {
          const int d = hexDigit(json[pos + i]);
          if (d < 0) { ok = false; break; }
          cp = static_cast<uint16_t>((cp << 4) | d);
        }
        if (ok) {
          pos += 4;
          appendUtf8(result, cp);
        }
      } else {
        result += esc;
      }
    } else {
      result += c;
    }
  }
  return result;
}

bool jsonBool(const String& json, const char* key, bool& found) {
  found = false;
  int pos = findJsonKey(json, key);
  if (pos < 0) return false;
  pos = json.indexOf(':', pos + static_cast<int>(String(key).length()) + 2);
  if (pos < 0) return false;
  pos++;
  while (pos < json.length() && isspace(json[pos])) pos++;
  if (json.substring(pos, pos + 4) == "true") {
    found = true;
    return true;
  }
  if (json.substring(pos, pos + 5) == "false") {
    found = true;
    return false;
  }
  return false;
}

int jsonInt(const String& json, const char* key, bool& found) {
  found = false;
  int pos = findJsonKey(json, key);
  if (pos < 0) return 0;
  pos = json.indexOf(':', pos + static_cast<int>(String(key).length()) + 2);
  if (pos < 0) return 0;
  pos++;
  while (pos < json.length() && isspace(json[pos])) pos++;
  int value = 0;
  int sign = 1;
  if (pos < json.length() && json[pos] == '-') { sign = -1; pos++; }
  bool any = false;
  while (pos < json.length() && isdigit(json[pos])) {
    value = value * 10 + (json[pos] - '0');
    pos++;
    any = true;
  }
  if (!any) return 0;
  found = true;
  return value * sign;
}

uint16_t parseColor(const String& value, uint16_t fallback) {
  if (value.length() != 7 || value[0] != '#') return fallback;
  int r = 0, g = 0, b = 0;
  for (int i = 0; i < 3; i++) {
    const int h1 = hexDigit(value[1 + i * 2]);
    const int h2 = hexDigit(value[2 + i * 2]);
    if (h1 < 0 || h2 < 0) return fallback;
    if (i == 0) r = (h1 << 4) | h2;
    else if (i == 1) g = (h1 << 4) | h2;
    else b = (h1 << 4) | h2;
  }
  return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

class App {
 public:
  App() : tft_(), ui_(tft_), net_() {}

  void setup() {
    Serial.begin(115200);
    Serial.println("[BOOT] setup start");
    tft_.init();
    tft_.setRotation(1);  // горизонтальная ориентация: 320x240
    tft_.fillScreen(COL_BG);
    Serial.printf("[TFT] init done size=%dx%d\n", tft_.width(), tft_.height());
    tft_.fillRect(0, 0, 16, 16, TFT_RED);
    const uint16_t readback = tft_.readPixel(8, 8);
    Serial.printf("[TFT] readback=0x%04X (expect 0xF800)\n", readback);
    tft_.fillScreen(COL_BG);

    net_.begin([this](NetworkManager::State state) { onStateChange(state); },
               [this](const String& text) { handleIncoming(text); });
  }

  void loop() {
    net_.loop();

    if (screen_ == Screen::Connecting) {
      drawConnectingDots();
    } else if (screen_ == Screen::Display && millis() - lastStatus_ > 1000) {
      lastStatus_ = millis();
      drawDisplayHeader();
    }
  }

 private:
  TFT_eSPI tft_;
  UI ui_;
  NetworkManager net_;

  Screen screen_ = Screen::Setup;
  uint32_t lastStatus_ = 0;
  uint32_t dotsTime_ = 0;

  uint16_t textColor_ = COL_TEXT;
  uint8_t textScale_ = 1;
  std::vector<DisplayMessage> messages_;
  std::vector<DisplayLine> lines_;

  void onStateChange(NetworkManager::State state) {
    switch (state) {
      case NetworkManager::State::Setup:
        screen_ = Screen::Setup;
        messages_.clear();
        lines_.clear();
        showSetup();
        break;

      case NetworkManager::State::Connecting:
        screen_ = Screen::Connecting;
        dotsTime_ = millis();
        showConnecting();
        break;

      case NetworkManager::State::Connected:
        screen_ = Screen::Display;
        messages_.clear();
        lines_.clear();
        textColor_ = COL_TEXT;
        textScale_ = 1;
        addMessage("Shepard Display ready", COL_ACCENT, 1);
        addMessage("IP: " + net_.ipAddress(), COL_TEXT, 1);
        showDisplay();
        break;
    }
  }

  void showSetup() {
    ui_.clear();
    ui_.header("Wi-Fi настройка");

    // Левая колонка: как подключиться к точке доступа.
    ui_.text(6, 32, "1. Подключитесь", COL_DIM);
    ui_.text(6, 48, "   к точке доступа", COL_DIM);
    ui_.text(6, 68, "SSID:", COL_DIM);
    ui_.textBg(46, 68, fontEllipsize(net_.apSsid(), 12) + "   ", COL_ACCENT, COL_BG);
    ui_.text(6, 88, "Пароль:", COL_DIM);
    ui_.textBg(66, 88, net_.apPassword() + "   ", COL_WARN, COL_BG);
    ui_.text(6, 112, "2. Откройте в", COL_DIM);
    ui_.text(6, 128, "   браузере:", COL_DIM);
    ui_.textBg(6, 148, "http://" + net_.ipAddress() + "/ ", COL_ACCENT, COL_BG);

    tft_.drawFastVLine(170, 28, 204, COL_PANEL2);

    // Правая колонка: выбор сети и статус.
    const int rx = 178;
    ui_.text(rx, 32, "3. Выберите сеть", COL_DIM);
    ui_.text(rx, 48, "   и введите", COL_DIM);
    ui_.text(rx, 64, "   её пароль", COL_DIM);
    ui_.text(rx, 92, "Статус:", COL_DIM);

    const String error = net_.statusText();
    int y = 110;
    if (error.length()) {
      for (const String& line : fontWrap(error, 17)) {
        if (y > 204) break;
        ui_.text(rx, y, line, COL_ERR);
        y += 16;
      }
    } else {
      ui_.text(rx, y, "Ожидание", COL_DIM);
      ui_.text(rx, y + 16, "подключения...", COL_DIM);
      ui_.text(rx, y + 46, "Пароль точки", COL_DIM);
      ui_.text(rx, y + 62, "доступа", COL_DIM);
      ui_.text(rx, y + 78, "случайный", COL_DIM);
      ui_.text(rx, y + 94, "каждый раз.", COL_DIM);
    }
  }

  void showConnecting() {
    ui_.clear();
    ui_.header("Wi-Fi");
    ui_.centeredText(SCREEN_W / 2, 56, "Подключение к", COL_DIM);
    ui_.centeredText(SCREEN_W / 2, 84, fontEllipsize(net_.connectingSsid(), 36), COL_ACCENT);
    ui_.text(8, 196, "Если подключение не удастся,", COL_DIM);
    ui_.text(8, 212, "откроется веб-портал", COL_DIM);
    dotsTime_ = millis();
  }

  void drawConnectingDots() {
    if (millis() - dotsTime_ < 400) return;
    dotsTime_ = millis();
    const int n = static_cast<int>((millis() / 400) % 4);
    String dots;
    for (int i = 0; i < n; i++) dots += ".";
    dots += "   ";
    ui_.textBg(SCREEN_W / 2 - fontTextWidth(dots) / 2, 116,
               dots, COL_ACCENT, COL_BG);
  }

  void showDisplay() {
    ui_.clear();
    drawDisplayHeader();
    drawBody();
  }

  void drawDisplayHeader() {
    tft_.fillRect(0, 0, SCREEN_W, MAIN_HEADER_H, COL_PANEL);
    ui_.text(4, 2, "Shepard Display", COL_ACCENT);
    ui_.text(4, 18, "IP: " + net_.ipAddress(), COL_TEXT);
    ui_.text(4, 34, "WS :81  Clients: " + String(net_.clientCount()), COL_DIM);
  }

  void rebuildLines() {
    lines_.clear();
    for (const auto& message : messages_) {
      const int maxGlyphs = (SCREEN_W - 4) / (FONT_CHAR_W * message.scale);
      const auto wrapped = fontWrap(message.text, maxGlyphs);
      for (const auto& line : wrapped) {
        lines_.push_back(DisplayLine(line, message.color, message.scale));
      }
    }
    while (lines_.size() > 160) lines_.erase(lines_.begin());
  }

  void addMessage(const String& text, uint16_t color, uint8_t scale) {
    if (!text.length()) return;
    messages_.push_back(DisplayMessage(text, color, scale));
    while (messages_.size() > 80) messages_.erase(messages_.begin());
    rebuildLines();
    if (screen_ == Screen::Display) drawBody();
  }

  void drawBody() {
    tft_.fillRect(0, MAIN_HEADER_H, SCREEN_W, SCREEN_H - MAIN_HEADER_H, COL_BG);
    int bottom = SCREEN_H - 2;
    for (int i = static_cast<int>(lines_.size()) - 1; i >= 0; i--) {
      const DisplayLine& line = lines_[i];
      const int height = FONT_CHAR_H * line.scale;
      const int top = bottom - height;
      if (top < MAIN_HEADER_H) break;
      fontDrawText(tft_, 2, top, line.text, line.color, line.scale);
      bottom = top;
    }
  }

  void handleIncoming(const String& payload) {
    if (payload.length() >= 2 && payload[0] == '{' && payload[payload.length() - 1] == '}') {
      bool found = false;
      const bool clear = jsonBool(payload, "clear", found);
      const String text = jsonString(payload, "text", found);
      const String color = jsonString(payload, "color", found);
      bool fontFound = false;
      const int fontValue = jsonInt(payload, "font", fontFound);

      if (clear) {
        messages_.clear();
        lines_.clear();
      }
      if (color.length()) textColor_ = parseColor(color, textColor_);
      if (fontFound) {
        textScale_ = (fontValue >= 1 && fontValue <= 2) ? static_cast<uint8_t>(fontValue) : 1;
      }
      if (text.length()) addMessage(text, textColor_, textScale_);
      else if ((clear || color.length() || fontFound) && screen_ == Screen::Display) drawBody();
      return;
    }
    addMessage(payload, textColor_, textScale_);
  }
};

App app;

}  // namespace

void setup() {
  app.setup();
}

void loop() {
  app.loop();
}
