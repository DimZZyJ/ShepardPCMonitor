#include "monitor.h"

#include "font_render.h"
#include "sprites.h"
#include "ui_settings.h"

namespace {

bool graphUseful(const String& key) {
  return key == "cpu" || key == "gpu" || key == "ram" || key == "vram" ||
         key == "disk_read" || key == "disk_write" || key == "net_down" || key == "net_up";
}

MonitorMetric parseMetric(const String& object) {
  MonitorMetric metric;
  bool found = false;
  metric.key = jsonString(object, "key", found);
  if (!found || !metric.key.length()) return metric;
  metric.label = jsonString(object, "label", found);
  if (!found || !metric.label.length()) metric.label = metric.key;
  metric.unit = jsonString(object, "unit", found);
  if (!found) metric.unit = "";
  const String color = jsonString(object, "color", found);
  metric.color = found ? parseColor(color, COL_TEXT) : COL_TEXT;
  const int decimals = jsonInt(object, "decimals", found);
  metric.decimals = found ? constrain(decimals, 0, 2) : 0;
  const float maxValue = jsonNumber(object, "max", found);
  metric.maxValue = found && maxValue > 0 ? maxValue : 100.0f;
  const bool enabled = jsonBool(object, "enabled", found);
  metric.enabled = !found || enabled;
  return metric;
}

String formatValue(const MonitorMetric& metric) {
  if (!metric.hasValue) return "--";
  return String(metric.value, static_cast<unsigned int>(metric.decimals)) + metric.unit;
}

template <typename Surface>
void drawHistory(Surface& tft, const MonitorMetric& m, int x, int y, int w, int h,
                 uint16_t track) {
  tft.drawFastHLine(x, y + h - 1, w, track);
  tft.drawFastHLine(x, y + h / 2, w, track);
  if (!m.historyCount) return;
  float ceiling = m.maxValue;
  const bool autoScale = m.key.startsWith("disk_") || m.key.startsWith("net_");
  if (autoScale) ceiling = 1.0f;
  for (int i = 0; i < m.historyCount; ++i) {
    const int index = (m.historyHead + MonitorMetric::HISTORY_SIZE - m.historyCount + i) % MonitorMetric::HISTORY_SIZE;
    ceiling = max(ceiling, m.history[index]);
  }
  if (autoScale) ceiling *= 1.1f;
  int lastX = 0, lastY = 0;
  for (int i = 0; i < m.historyCount; ++i) {
    const int index = (m.historyHead + MonitorMetric::HISTORY_SIZE - m.historyCount + i) % MonitorMetric::HISTORY_SIZE;
    const int px = x + (MonitorMetric::HISTORY_SIZE - m.historyCount + i) * (w - 1) / (MonitorMetric::HISTORY_SIZE - 1);
    const int py = y + h - 1 - static_cast<int>(constrain(m.history[index] / ceiling, 0.0f, 1.0f) * (h - 1));
    if (i) tft.drawLine(lastX, lastY, px, py, m.color);
    else tft.drawPixel(px, py, m.color);
    lastX = px;
    lastY = py;
  }
}

}  // namespace

MonitorMetric* MonitorMode::findMutable(const String& key) {
  for (int i = 0; i < count_; i++) {
    if (metrics_[i].key == key) return &metrics_[i];
  }
  return nullptr;
}

void MonitorMode::clear() {
  for (int i = 0; i < count_; i++) metrics_[i] = MonitorMetric();
  count_ = 0;
  redrawAll_ = true;
}

