#ifndef SPRITES_H
#define SPRITES_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <FS.h>

#include "config.h"

// Хранилище изображений (фон размером с экран и мелкие иконки) в LittleFS.
// Файлы: /bg0.raw ... /bg3.raw, /ic0.raw ... /ic7.raw.
// Формат: u16le width, u16le height, далее width*height пикселей RGB565 (u16le).
// Размер фона привязан к текущей ориентации (SCREEN_W x SCREEN_H).
// Загрузка идёт по WebSocket: JSON-кадр {"mode":"sprite",...}, затем бинарные
// кадры-чанки, затем {"mode":"sprite_end"} (см. main.cpp).
class SpriteStore {
 public:
  // Монтирует LittleFS и сканирует наличие файлов. false, если раздел недоступен.
  bool begin();

  // Прерывает зависшие загрузки (между кадрами больше таймаута).
  void tick();

  bool beginUpload(const String& kind, int slot, int w, int h, uint32_t size,
                   String& error);
  bool appendChunk(const uint8_t* data, size_t len);
  bool endUpload(String& error);
  void abortUpload();
  bool uploading() const { return uploading_; }

  bool ready() const { return mounted_; }
  bool hasBg(int slot) const;
  bool hasIcon(int slot) const;

  // Фон реально отрисуем: файл цел и его w/h совпадают с текущим экраном
  // (после смены поворота старый альбомный фон в портрет не годится).
  bool bgUsable(int slot) const;

  // Рисует область фона (x,y,w,h в координатах экрана) из файла слота.
  // Полоса стрипа кэшируется в RAM, повторные стирания ячеек дёшевы.
  bool drawBgRegion(TFT_eSPI& tft, int x, int y, int w, int h, int slot);
  bool drawBgStrip(TFT_eSprite& target, int slot, int firstRow);
  static const int kStripRows = 12;

  // Рисует иконку центром в (cx, cy). false, если слот пуст.
  bool drawIconCentered(TFT_eSPI& tft, int cx, int cy, int slot);

  // {"bg":[bool,...],"icon":[bool,...]}
  String statusJson() const;

  // Открывает файл спрайта для отдачи по HTTP (preview на странице /ui).
  bool openRaw(const String& kind, int slot, File& out);

 private:
  bool ensureStrip(int slot, int firstRow);
  bool loadHeader(const String& path, int& w, int& h, uint32_t& pixels);

  String pathFor(const String& kind, int slot) const;

  bool mounted_ = false;
  bool bgPresent_[SPRITE_BG_SLOTS] = {false};
  bool iconPresent_[SPRITE_ICON_SLOTS] = {false};
  // Размеры фона из заголовка файла (заполняются в begin()/endUpload()).
  int bgW_[SPRITE_BG_SLOTS] = {0};
  int bgH_[SPRITE_BG_SLOTS] = {0};
  uint32_t bgPixels_[SPRITE_BG_SLOTS] = {0};

  // Состояние загрузки.
  bool uploading_ = false;
  File upload_;
  String uploadPath_;
  int uploadKind_ = -1; // 0 = bg, 1 = icon
  int uploadSlot_ = -1;
  uint32_t uploadSize_ = 0;
  uint32_t uploadRecv_ = 0;
  uint32_t uploadStart_ = 0;
  uint32_t uploadExpectedBytes_ = 0;
  int uploadW_ = 0;
  int uploadH_ = 0;

  // Кэш полосы фона: ширина из файла, буфер — под длинную сторону панели.
  uint16_t strip_[PANEL_SIDE_LONG * kStripRows];
  int stripSlot_ = -1;
  int stripFirstRow_ = -1;
  int stripRows_ = 0;
};

extern SpriteStore sprites;

#endif
