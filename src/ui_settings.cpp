#include "ui_settings.h"

#include <Preferences.h>
#include <TFT_eSPI.h>

#include "config.h"
#include "json_lite.h"

// Логический размер экрана — обновляется в ui_apply_rotation().
int SCREEN_W = PANEL_SIDE_LONG;
int SCREEN_H = PANEL_SIDE_SHORT;

namespace {

// RGB565 → "#RRGGBB" с честным масштабированием бит.
String hexColor(uint16_t c) {
  const int r = ((c >> 11) & 0x1F) * 255 / 31;
  const int g = ((c >> 5) & 0x3F) * 255 / 63;
  const int b = (c & 0x1F) * 255 / 31;
  char buf[8];
  snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
  return String(buf);
}

uint16_t readColor(const String& scope, const char* key, uint16_t current) {
  bool found = false;
  const String value = jsonString(scope, key, found);
  return found ? parseColor(value, current) : current;
}

int readInt(const String& scope, const char* key, int current, int lo, int hi) {
  bool found = false;
  const int value = jsonInt(scope, key, found);
  if (!found) return current;
  return value < lo ? lo : (value > hi ? hi : value);
}

bool readBool(const String& scope, const char* key, bool current) {
  bool found = false;
  const bool value = jsonBool(scope, key, found);
  return found ? value : current;
}

}  // namespace

void UiSettings::resetDefaults() {
  colBg = COL_BG;
  colPanel = COL_PANEL;
  colPanel2 = COL_PANEL2;
  colText = COL_TEXT;
  colDim = COL_DIM;
  colAccent = COL_ACCENT;
  colTrack = COL_PANEL2;

  columns = 1;
  customLayout = false;
  gridEnabled = false;
  gridColumns = 2;
  gridRows = 0;
  gridGap = 4;
  gridMargin = 4;
  placementCount = 0;
  for (auto& item : placements) item = UiMetricPlacement();
  bigValue = false;

  headerEnabled = true;
  headerTitle = "PC Monitor";
  showTitle = true;
  showIp = true;
  showClients = true;
  showTime = false;
  timeZone = "UTC0";
  headerLogo = -1;

  dispFg = COL_TEXT;
  dispScale = 1;
  dispRotation = 0;

  bgEnabled = false;
  bgSlot = 0;
}

bool UiSettings::applyFromJson(const String& scope) {
  bool found = false;
  bool changed = false;

  // Проще всего сравнить сериализованный снимок до/после: команда редкая,
  // лишние ~400 байт строк не критичны.
  const String before = toJson();

  const String theme = jsonObject(scope, "theme", found);
  if (found) {
    colBg = readColor(theme, "bg", colBg);
    colPanel = readColor(theme, "panel", colPanel);
    colPanel2 = readColor(theme, "panel2", colPanel2);
    colText = readColor(theme, "text", colText);
    colDim = readColor(theme, "dim", colDim);
    colAccent = readColor(theme, "accent", colAccent);
    colTrack = readColor(theme, "track", colTrack);
  }

  const String layout = jsonObject(scope, "layout", found);
  if (found) {
    columns = readInt(layout, "columns", columns, 1, 2);
    customLayout = readBool(layout, "custom", customLayout);
    const String grid = jsonObject(layout, "grid", found);
    if (found) {
      gridEnabled = readBool(grid, "enabled", gridEnabled);
      gridColumns = readInt(grid, "columns", gridColumns, 1, 4);
      gridRows = readInt(grid, "rows", gridRows, 0, 10);
      gridGap = readInt(grid, "gap", gridGap, 0, 16);
      gridMargin = readInt(grid, "margin", gridMargin, 0, 16);
    }
    const String items = jsonArray(layout, "items", found);
    if (found) {
      placementCount = 0;
      int pos = 0;
      while (placementCount < 10) {
        const String token = jsonNextToken(items, pos);
        if (!token.length()) break;
        if (token[0] != '{') continue;
        UiMetricPlacement item;
        item.key = jsonString(token, "key", found);
        if (!found || !item.key.length() || item.key.length() > 48) continue;
        bool duplicate = false;
        for (int i = 0; i < placementCount; ++i)
          if (placements[i].key == item.key) duplicate = true;
        if (duplicate) continue;
        item.x = readInt(token, "x", 4, 0, PANEL_SIDE_LONG - 1);
        item.y = readInt(token, "y", 38, 0, PANEL_SIDE_LONG - 1);
        item.w = readInt(token, "w", 150, 64, PANEL_SIDE_LONG);
        item.h = readInt(token, "h", 30, 20, PANEL_SIDE_LONG);
        placements[placementCount++] = item;
      }
    }
    const String rowStyle = jsonString(layout, "rowStyle", found);
    if (found) bigValue = rowStyle == "big";
  }

  const String header = jsonObject(scope, "header", found);
  if (found) {
    headerEnabled = readBool(header, "enabled", headerEnabled);
    const String title = jsonString(header, "title", found);
    if (found) {
      headerTitle = title;
      headerTitle.trim();
      if (headerTitle.length() > 2 * UI_MAX_TITLE_LEN) headerTitle = headerTitle.substring(0, UI_MAX_TITLE_LEN);
    }
    showTitle = readBool(header, "showTitle", showTitle);
    showIp = readBool(header, "showIp", showIp);
    showClients = readBool(header, "showClients", showClients);
    showTime = readBool(header, "showTime", showTime);
    const String tz = jsonString(header, "timeZone", found);
    if (found) {
      timeZone = tz;
      timeZone.trim();
      if (timeZone.length() == 0 || timeZone.length() > 48) timeZone = "UTC0";
    }
    headerLogo = readInt(header, "logo", headerLogo, -1, SPRITE_ICON_SLOTS - 1);
  }

  const String display = jsonObject(scope, "display", found);
  if (found) {
    dispFg = readColor(display, "fg", dispFg);
    dispScale = readInt(display, "scale", dispScale, 1, 2);
    const int rot = readInt(display, "rotation", dispRotation, 0, 360);
    // Только прямые углы; 360 нормализуем в 0.
    if (rot % 90 == 0) dispRotation = rot % 360;
  }

  const String background = jsonObject(scope, "background", found);
  if (found) {
    bgEnabled = readBool(background, "enabled", bgEnabled);
    bgSlot = readInt(background, "slot", bgSlot, 0, SPRITE_BG_SLOTS - 1);
  }

  changed = before != toJson();
  return changed;
}

