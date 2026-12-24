#include <Arduino.h>
#include <TFT_eSPI.h>
#include <vector>

#include "config.h"
#include "font_render.h"
#include "json_lite.h"
#include "monitor.h"
#include "net.h"
#include "sprites.h"
#include "ui.h"
#include "ui_settings.h"
#include <time.h>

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
    tft_.setRotation(1);  // базовая горизонтальная ориентация: 320x240
    tft_.fillScreen(COL_BG);
    Serial.printf("[TFT] init done size=%dx%d\n", tft_.width(), tft_.height());
    tft_.fillRect(0, 0, 16, 16, TFT_RED);
    const uint16_t readback = tft_.readPixel(8, 8);
    Serial.printf("[TFT] readback=0x%04X (expect 0xF800)\n", readback);
    tft_.fillScreen(COL_BG);

    sprites.begin();
    ui_settings().loadNvs();
    ui_apply_rotation(tft_);  // ориентация из NVS до первой отрисовки экранов

    net_.begin([this](NetworkManager::State state) { onStateChange(state); },
               [this](const String& text) { handleIncoming(text); },
               [this](uint8_t, uint8_t* data, size_t len) { sprites.appendChunk(data, len); },
               [this](int clientCount) { onWsClientsChanged(clientCount); });
  }

  void loop() {
    net_.loop();
    sprites.tick();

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

  void onWsClientsChanged(int clientCount) {
    if (clientCount != 0) return;
    if (net_.state() != NetworkManager::State::Connected) return;
    if (screen_ != Screen::Display && screen_ != Screen::Monitor) return;
    showWsLost();
  }

  void showWsLost() {
    screen_ = Screen::Display;
    messages_.clear();
    lines_.clear();
    monitor_.clear();
    net_.monitorSnapshot = "{\"metrics\":[]}";
    textColor_ = ui_settings().dispFg;
    textScale_ = static_cast<uint8_t>(ui_settings().dispScale);
    messages_.push_back(DisplayMessage("Соединение потеряно", COL_WARN, 2));
    messages_.push_back(DisplayMessage("Ожидание подключения...", ui_settings().colDim, 1));
    messages_.push_back(DisplayMessage("IP: " + net_.ipAddress(), ui_settings().colText, 1));
    rebuildLines();
    showDisplay();
  }

  void onStateChange(NetworkManager::State state) {
    switch (state) {
      case NetworkManager::State::Setup:
        screen_ = Screen::Setup;
        messages_.clear();
        lines_.clear();
        monitor_.clear();
        net_.monitorSnapshot = "{\"metrics\":[]}";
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
        net_.monitorSnapshot = "{\"metrics\":[]}";
        textColor_ = ui_settings().dispFg;
        textScale_ = static_cast<uint8_t>(ui_settings().dispScale);
        addMessage("Shepard Display ready", ui_settings().colAccent, 1);
        addMessage("IP: " + net_.ipAddress(), ui_settings().colText, 1);
        showDisplay();
        break;
    }
  }

  void showSetup() {
    ui_.clear();
    ui_.header("Wi-Fi настройка");

    if (SCREEN_W >= 300) {
      // Альбом 320x240: две колонки — инструкция слева, статус справа.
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

      const int rx = 178;
      ui_.text(rx, 32, "3. Выберите сеть", COL_DIM);
      ui_.text(rx, 48, "   и введите", COL_DIM);
      ui_.text(rx, 64, "   её пароль", COL_DIM);
      ui_.text(rx, 92, "Статус:", COL_DIM);
      drawSetupStatus(rx, 110, 17);
    } else {
      // Портрет 240x320: одна колонка, шаги друг под другом.
      ui_.text(6, 32, "1. Подключитесь", COL_DIM);
      ui_.text(6, 48, "   к точке доступа", COL_DIM);
      ui_.text(6, 68, "SSID:", COL_DIM);
      ui_.textBg(46, 68, fontEllipsize(net_.apSsid(), 24) + "   ", COL_ACCENT, COL_BG);
      ui_.text(6, 88, "Пароль:", COL_DIM);
      ui_.textBg(66, 88, net_.apPassword() + "   ", COL_WARN, COL_BG);
      ui_.text(6, 112, "2. Откройте в", COL_DIM);
      ui_.text(6, 128, "   браузере:", COL_DIM);
      ui_.textBg(6, 148, "http://" + net_.ipAddress() + "/ ", COL_ACCENT, COL_BG);
      ui_.text(6, 172, "3. Выберите сеть", COL_DIM);
      ui_.text(6, 188, "   и введите её пароль", COL_DIM);
      ui_.text(6, 212, "Статус:", COL_DIM);
      drawSetupStatus(6, 230, 28);
    }
  }

  void drawSetupStatus(int x, int y, int maxGlyphs) {
    const String error = net_.statusText();
    if (error.length()) {
      for (const String& line : fontWrap(error, maxGlyphs)) {
        if (y > SCREEN_H - 16) break;
        ui_.text(x, y, line, COL_ERR);
        y += 16;
      }
      return;
    }
    struct Hint { int dy; const char* text; };
    static const Hint kHints[] = {
        {0, "Ожидание"},          {16, "подключения..."}, {46, "Пароль точки"},
        {62, "доступа"},          {78, "случайный"},      {94, "каждый раз."},
    };
    for (const Hint& h : kHints) {
      if (y + h.dy > SCREEN_H - 16) break;
      ui_.text(x, y + h.dy, h.text, COL_DIM);
    }
  }

  void showConnecting() {
    ui_.clear();
    ui_.header("Wi-Fi");
    const int maxGlyphs = (SCREEN_W - 12) / FONT_CHAR_W;
    ui_.centeredText(SCREEN_W / 2, 56, "Подключение к", COL_DIM);
    ui_.centeredText(SCREEN_W / 2, 84, fontEllipsize(net_.connectingSsid(), maxGlyphs), COL_ACCENT);
    ui_.text(8, SCREEN_H - 44, "Если подключение не удастся,", COL_DIM);
    ui_.text(8, SCREEN_H - 28, "откроется веб-портал", COL_DIM);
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
    rebuildLines();
    ui_.clear(ui_settings().colBg);
    headerLine1_ = headerLine2_ = "";
    drawDisplayHeader();
    drawBody();
  }

  // Служебные команды кастомизации: ui-настройки и загрузка спрайтов.
  // Возвращает true, если сообщение обработано как команда.
  bool handleUiCommand(const String& payload) {
    bool modeFound = false;
    const String mode = jsonString(payload, "mode", modeFound);
    if (!modeFound) return false;

    if (mode == "ui") {
      applyUiSettings(payload);
      return true;
    }
    if (mode == "sprite") {
      startSpriteUpload(payload);
      return true;
    }
    if (mode == "sprite_end") {
      String error;
      if (sprites.endUpload(error)) {
        // Фон/иконка меняются на живом экране — перерисовываем всё.
        headerLine1_ = headerLine2_ = "";
        monitor_.invalidate();
        if (screen_ == Screen::Monitor) showMonitor();
        else if (screen_ == Screen::Display) showDisplay();
        net_.sendWsText("{\"sprite\":\"ok\"}");
      } else {
        net_.sendWsText("{\"sprite\":\"error\",\"reason\":\"" + jsonEscape(error) + "\"}");
      }
      return true;
    }
    if (mode == "clear") {
      messages_.clear();
      lines_.clear();
      monitor_.clear();
      net_.monitorSnapshot = "{\"metrics\":[]}";
      showDisplay();
      return true;
    }
    return false;
  }

  void applyUiSettings(const String& payload) {
    bool found = false;
    if (jsonBool(payload, "reset", found) && found) {
      ui_settings().resetDefaults();
      ui_settings().clearNvs();
    } else {
      const String uiJson = jsonObject(payload, "ui", found);
      if (!found) return;
      ui_settings().applyFromJson(uiJson);
      ui_settings().saveNvs();
    }
    textColor_ = ui_settings().dispFg;
    textScale_ = static_cast<uint8_t>(ui_settings().dispScale);
    ui_apply_rotation(tft_);  // меняет SCREEN_W/SCREEN_H — ниже полный перерисов
    net_.applyTimeZone(ui_settings().timeZone);
    headerLine1_ = headerLine2_ = "";
    monitor_.invalidate();
    if (screen_ == Screen::Monitor) showMonitor();
    else if (screen_ == Screen::Display) showDisplay();
    else if (screen_ == Screen::Setup) showSetup();
    else if (screen_ == Screen::Connecting) showConnecting();
  }

  void startSpriteUpload(const String& payload) {
    bool found = false;
    const String kind = jsonString(payload, "kind", found);
    const int slot = jsonInt(payload, "slot", found);
    const int w = jsonInt(payload, "w", found);
    const int h = jsonInt(payload, "h", found);
    const uint32_t size = static_cast<uint32_t>(jsonNumber(payload, "size", found));
    String error;
    if (sprites.beginUpload(kind, slot, w, h, size, error)) {
      net_.sendWsText("{\"sprite\":\"ready\"}");
    } else {
      Serial.printf("[FS] Отказ в загрузке %s%d: %s\n", kind.c_str(), slot, error.c_str());
      net_.sendWsText("{\"sprite\":\"error\",\"reason\":\"" + jsonEscape(error) + "\"}");
    }
  }

  String currentTimeText() const {
    if (!ui_settings().showTime) return String("");
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 0)) return String("--:--");
    if ((timeinfo.tm_year + 1900) < 2020) return String("--:--");
    char buf[6];
    snprintf(buf, sizeof(buf), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
    return String(buf);
  }

  void drawDisplayHeader() {
    const UiSettings& S = ui_settings();
    const int height = S.displayHeaderHeight();
    if (!height) return;
    const String timeText = currentTimeText();
    String line1 = S.showIp ? "IP: " + net_.ipAddress() : String("");
    if (timeText.length()) {
      if (line1.length()) line1 += "  ";
      line1 += timeText;
    }
    String line2 = S.showClients ? "WS :81  Clients: " + String(net_.clientCount()) : String("");
    if (line1 == headerLine1_ && line2 == headerLine2_) return;
    headerLine1_ = line1;
    headerLine2_ = line2;
    tft_.fillRect(0, 0, SCREEN_W, height, S.colPanel);
    if (line1.length()) ui_.text(4, 2, line1, S.colText);
    if (line2.length()) ui_.text(4, line1.length() ? 18 : 2, line2, S.colDim);
  }

  void switchToDisplay() {
    if (screen_ == Screen::Display) return;
    screen_ = Screen::Display;
    showDisplay();
  }

  void showMonitor() {
    ui_.clear(ui_settings().colBg);
    headerLine1_ = headerLine2_ = "";
    monitor_.invalidate();
    drawMonitorHeader();
    monitor_.drawBody(tft_, ui_);
  }

  void drawMonitorHeader() {
    const UiSettings& S = ui_settings();
    const int height = S.monitorHeaderHeight();
    if (!height) return;

    String info;
    if (S.showIp) info += "IP: " + net_.ipAddress();
    if (S.showClients) {
      if (info.length()) info += "  ";
      info += "WS: " + String(net_.clientCount());
    }
    const String timeText = currentTimeText();
    const bool hasLogo = S.headerLogo >= 0 && sprites.hasIcon(S.headerLogo);
    const String line1 = S.showTitle ? S.headerTitle : String("");
    const String line2 = info;
    const String cacheKey = line2 + "|" + timeText + "|" + String(S.headerLogo);
    if (line1 == headerLine1_ && cacheKey == headerLine2_) return;
    headerLine1_ = line1;
    headerLine2_ = cacheKey;

    tft_.fillRect(0, 0, SCREEN_W, height, S.colPanel);
    if (hasLogo) {
      // cx=18: иконка 32 px целиком помещается в шапке слева (x=2..34).
      sprites.drawIconCentered(tft_, 18, height / 2, S.headerLogo);
    }
    const int tx = hasLogo ? 32 : 4;
    const int rightReserve = timeText.length() ? (fontTextWidth(timeText) + 8) : 0;
    const int maxGlyphs1 = (SCREEN_W - tx - 4) / FONT_CHAR_W;
    const int maxGlyphs2 = (SCREEN_W - tx - 4 - rightReserve) / FONT_CHAR_W;
    const int infoY = line1.length() ? 18 : 2;
    if (line1.length()) ui_.text(tx, 2, fontEllipsize(line1, maxGlyphs1), S.colAccent);
    ui_.text(tx, infoY, fontEllipsize(line2, maxGlyphs2 > 0 ? maxGlyphs2 : 1), S.colDim);
    if (timeText.length()) {
      const int tw = fontTextWidth(timeText);
      ui_.text(SCREEN_W - 4 - tw, infoY, timeText, S.colText);
    }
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
    const UiSettings& S = ui_settings();
    const int bodyTop = S.displayHeaderHeight();
    if (S.bgEnabled && sprites.bgUsable(S.bgSlot)) {
      sprites.drawBgRegion(tft_, 0, bodyTop, SCREEN_W, SCREEN_H - bodyTop, S.bgSlot);
    } else {
      tft_.fillRect(0, bodyTop, SCREEN_W, SCREEN_H - bodyTop, S.colBg);
    }
    const int bodyBottom = SCREEN_H - 2;
    const int availableHeight = bodyBottom - bodyTop;
    int visibleHeight = 0;
    size_t firstVisible = lines_.size();
    while (firstVisible > 0) {
      const int height = FONT_CHAR_H * lines_[firstVisible - 1].scale;
      if (visibleHeight + height > availableHeight) break;
      visibleHeight += height;
      --firstVisible;
    }

    int top = bodyTop;
    for (size_t i = firstVisible; i < lines_.size(); ++i) {
      const DisplayLine& line = lines_[i];
      fontDrawText(tft_, 2, top, line.text, line.color, line.scale);
      top += FONT_CHAR_H * line.scale;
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

    if (handleUiCommand(payload)) return;

    bool modeFound = false;
    const String mode = jsonString(payload, "mode", modeFound);

    if (modeFound && mode == "monitor") {
      bool configFound = false;
      const String config = jsonObject(payload, "config", configFound);
      if (configFound) {
        const bool active = monitor_.applyConfig(config);
        net_.monitorSnapshot = monitor_.toJson();
        if (active) {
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