bool MonitorMode::applyConfig(const String& configJson) {
  bool found = false;
  const String array = jsonArray(configJson, "metrics", found);
  if (!found) return false;

  // История увеличивает размер структуры: черновик не должен занимать стек loopTask.
  static MonitorMetric incoming[MONITOR_MAX_METRICS];
  int incomingCount = 0;
  int pos = 0;
  while (incomingCount < MONITOR_MAX_METRICS) {
    const String token = jsonNextToken(array, pos);
    if (!token.length()) break;
    if (token[0] != '{') continue;
    const MonitorMetric metric = parseMetric(token);
    if (!metric.key.length() || !metric.enabled) continue;
    incoming[incomingCount++] = metric;
  }
  if (!incomingCount) {
    clear();
    return false;
  }
  for (int i = 0; i < incomingCount; i++) {
    if (MonitorMetric* old = findMutable(incoming[i].key)) {
      // Смена единиц/масштаба делает прежнюю историю несопоставимой.
      if (incoming[i].unit == old->unit && incoming[i].maxValue == old->maxValue) {
        incoming[i].value = old->value;
        incoming[i].hasValue = old->hasValue;
        for (int j = 0; j < MonitorMetric::HISTORY_SIZE; ++j) incoming[i].history[j] = old->history[j];
        incoming[i].historyHead = old->historyHead;
        incoming[i].historyCount = old->historyCount;
        incoming[i].historyRevision = old->historyRevision;
      }
    }
  }
  for (int i = 0; i < incomingCount; i++) metrics_[i] = incoming[i];
  for (int i = incomingCount; i < count_; i++) metrics_[i] = MonitorMetric();
  count_ = incomingCount;
  redrawAll_ = true;
  return true;
}

String MonitorMode::toJson() const {
  String out = "{\"metrics\":[";
  for (int i = 0; i < count_; ++i) {
    if (i) out += ',';
    const auto& m = metrics_[i];
    char color[8];
    snprintf(color, sizeof(color), "#%02X%02X%02X", ((m.color >> 11) & 31) * 255 / 31,
             ((m.color >> 5) & 63) * 255 / 63, (m.color & 31) * 255 / 31);
    out += "{\"key\":\"" + jsonEscape(m.key) + "\",\"label\":\"" + jsonEscape(m.label) +
           "\",\"unit\":\"" + jsonEscape(m.unit) + "\",\"color\":\"" + String(color) + "\"}";
  }
  return out + "]}";
}

bool MonitorMode::applyValues(const String& valuesJson) {
  bool any = false;
  int pos = 0;
  String key, token;
  while (jsonNextPair(valuesJson, pos, key, token)) {
    MonitorMetric* metric = findMutable(key);
    if (!metric) continue;
    bool found = false;
    const float value = jsonParseNumber(token, found);
    if (!found || value < -1e20f || value > 1e20f || value != value) continue;
    metric->value = value;
    metric->hasValue = true;
    if (graphUseful(key)) {
      metric->history[metric->historyHead] = value;
      metric->historyHead = (metric->historyHead + 1) % MonitorMetric::HISTORY_SIZE;
      if (metric->historyCount < MonitorMetric::HISTORY_SIZE) ++metric->historyCount;
      ++metric->historyRevision;
    }
    any = true;
  }
  return any;
}