int UiSettings::monitorHeaderHeight() const {
  if (!headerEnabled) return 0;
  const int rows = (showTitle && headerTitle.length() ? 1 : 0) +
                   (showIp || showClients || showTime ? 1 : 0);
  return headerLogo >= 0 ? MAIN_HEADER_H : (rows ? 3 + 16 * rows : 0);
}

int UiSettings::displayHeaderHeight() const {
  if (!headerEnabled) return 0;
  const int rows = (showIp || showTime ? 1 : 0) + (showClients ? 1 : 0);
  return rows ? 3 + 16 * rows : 0;
}

String UiSettings::toJson() const {
  String out = "{";
  out += "\"theme\":{\"bg\":\"" + hexColor(colBg) +
         "\",\"panel\":\"" + hexColor(colPanel) +
         "\",\"panel2\":\"" + hexColor(colPanel2) +
         "\",\"text\":\"" + hexColor(colText) +
         "\",\"dim\":\"" + hexColor(colDim) +
         "\",\"accent\":\"" + hexColor(colAccent) +
         "\",\"track\":\"" + hexColor(colTrack) + "\"},";
  out += "\"layout\":{\"columns\":" + String(columns) +
         ",\"rowStyle\":\"" + String(bigValue ? "big" : "bar") + "\",\"custom\":" + String(customLayout ? "true" : "false") + ",\"items\":[";
  for (int i = 0; i < placementCount; ++i) {
    if (i) out += ',';
    const auto& p = placements[i];
    out += "{\"key\":\"" + jsonEscape(p.key) + "\",\"x\":" + String(p.x) +
           ",\"y\":" + String(p.y) + ",\"w\":" + String(p.w) + ",\"h\":" + String(p.h) + "}";
  }
  out += "],\"grid\":{\"enabled\":" + String(gridEnabled ? "true" : "false") +
         ",\"columns\":" + String(gridColumns) + ",\"rows\":" + String(gridRows) +
         ",\"gap\":" + String(gridGap) + ",\"margin\":" + String(gridMargin) + "}},";
  out += "\"header\":{\"enabled\":" + String(headerEnabled ? "true" : "false") +
         ",\"title\":\"" + jsonEscape(headerTitle) +
         "\",\"showTitle\":" + String(showTitle ? "true" : "false") +
         ",\"showIp\":" + String(showIp ? "true" : "false") +
         ",\"showClients\":" + String(showClients ? "true" : "false") +
         ",\"showTime\":" + String(showTime ? "true" : "false") +
         ",\"timeZone\":\"" + jsonEscape(timeZone) +
         "\",\"logo\":" + String(headerLogo) + "},";
  out += "\"display\":{\"fg\":\"" + hexColor(dispFg) +
         "\",\"scale\":" + String(dispScale) +
         ",\"rotation\":" + String(dispRotation) + "},";
  out += "\"background\":{\"enabled\":" + String(bgEnabled ? "true" : "false") +
         ",\"slot\":" + String(bgSlot) + "}}";
  return out;
}

void UiSettings::loadNvs() {
  Preferences prefs;
  prefs.begin(PREFS_NS, true);
  const String json = prefs.getString("ui", "");
  prefs.end();
  if (json.length()) applyFromJson(json);
}

void UiSettings::saveNvs() {
  Preferences prefs;
  prefs.begin(PREFS_NS, false);
  prefs.putString("ui", toJson());
  prefs.end();
}

void UiSettings::clearNvs() {
  Preferences prefs;
  prefs.begin(PREFS_NS, false);
  prefs.remove("ui");
  prefs.end();
}

UiSettings& ui_settings() {
  static UiSettings instance;
  return instance;
}

void ui_apply_rotation(TFT_eSPI& tft) {
  // Градусы -> режим TFT_eSPI; отсчёт от базового альбомного mode 1.
  int mode;
  switch (ui_settings().dispRotation) {
    case 90: mode = 2; break;
    case 180: mode = 3; break;
    case 270: mode = 0; break;
    default: mode = 1; break;
  }
  if (tft.getRotation() != mode) {
    tft.setRotation(mode);
    SCREEN_W = tft.width();
    SCREEN_H = tft.height();
    Serial.printf("[TFT] Поворот %d grad, экран %dx%d\n", ui_settings().dispRotation, SCREEN_W, SCREEN_H);
  }
}
