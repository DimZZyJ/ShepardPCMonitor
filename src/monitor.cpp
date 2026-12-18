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

void MonitorMode::drawBody(TFT_eSPI& tft, UI& ui) {
  tft.fillRect(0, MAIN_HEADER_H, SCREEN_W, SCREEN_H - MAIN_HEADER_H, COL_BG);
  if (!count_) {
    ui.centeredText(SCREEN_W / 2, MAIN_HEADER_H + 40, "Нет показателей", COL_DIM);
    return;
  }

  const int top = MAIN_HEADER_H + 3;
  const int available = SCREEN_H - top - 3;
  int rowHeight = available / count_;
  if (rowHeight > 30) rowHeight = 30;
  if (rowHeight < 16) rowHeight = 16;

  const bool roomForBar = rowHeight >= 22;
  const int textYOffset = roomForBar ? 2 : 0;
  const int barHeight = roomForBar ? 4 : 2;
  const int barYOffset = rowHeight - barHeight - 1;

  for (int i = 0; i < count_; i++) {
    const MonitorMetric& metric = metrics_[i];
    const int y = top + i * rowHeight;
    const int textY = y + textYOffset;

    const String label = fontEllipsize(metric.label, 12);
    const String value = formatValue(metric);
    ui.text(4, textY, label, metric.color);
    ui.text(SCREEN_W - 4 - fontTextWidth(value), textY, value, metric.color);

    float ratio = metric.maxValue > 0 ? metric.value / metric.maxValue : 0.0f;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    const int barWidth = SCREEN_W - 8;
    ui.fillRect(4, y + barYOffset, barWidth, barHeight, COL_PANEL2);
    if (ratio > 0) {
      ui.fillRect(4, y + barYOffset, static_cast<int>(barWidth * ratio), barHeight,
                  metric.color);
    }
  }
}
