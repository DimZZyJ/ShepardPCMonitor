#ifndef MONITOR_H
#define MONITOR_H

#include <Arduino.h>
#include <TFT_eSPI.h>

#include "config.h"
#include "json_lite.h"
#include "monitor_card.h"
#include "ui.h"

// Ограничение связано с высотой экрана: 10 строк по ~19 px укладываются в 240 px.
static const int MONITOR_MAX_METRICS = 10;

struct MonitorMetric {
  String key;
  String label;
  String unit;
  uint16_t color = COL_TEXT;
  int decimals = 0;
  float maxValue = 100.0f;
  bool enabled = false;
  float value = 0.0f;
  bool hasValue = false;
  static const int HISTORY_SIZE = 48;
  float history[HISTORY_SIZE] = {};
  uint8_t historyHead = 0;
  uint8_t historyCount = 0;
  uint32_t historyRevision = 0;
  uint32_t drawnHistoryRevision = 0;

  // Кэш того, что реально нарисовано в строке: нужен, чтобы при обновлении
  // значений перерисовывать только изменившиеся ячейки, а не весь экран.
  String drawnLabel;
  String drawnValue;
  int drawnBarW = -1;
};

// Состояние режима монитора производительности ПК.
// Конфигурацию и значения присылает WPF-клиент по WebSocket (:81).
class MonitorMode {
 public:
  // true, если в конфигурации есть хотя бы один включённый показатель.
  bool applyConfig(const String& configJson);
  // true, если обновлено хотя бы одно значение.
  bool applyValues(const String& valuesJson);
  void clear();

  String toJson() const;
  int count() const { return count_; }
  bool active() const { return count_ > 0; }

  // Следующий drawBody перерисует тело целиком (после очистки экрана снаружи).
  void invalidate() { redrawAll_ = true; }

  // Инкрементальная отрисовка: полная перерисовка только после invalidate()
  // или смены конфигурации, иначе перерисовываются лишь изменившиеся ячейки.
  void drawBody(TFT_eSPI& tft, UI& ui);

 private:
  MonitorMetric metrics_[MONITOR_MAX_METRICS];
  int count_ = 0;
  bool redrawAll_ = true;

  MonitorMetric* findMutable(const String& key);
};

#endif
