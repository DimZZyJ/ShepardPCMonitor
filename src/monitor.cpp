#include "monitor.h"

#include "font_render.h"

namespace {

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
  metric.decimals = found ? (decimals < 0 ? 0 : (decimals > 2 ? 2 : decimals)) : 0;

  const float maxValue = jsonNumber(object, "max", found);
  metric.maxValue = found && maxValue > 0 ? maxValue : 100.0f;

  const bool enabled = jsonBool(object, "enabled", found);
  metric.enabled = !found || enabled;

  return metric;
}

String formatValue(const MonitorMetric& metric) {
  if (!metric.hasValue) return "--";
  String text = String(metric.value, static_cast<unsigned int>(metric.decimals));
  text += metric.unit;
  return text;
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

  // Сначала собираем новую конфигурацию, чтобы сохранить уже полученные значения
  // для показателей, которые остались включёнными.
  MonitorMetric incoming[MONITOR_MAX_METRICS];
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
      incoming[i].value = old->value;
      incoming[i].hasValue = old->hasValue;
    }
  }
  for (int i = 0; i < incomingCount; i++) metrics_[i] = incoming[i];
  // Очищаем хвост, если новых показателей стало меньше.
  for (int i = incomingCount; i < count_; i++) metrics_[i] = MonitorMetric();
  count_ = incomingCount;
  redrawAll_ = true;  // строки могли сместиться — нужен полный перерисов
  return true;
}

bool MonitorMode::applyValues(const String& valuesJson) {
  bool any = false;
  int pos = 0;
  String key;
  String token;
  while (jsonNextPair(valuesJson, pos, key, token)) {
    MonitorMetric* metric = findMutable(key);
    if (!metric) continue;

    bool found = false;
    const float value = jsonParseNumber(token, found);
    // Защита от nan/inf, которых нет в JSON, но которые возможны после toFloat().
    if (!found || value < -1e20f || value > 1e20f || value != value) continue;
    metric->value = value;
    metric->hasValue = true;
    any = true;
  }
  return any;
}

namespace {

// Параметры строк зависят только от числа показателей: считаем их всегда,
// чтобы инкрементальная отрисовка попадала в те же координаты, что и полная.
struct MonitorLayout {
  int top;
  int rowHeight;
  int textYOffset;
  int barHeight;
  int barYOffset;
  int barWidth;
};

MonitorLayout layoutFor(int count) {
  MonitorLayout l;
  l.top = MAIN_HEADER_H + 3;
  const int available = SCREEN_H - l.top - 3;
  l.rowHeight = available / count;
  if (l.rowHeight > 30) l.rowHeight = 30;
  if (l.rowHeight < 16) l.rowHeight = 16;

  const bool roomForBar = l.rowHeight >= 22;
  l.textYOffset = roomForBar ? 2 : 0;
  l.barHeight = roomForBar ? 4 : 2;
  l.barYOffset = l.rowHeight - l.barHeight - 1;
  l.barWidth = SCREEN_W - 8;
  return l;
}

}  // namespace

void MonitorMode::drawBody(TFT_eSPI& tft, UI& ui) {
  if (!count_) {
    if (!redrawAll_) return;
    tft.fillRect(0, MAIN_HEADER_H, SCREEN_W, SCREEN_H - MAIN_HEADER_H, COL_BG);
    ui.centeredText(SCREEN_W / 2, MAIN_HEADER_H + 40, "Нет показателей", COL_DIM);
    redrawAll_ = false;
    return;
  }

  const MonitorLayout l = layoutFor(count_);
  if (redrawAll_) {
    tft.fillRect(0, MAIN_HEADER_H, SCREEN_W, SCREEN_H - MAIN_HEADER_H, COL_BG);
  }

  for (int i = 0; i < count_; i++) {
    MonitorMetric& metric = metrics_[i];
    const int y = l.top + i * l.rowHeight;
    const int textY = y + l.textYOffset;
    const bool full = redrawAll_;

    const String label = fontEllipsize(metric.label, 12);
    if (full || label != metric.drawnLabel) {
      if (!full) {
        tft.fillRect(4, textY, fontTextWidth(label), FONT_CHAR_H, COL_BG);
      }
      ui.text(4, textY, label, metric.color);
      metric.drawnLabel = label;
    }

    const String value = formatValue(metric);
    if (full || value != metric.drawnValue) {
      const int newWidth = fontTextWidth(value);
      if (!full) {
        // Правое край значение: стираем объединение старого и нового прямоугольника.
        const int oldWidth = metric.drawnValue.length() ? fontTextWidth(metric.drawnValue) : 0;
        const int clearWidth = oldWidth > newWidth ? oldWidth : newWidth;
        tft.fillRect(SCREEN_W - 4 - clearWidth, textY, clearWidth, FONT_CHAR_H, COL_BG);
      }
      ui.text(SCREEN_W - 4 - newWidth, textY, value, metric.color);
      metric.drawnValue = value;
    }

    float ratio = metric.maxValue > 0 ? metric.value / metric.maxValue : 0.0f;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    int barW = static_cast<int>(l.barWidth * ratio + 0.5f);
    if (barW < 0) barW = 0;
    if (barW > l.barWidth) barW = l.barWidth;

    if (full || barW != metric.drawnBarW) {
      const int barY = y + l.barYOffset;
      if (full || metric.drawnBarW < 0) {
        tft.fillRect(4, barY, l.barWidth, l.barHeight, COL_PANEL2);
        if (barW > 0) tft.fillRect(4, barY, barW, l.barHeight, metric.color);
      } else if (barW > metric.drawnBarW) {
        // Дорисовываем только прирост шкалы, иначе — только освободившуюся часть.
        tft.fillRect(4 + metric.drawnBarW, barY, barW - metric.drawnBarW, l.barHeight,
                     metric.color);
      } else {
        tft.fillRect(4 + barW, barY, metric.drawnBarW - barW, l.barHeight, COL_PANEL2);
      }
      metric.drawnBarW = barW;
    }
  }
  redrawAll_ = false;
}
