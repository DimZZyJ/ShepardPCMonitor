#include <Arduino.h>
#include <TFT_eSPI.h>
#include <vector>

#include "config.h"
#include "font_render.h"
#include "json_lite.h"
#include "monitor.h"
#include "net.h"
#include "ui.h"

namespace {

enum class Screen { Setup, Connecting, Display, Monitor };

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

// Разбор JSON вынесен в json_lite.* и используется и текстовыми командами,
// и режимом монитора производительности.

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
    } else if ((screen_ == Screen::Display || screen_ == Screen::Monitor) &&
               millis() - lastStatus_ > 1000) {
      lastStatus_ = millis();
      if (screen_ == Screen::Monitor) drawMonitorHeader();
      else drawDisplayHeader();
    }
  }

 private:
  TFT_eSPI tft_;
  UI ui_;
  NetworkManager net_;
  MonitorMode monitor_;

  Screen screen_ = Screen::Setup;
  uint32_t lastStatus_ = 0;
  uint32_t dotsTime_ = 0;

  // Кэш текстов шапки: перерисовываем её только когда содержимое изменилось,
  // иначе каждую секунду на экране мелькает полоса 320x35.
  String headerLine1_;
  String headerLine2_;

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
        monitor_.clear();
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
        monitor_.clear();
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
    headerLine1_ = headerLine2_ = "";
    drawDisplayHeader();
    drawBody();
  }

  void drawDisplayHeader() {
    const String line1 = "IP: " + net_.ipAddress();
    const String line2 = "WS :81  Clients: " + String(net_.clientCount());
    if (line1 == headerLine1_ && line2 == headerLine2_) return;
    headerLine1_ = line1;
    headerLine2_ = line2;
    tft_.fillRect(0, 0, SCREEN_W, MAIN_HEADER_H, COL_PANEL);
    ui_.text(4, 2, line1, COL_TEXT);
    ui_.text(4, 18, line2, COL_DIM);
  }

  void switchToDisplay() {
    if (screen_ == Screen::Display) return;
    screen_ = Screen::Display;
    showDisplay();
  }

  void showMonitor() {
    ui_.clear();
    headerLine1_ = headerLine2_ = "";
    monitor_.invalidate();
    drawMonitorHeader();
    monitor_.drawBody(tft_, ui_);
  }

  void drawMonitorHeader() {
    const String line1 = "PC Monitor";
    const String line2 = "IP: " + net_.ipAddress() + "  WS: " + String(net_.clientCount());
    if (line1 == headerLine1_ && line2 == headerLine2_) return;
    headerLine1_ = line1;
    headerLine2_ = line2;
    tft_.fillRect(0, 0, SCREEN_W, MAIN_HEADER_H, COL_PANEL);
    ui_.text(4, 2, line1, COL_ACCENT);
    ui_.text(4, 18, line2, COL_DIM);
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
    const bool isJson = payload.length() >= 2 && payload[0] == '{' &&
                        payload[payload.length() - 1] == '}';
    if (!isJson) {
      switchToDisplay();
      addMessage(payload, textColor_, textScale_);
      return;
    }

    bool modeFound = false;
    const String mode = jsonString(payload, "mode", modeFound);

    if (modeFound && mode == "monitor") {
      bool configFound = false;
      const String config = jsonObject(payload, "config", configFound);
      if (configFound) {
        if (monitor_.applyConfig(config)) {
          screen_ = Screen::Monitor;
          showMonitor();
        } else {
          switchToDisplay();
        }
        return;
      }

      bool valuesFound = false;
      const String values = jsonObject(payload, "values", valuesFound);
      if (valuesFound) {
        if (monitor_.applyValues(values) && screen_ == Screen::Monitor) {
          monitor_.drawBody(tft_, ui_);
        }
        return;
      }

      if (screen_ != Screen::Monitor) {
        screen_ = Screen::Monitor;
        showMonitor();
      }
      return;
    }

    if (modeFound && mode == "display") {
      switchToDisplay();
      return;
    }

    // Текстовые команды всегда возвращают экран в текстовый режим.
    switchToDisplay();
    bool clearFound = false;
    const bool clear = jsonBool(payload, "clear", clearFound);
    bool colorFound = false;
    const String color = jsonString(payload, "color", colorFound);
    bool fontFound = false;
    const int fontValue = jsonInt(payload, "font", fontFound);
    bool textFound = false;
    const String text = jsonString(payload, "text", textFound);

    if (clear) {
      messages_.clear();
      lines_.clear();
    }
    if (colorFound && color.length()) textColor_ = parseColor(color, textColor_);
    if (fontFound) {
      textScale_ = (fontValue >= 1 && fontValue <= 2) ? static_cast<uint8_t>(fontValue) : 1;
    }
    if (textFound && text.length()) addMessage(text, textColor_, textScale_);
    else if (clear || colorFound || fontFound) drawBody();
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