void MonitorMode::drawBody(TFT_eSPI& tft, UI& ui) {
  const UiSettings& S = ui_settings();
  const bool bgOn = S.bgEnabled && sprites.bgUsable(S.bgSlot);
  const int bodyTop = S.monitorHeaderHeight();
  auto eraseArea = [&](int x, int y, int w, int h) {
    if (bgOn) sprites.drawBgRegion(tft, x, y, w, h, S.bgSlot);
    else tft.fillRect(x, y, w, h, S.colBg);
  };
  if (!count_) {
    if (!redrawAll_) return;
    eraseArea(0, bodyTop, SCREEN_W, SCREEN_H - bodyTop);
    ui.centeredText(SCREEN_W / 2, bodyTop + 40, "Нет показателей", S.colDim);
    redrawAll_ = false;
    return;
  }

  struct Rect { int x, y, w, h; } rects[MONITOR_MAX_METRICS];
  MonitorCardLayout cards[MONITOR_MAX_METRICS];
  bool changed[MONITOR_MAX_METRICS] = {};
  const int top = bodyTop ? bodyTop + 3 : 2;
  const int cols = S.columns == 2 && count_ > 1 ? 2 : 1;
  const int rows = (count_ + cols - 1) / cols;
  const int cellW = cols == 2 ? (SCREEN_W - 12) / 2 : SCREEN_W - 8;
  int rowH = max(16, (SCREEN_H - top - 2) / rows);
  if (!S.bigValue) rowH = min(rowH, 30);
  const int margin = S.gridMargin, gap = S.gridGap;
  const int maxRows = max(1, (SCREEN_H - bodyTop - 2 * margin + gap) / (20 + gap));
  const int maxCols = max(1, (SCREEN_W - 2 * margin + gap) / (64 + gap));
  const int gridCols = constrain(max(S.gridColumns, (count_ + maxRows - 1) / maxRows), 1, maxCols);
  const int gridRows = constrain(max(S.gridRows, (count_ + gridCols - 1) / gridCols), 1, maxRows);
  const int gridW = (SCREEN_W - 2 * margin - (gridCols - 1) * gap) / gridCols;
  const int gridH = (SCREEN_H - bodyTop - 2 * margin - (gridRows - 1) * gap) / gridRows;
  bool overlap = false, dirty = redrawAll_;
  for (int i = 0; i < count_; ++i) {
    Rect& r = rects[i];
    r = {4 + (i % cols) * (cellW + 4), top + (i / cols) * rowH, cellW, rowH};
    if (S.gridEnabled) r = {margin + (i % gridCols) * (gridW + gap),
                           bodyTop + margin + (i / gridCols) * (gridH + gap), gridW, gridH};
    for (int j = 0; (S.customLayout || S.gridEnabled) && j < S.placementCount; ++j) {
      const auto& p = S.placements[j];
      if (p.key == metrics_[i].key) {
        r = {p.x, p.y, p.w, p.h};
        if (S.gridEnabled && !S.customLayout) {
          const int col = constrain(static_cast<int>(floorf(float(p.x - margin) / (gridW + gap) + 0.5f)), 0, gridCols - 1);
          const int row = constrain(static_cast<int>(floorf(float(p.y - bodyTop - margin) / (gridH + gap) + 0.5f)), 0, gridRows - 1);
          r = {margin + col * (gridW + gap), bodyTop + margin + row * (gridH + gap), gridW, gridH};
        }
        break;
      }
    }
    r.w = constrain(r.w, 64, SCREEN_W);
    r.h = constrain(r.h, S.customLayout || S.gridEnabled ? 20 : 16, SCREEN_H - bodyTop);
    r.x = constrain(r.x, 0, SCREEN_W - r.w);
    r.y = constrain(r.y, bodyTop, SCREEN_H - r.h);
    auto& m = metrics_[i];
    cards[i] = monitorCardLayout(r.w, r.h, S.bigValue, fontLength(formatValue(m)), graphUseful(m.key));
    const int bar = static_cast<int>((r.w - 4) * constrain(m.value / m.maxValue, 0.0f, 1.0f));
    changed[i] = formatValue(m) != m.drawnValue ||
                 (cards[i].barH && bar != m.drawnBarW) ||
                 (cards[i].graphH && m.historyRevision != m.drawnHistoryRevision);
    dirty |= changed[i];
    for (int j = 0; j < i; ++j) {
      const Rect& b = rects[j];
      overlap |= r.x < b.x + b.w && b.x < r.x + r.w && r.y < b.y + b.h && b.y < r.y + r.h;
    }
  }
  if (!dirty) return;
  const bool full = redrawAll_ || overlap;
  if (bgOn) {
    static TFT_eSprite strip(&tft);
    if (strip.width() != SCREEN_W) {
      strip.deleteSprite();
      strip.setColorDepth(16);
      strip.createSprite(SCREEN_W, SpriteStore::kStripRows);
    }
    if (strip.created()) {
      for (int y = bodyTop; y < SCREEN_H; y += SpriteStore::kStripRows) {
        const int height = min(SpriteStore::kStripRows, SCREEN_H - y);
        int left = SCREEN_W, right = 0;
        if (full) { left = 0; right = SCREEN_W; }
        else for (int i = 0; i < count_; ++i) {
          const auto& r = rects[i];
          if (changed[i] && r.y < y + height && y < r.y + r.h) {
            left = min(left, r.x);
            right = max(right, r.x + r.w);
          }
        }
        if (left >= right) continue;
        strip.fillSprite(S.colBg);
        sprites.drawBgStrip(strip, S.bgSlot, y);
        for (int i = 0; i < count_; ++i) {
          const auto& r = rects[i];
          if (r.y >= y + height || y >= r.y + r.h) continue;
          const auto& m = metrics_[i];
          const auto& c = cards[i];
          const String value = formatValue(m);
          const String shown = fontEllipsize(value, (r.w - 4) / (FONT_CHAR_W * c.scale));
          const int vw = fontTextWidth(shown, c.scale);
          const int labelRoom = c.stacked ? r.w - 4 : r.w - vw - 8;
          if (labelRoom >= FONT_CHAR_W)
            fontDrawText(strip, r.x + 2, r.y + 1 - y,
                         fontEllipsize(m.label, labelRoom / FONT_CHAR_W), m.color);
          fontDrawText(strip, r.x + r.w - 2 - vw, r.y + c.valueY - y, shown, m.color, c.scale);
          if (c.graphH) drawHistory(strip, m, r.x + 2, r.y + c.graphY - y, r.w - 4, c.graphH, S.colTrack);
          if (c.barH) {
            const int bar = static_cast<int>((r.w - 4) * constrain(m.value / m.maxValue, 0.0f, 1.0f));
            strip.fillRect(r.x + 2, r.y + r.h - 3 - y, r.w - 4, c.barH, S.colTrack);
            strip.fillRect(r.x + 2, r.y + r.h - 3 - y, bar, c.barH, m.color);
          }
        }
        strip.pushSprite(left, y, left, 0, right - left, height);
      }
      for (int i = 0; i < count_; ++i) {
        auto& m = metrics_[i];
        m.drawnValue = formatValue(m);
        m.drawnBarW = static_cast<int>((rects[i].w - 4) * constrain(m.value / m.maxValue, 0.0f, 1.0f));
        m.drawnHistoryRevision = m.historyRevision;
      }
      redrawAll_ = false;
      return;
    }
  }
  if (full) eraseArea(0, bodyTop, SCREEN_W, SCREEN_H - bodyTop);
  for (int i = 0; i < count_; ++i) {
    if (!full && !changed[i]) continue;
    auto& m = metrics_[i];
    const Rect& r = rects[i];
    const auto& c = cards[i];
    const String value = formatValue(m);
    const String shown = fontEllipsize(value, (r.w - 4) / (FONT_CHAR_W * c.scale));
    const int vw = fontTextWidth(shown, c.scale);
    const int labelRoom = c.stacked ? r.w - 4 : r.w - vw - 8;
    if (!full) eraseArea(r.x, r.y, r.w, r.h);
    if (labelRoom >= FONT_CHAR_W)
      ui.text(r.x + 2, r.y + 1, fontEllipsize(m.label, labelRoom / FONT_CHAR_W), m.color);
    ui.text(r.x + r.w - 2 - vw, r.y + c.valueY, shown, m.color, c.scale);
    const int bar = static_cast<int>((r.w - 4) * constrain(m.value / m.maxValue, 0.0f, 1.0f));
    if (c.graphH) drawHistory(tft, m, r.x + 2, r.y + c.graphY, r.w - 4, c.graphH, S.colTrack);
    if (c.barH) {
      tft.fillRect(r.x + 2, r.y + r.h - 3, r.w - 4, c.barH, S.colTrack);
      tft.fillRect(r.x + 2, r.y + r.h - 3, bar, c.barH, m.color);
    }
    m.drawnValue = value;
    m.drawnBarW = bar;
    m.drawnHistoryRevision = m.historyRevision;
  }
  redrawAll_ = false;
}
