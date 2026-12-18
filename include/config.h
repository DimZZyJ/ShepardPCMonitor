#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <Arduino.h>

// Логический размер экрана: зависит от поворота (ui_apply_rotation в ui_settings.cpp),
// после загрузки прошивки — горизонтальная ориентация (TFT_eSPI setRotation(1)).
extern int SCREEN_W;
extern int SCREEN_H;

// Нативная матрица панели: длинная сторона 320, короткая 240.
static const int PANEL_SIDE_LONG = 320;
static const int PANEL_SIDE_SHORT = 240;

static const int HEADER_H = 24;
static const int MAIN_HEADER_H = 35;

// Цвета RGB565
static const uint16_t COL_BG       = 0x0000; // чёрный
static const uint16_t COL_PANEL    = 0x1082; // тёмно-синий
static const uint16_t COL_PANEL2   = 0x1A65; // чуть светлее
static const uint16_t COL_TEXT     = 0xFFFF; // белый
static const uint16_t COL_DIM      = 0x7BEF; // серый
static const uint16_t COL_ACCENT   = 0x07FF; // циан
static const uint16_t COL_BTN      = 0x05AC; // синяя кнопка
static const uint16_t COL_BTN_SEL  = 0x07FF; // выбранная кнопка
static const uint16_t COL_OK       = 0x07E0; // зелёный
static const uint16_t COL_ERR      = 0xF800; // красный
static const uint16_t COL_WARN     = 0xFD20; // оранжевый

// Сеть
// Имя устройства, которое передаётся роутеру в DHCP-запросе (Hostname).
static const char* const DEVICE_NAME = "Shepard-Monitor";
static const uint16_t WS_PORT = 81;
static const uint16_t HTTP_PORT = 80;
static const uint32_t WIFI_TIMEOUT_MS = 20000;

// Точка доступа для настройки Wi-Fi через браузер
static const char* const WIFI_AP_SSID = "Shepard-Setup";
static const int WIFI_AP_PASS_LEN = 8;               // длина случайного пароля
static const uint32_t AP_SHUTDOWN_DELAY_MS = 15000; // держим AP после подключения,
                                                    // чтобы страница успела показать новый IP

// Хранилище
static const char* const PREFS_NS = "shepard";
static const int APP_MAX_SSID_LEN = 32;
static const int APP_MAX_PASS_LEN = 63;

// Кастомизация интерфейса (ui_settings / sprites)
static const int UI_MAX_TITLE_LEN = 20;        // глифов в заголовке шапки
static const int SPRITE_BG_SLOTS = 4;          // /bg0.raw ... /bg3.raw
static const int SPRITE_ICON_SLOTS = 8;        // /ic0.raw ... /ic7.raw
static const int SPRITE_ICON_MAX = 32;         // сторона иконки, шапка 35 px
static const uint32_t SPRITE_UPLOAD_TIMEOUT_MS = 30000; // висячая загрузка

#endif
