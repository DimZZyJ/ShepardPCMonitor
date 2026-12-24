#ifndef UI_SETTINGS_H
#define UI_SETTINGS_H

#include <Arduino.h>

#include "config.h"

class TFT_eSPI;

// Настройки внешнего вида дисплея: тема, layout, шапка, фон.
// Приходят по WebSocket командой {"mode":"ui",...} от WPF-клиента или
// со страницы /ui, хранятся в NVS (ключ "ui") в формате JSON команды.
struct UiMetricPlacement {
  String key;
  int x = 4, y = 38, w = 150, h = 30;
};

struct UiSettings {
  // Тема: по умолчанию равна константам COL_* из config.h.
  uint16_t colBg;
  uint16_t colPanel;
  uint16_t colPanel2;
  uint16_t colText;
  uint16_t colDim;
  uint16_t colAccent;
  uint16_t colTrack; // фон-дорожка полоски шкалы

  // Layout режима Monitor.
  bool customLayout;
  bool gridEnabled;
  int gridColumns, gridRows, gridGap, gridMargin;
  int placementCount;
  UiMetricPlacement placements[10];
  int columns;   // 1 | 2 колонки
  bool bigValue; // rowStyle "big": крупные числа без полоски

  // Шапка.
  bool headerEnabled;
  String headerTitle;
  bool showTitle;
  bool showIp;
  bool showClients;
  bool showTime;
  String timeZone; // POSIX TZ (например "UTC0", "MSK-3")
  int headerLogo; // номер иконки 0..7, -1 — без иконки
  // Текстовый режим: цвет/масштаб сообщений по умолчанию и фон тела.
  uint16_t dispFg;
  int dispScale; // 1 | 2

  // Поворот всего изображения на дисплее, градусы: 0 | 90 | 180 | 270
  // (0 — альбом 320x240 как по умолчанию; 90/270 — портрет 240x320).
  int dispRotation;

  // Фон-изображение из SpriteStore (общий для обоих режимов).
  bool bgEnabled;
  int bgSlot; // 0..3

  UiSettings() { resetDefaults(); }

  void resetDefaults();

  // Применяет содержимое объекта "ui" (частичное обновление: меняются
  // только присланные поля). Возвращает true, если изменено что-то видимое.
  bool applyFromJson(const String& uiJson);

  int monitorHeaderHeight() const;
  int displayHeaderHeight() const;
  String toJson() const;

  // NVS: сырой JSON команды, ключ "ui". Пустой ключ — значения по умолчанию.
  void loadNvs();
  void saveNvs();
  void clearNvs();
};

// Единственный экземпляр на всё приложение.
UiSettings& ui_settings();

// Применяет ui_settings().dispRotation: TFT_eSPI::setRotation + пересчёт
// SCREEN_W/SCREEN_H. Вызывать до первой отрисовки и после смены настройки.
void ui_apply_rotation(TFT_eSPI& tft);

#endif
