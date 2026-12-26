// Настройка TFT_eSPI для 2.8" TFT SPI 240x320 V1.2 (ILI9341)
// и ESP32 DevKit V1 (30 pin, CH340).
//
// Подключение (по умолчанию):
//   TFT VCC  -> 3V3
//   TFT GND  -> GND
//   TFT CS   -> GPIO5
//   TFT RESET-> GPIO16
//   TFT DC   -> GPIO17
//   TFT MOSI -> GPIO23
//   TFT MISO -> GPIO19   (не обязателен, экран только выводит данные)
//   TFT SCK  -> GPIO18
//   TFT LED  -> 3V3 (через резистор), либо к GPIO, если раскомментировать TFT_BL
//
// Сенсор XPT2046 не используется: настройка Wi-Fi выполняется через браузер.
// T_CS/T_IRQ можно оставить неподключёнными (GPIO21 свободен).
//
// Если ваша плата распаяна иначе — измените номера пинов ниже.

#ifndef TFT_SETUP_USER_H
#define TFT_SETUP_USER_H

#define USER_SETUP_LOADED
#define USER_SETUP_ID 999

#define ILI9341_DRIVER

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

#define TFT_MISO 19
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   17
#define TFT_RST  16

// Если подсветка подключена к GPIO, раскомментируйте и укажите пин:
// #define TFT_BL 22
// #define TFT_BACKLIGHT_ON HIGH

// 40 МГц часто не работает на длинных проводах-дуплексах:
// экран остаётся белым. 10 МГц надёжнее, для текста более чем достаточно.
#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  4000000

// Шрифты TFT_eSPI больше не используются для вывода текста:
// в проекте есть собственный шрифт 8x16 с кириллицей (include/Font8x16.h).
// Оставлены минимальные определения на случай вызова стандартных функций.
#define LOAD_GLCD

#endif
