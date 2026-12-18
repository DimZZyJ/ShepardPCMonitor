#include "monitor.h"

#include "font_render.h"
#include "sprites.h"
#include "ui_settings.h"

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

// Параметры ячеек зависят от числа показателей и настроек layout: считаем их
// всегда, чтобы инкрементальная отрисовка попадала в те же координаты, что и
// полная.
struct MonitorLayout {
  int top;
  int cols;
  int rows;
  int rowHeight;
  int cellW;
  int cellGap;
  bool big;      // стиль "big": без полоски
  bool stacked;  // крупное число на второй строке
};

MonitorLayout layoutFor(int count) {
  const UiSettings& S = ui_settings();
  MonitorLayout l;
  l.top = S.headerEnabled ? MAIN_HEADER_H + 3 : 2;
  l.cols = (S.columns == 2 && count > 1) ? 2 : 1;
  l.rows = (count + l.cols - 1) / l.cols;
  l.cellGap = 4;
  l.cellW = l.cols == 2 ? (SCREEN_W - 8 - l.cellGap) / 2 : SCREEN_W - 8;

  const int available = SCREEN_H - l.top - 2;
  l.rowHeight = available / l.rows;
  if (l.rowHeight > 30 && !S.bigValue) l.rowHeight = 30;
  if (l.rowHeight < 16) l.rowHeight = 16;
  l.big = S.bigValue;
  // Второй строке нужны подпись (16) + крупные цифры (32) + отступы.
  l.stacked = l.big && l.rowHeight >= 44;
  return l;
}

}  // namespace

void MonitorMode::drawBody(TFT_eSPI& tft, UI& ui) {
  const UiSettings& S = ui_settings();
  const bool bgOn = S.bgEnabled && sprites.bgUsable(S.bgSlot);
  const int bodyTop = S.headerEnabled ? MAIN_HEADER_H : 0;

  auto eraseArea = [&](int x, int y, int w, int h) {
    if (bgOn) {
      sprites.drawBgRegion(tft, x, y, w, h, S.bgSlot);
    } else {
      tft.fillRect(x, y, w, h, S.colBg);
    }
  };

  if (!count_) {
    if (!redrawAll_) return;
    eraseArea(0, bodyTop, SCREEN_W, SCREEN_H - bodyTop);
    ui.centeredText(SCREEN_W / 2, bodyTop + 40, "Нет показателей", S.colDim);
    redrawAll_ = false;
    return;
  }

  const MonitorLayout l = layoutFor(count_);
  if (redrawAll_) {
    eraseArea(0, bodyTop, SCREEN_W, SCREEN_H - bodyTop);
  }

  for (int i = 0; i < count_; i++) {
    MonitorMetric& metric = metrics_[i];
    const int row = l.cols == 2 ? i / 2 : i;
    const int col = l.cols == 2 ? i % 2 : 0;
    const int cellX = 4 + col * (l.cellW + l.cellGap);
    const int y = l.top + row * l.rowHeight;
    const bool full = redrawAll_;

    const uint8_t valueScale = l.stacked ? 2 : 1;

    // Подпись: в stacked-режиме на всю ячейку, иначе — с учётом места под число.
    int labelGlyphs = l.cols == 2 ? 9 : 12;
    if (l.stacked) labelGlyphs = (l.cellW - 4) / FONT_CHAR_W;
    const String label = fontEllipsize(metric.label, labelGlyphs);
    const int labelY = l.stacked ? y + 1 : y + (l.rowHeight >= 22 ? 2 : 0);

    if (full || label != metric.drawnLabel) {
      if (!full) {
        eraseArea(cellX + 2, labelY, fontTextWidth(label), FONT_CHAR_H);
      }
      ui.text(cellX + 2, labelY, label, metric.color);
      metric.drawnLabel = label;
    }

    // Значение: в stacked — крупно внизу ячейки, иначе — справа от подписи.
    const String value = formatValue(metric);
    const int valueW = fontTextWidth(value, valueScale);
    const int valueX = cellX + l.cellW - 2 - valueW;
    const int valueY = l.stacked ? y + l.rowHeight - 2 - FONT_CHAR_H * valueScale : labelY;

    if (full || value != metric.drawnValue) {
      if (!full) {
        // Правый край общий: стираем объединение старого и нового прямоугольников.
        const int oldW = metric.drawnValue.length() ? fontTextWidth(metric.drawnValue, valueScale) : 0;
        const int clearW = (oldW > valueW ? oldW : valueW) + 2;
        eraseArea(cellX + l.cellW - 2 - clearW, valueY, clearW, FONT_CHAR_H * valueScale);
      }
      ui.text(valueX, valueY, value, metric.color, valueScale);
      metric.drawnValue = value;
    }

    if (l.big) {
      metric.drawnBarW = -1;  // полоска не рисуется
      continue;
    }

    // Полоска-шкала.
    const bool roomForBar = l.rowHeight >= 22;
    const int barHeight = roomForBar ? 4 : 2;
    const int barY = y + l.rowHeight - barHeight - 1;
    const int barWidth = l.cellW - 4;

    float ratio = metric.maxValue > 0 ? metric.value / metric.maxValue : 0.0f;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    int barW = static_cast<int>(barWidth * ratio + 0.5f);
    if (barW < 0) barW = 0;
    if (barW > barWidth) barW = barWidth;

    if (full || barW != metric.drawnBarW) {
      const int bx = cellX + 2;
      if (full || metric.drawnBarW < 0) {
        tft.fillRect(bx, barY, barWidth, barHeight, S.colTrack);
        if (barW > 0) tft.fillRect(bx, barY, barW, barHeight, metric.color);
      } else if (barW > metric.drawnBarW) {
        // Дорисовываем только прирост шкалы, иначе — только освободившуюся часть.
        tft.fillRect(bx + metric.drawnBarW, barY, barW - metric.drawnBarW, barHeight,
                     metric.color);
      } else {
        tft.fillRect(bx + barW, barY, metric.drawnBarW - barW, barHeight, S.colTrack);
      }
      metric.drawnBarW = barW;
    }
  }
  redrawAll_ = false;
}
