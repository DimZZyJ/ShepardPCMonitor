#include "sprites.h"

#include <LittleFS.h>

SpriteStore sprites;

namespace {

const char* kBgPaths[SPRITE_BG_SLOTS] = {"/bg0.raw", "/bg1.raw", "/bg2.raw", "/bg3.raw"};
const char* kIconPaths[SPRITE_ICON_SLOTS] = {"/ic0.raw", "/ic1.raw", "/ic2.raw", "/ic3.raw",
                                             "/ic4.raw", "/ic5.raw", "/ic6.raw", "/ic7.raw"};

uint16_t readU16LE(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

void pushRgb565(TFT_eSPI& tft, int x, int y, int w, int h, uint16_t* pixels) {
  const bool previousSwap = tft.getSwapBytes();
  // Файлы содержат RGB565 little-endian; SPI требует старший байт первым.
  tft.setSwapBytes(true);
  tft.pushImage(x, y, w, h, pixels);
  tft.setSwapBytes(previousSwap);
}

}  // namespace

String SpriteStore::pathFor(const String& kind, int slot) const {
  if (kind == "bg") return kBgPaths[slot];
  if (kind == "icon") return kIconPaths[slot];
  return "";
}

bool SpriteStore::begin() {
  mounted_ = LittleFS.begin(true, "/littlefs", 10, "storage");
  Serial.printf("[FS] LittleFS: %s\n", mounted_ ? "смонтирован" : "недоступен");
  if (!mounted_) return false;

  for (int i = 0; i < SPRITE_BG_SLOTS; i++) {
    // Размер фона проверяем по заголовку файла: он должен влезать в стрип-буфер
    // (ширина не больше длинной стороны панели), соответствие экрану — в bgUsable.
    const bool ok = loadHeader(kBgPaths[i], bgW_[i], bgH_[i], bgPixels_[i]) &&
                    bgW_[i] <= PANEL_SIDE_LONG;
    bgPresent_[i] = ok;
  }
  for (int i = 0; i < SPRITE_ICON_SLOTS; i++) {
    File f = LittleFS.open(kIconPaths[i], "r");
    if (f) {
      int w = 0, h = 0;
      uint32_t pixels = 0;
      iconPresent_[i] = loadHeader(kIconPaths[i], w, h, pixels);
      f.close();
    }
  }
  return true;
}

bool SpriteStore::loadHeader(const String& path, int& w, int& h, uint32_t& pixels) {
  File f = LittleFS.open(path.c_str(), "r");
  if (!f) return false;
  uint8_t head[4];
  const bool readOk = f.read(head, 4) == 4;
  const uint32_t size = f.size();
  f.close();
  if (!readOk) return false;
  w = readU16LE(head);
  h = readU16LE(head + 2);
  pixels = static_cast<uint32_t>(w) * h;
  return w > 0 && h > 0 &&
         size == static_cast<uint32_t>(4 + pixels * 2);
}

void SpriteStore::tick() {
  if (uploading_ && millis() - uploadStart_ > SPRITE_UPLOAD_TIMEOUT_MS) {
    Serial.println("[FS] Загрузка спрайта прервана по таймауту");
    abortUpload();
  }
}

bool SpriteStore::hasBg(int slot) const {
  return slot >= 0 && slot < SPRITE_BG_SLOTS && bgPresent_[slot];
}

bool SpriteStore::bgUsable(int slot) const {
  return hasBg(slot) && bgW_[slot] == SCREEN_W && bgH_[slot] == SCREEN_H;
}

bool SpriteStore::hasIcon(int slot) const {
  return slot >= 0 && slot < SPRITE_ICON_SLOTS && iconPresent_[slot];
}

bool SpriteStore::beginUpload(const String& kind, int slot, int w, int h, uint32_t size,
                              String& error) {
  if (!mounted_) {
    error = "fs";
    return false;
  }
  if (uploading_) abortUpload();

  const String path = pathFor(kind, slot);
  if (!path.length() || slot < 0) {
    error = "bad target";
    return false;
  }

  uint32_t expected = 0;
  if (kind == "bg") {
    if (w != SCREEN_W || h != SCREEN_H) {
      error = "bg must be " + String(SCREEN_W) + "x" + String(SCREEN_H);
      return false;
    }
    expected = 4 + static_cast<uint32_t>(w) * h * 2;
  } else {
    if (w < 1 || h < 1 || w > SPRITE_ICON_MAX || h > SPRITE_ICON_MAX) {
      error = "icon too large";
      return false;
    }
    expected = 4 + static_cast<uint32_t>(w) * h * 2;
  }
  if (size != expected) {
    error = "size mismatch";
    return false;
  }

  // Пишем во временный файл и переименовываем: прерванная загрузка не должна
  // затирать рабочий фон.
  upload_ = LittleFS.open(path + ".part", "w");
  if (!upload_) {
    error = "open failed";
    return false;
  }
  const uint8_t head[4] = {static_cast<uint8_t>(w & 0xFF), static_cast<uint8_t>(w >> 8),
                           static_cast<uint8_t>(h & 0xFF), static_cast<uint8_t>(h >> 8)};
  if (!upload_.write(head, 4)) {
    upload_.close();
    error = "write failed";
    return false;
  }

  uploadPath_ = path;
  uploadKind_ = kind == "bg" ? 0 : 1;
  uploadSlot_ = slot;
  uploadSize_ = size;
  uploadExpectedBytes_ = expected;
  uploadRecv_ = 4;
  uploadW_ = w;
  uploadH_ = h;
  uploadStart_ = millis();
  uploading_ = true;
  return true;
}

bool SpriteStore::appendChunk(const uint8_t* data, size_t len) {
  if (!uploading_) return false;
  if (uploadRecv_ + len > uploadExpectedBytes_) {
    abortUpload();
    return false;
  }
  if (!upload_.write(data, len)) {
    abortUpload();
    return false;
  }
  uploadRecv_ += len;
  uploadStart_ = millis();
  return true;
}

void SpriteStore::abortUpload() {
  if (upload_) {
    upload_.close();
    LittleFS.remove(uploadPath_ + ".part");
  }
  uploading_ = false;
  uploadSlot_ = -1;
}

bool SpriteStore::endUpload(String& error) {
  if (!uploading_) {
    error = "not uploading";
    return false;
  }
  upload_.close();
  uploading_ = false;

  if (uploadRecv_ != uploadExpectedBytes_) {
    LittleFS.remove(uploadPath_ + ".part");
    error = "incomplete";
    return false;
  }
  if (!LittleFS.remove(uploadPath_) && LittleFS.exists(uploadPath_)) {
    error = "replace failed";
    return false;
  }
  if (!LittleFS.rename(uploadPath_ + ".part", uploadPath_)) {
    error = "rename failed";
    return false;
  }

  if (uploadKind_ == 0) {
    bgPresent_[uploadSlot_] = true;
    bgW_[uploadSlot_] = uploadW_;
    bgH_[uploadSlot_] = uploadH_;
    stripSlot_ = -1;  // фон перезаписан — кэш стрипа протух
  }
  if (uploadKind_ == 1) iconPresent_[uploadSlot_] = true;
  Serial.printf("[FS] Спрайт загружен: %s (%u байт)\n", uploadPath_.c_str(), uploadRecv_);
  uploadSlot_ = -1;
  return true;
}

bool SpriteStore::ensureStrip(int slot, int firstRow) {
  if (stripSlot_ == slot && stripFirstRow_ == firstRow) return stripRows_ > 0;

  File f = LittleFS.open(kBgPaths[slot], "r");
  uint8_t head[4];
  if (!f || f.read(head, 4) != 4) {
    stripSlot_ = stripFirstRow_ = stripRows_ = -1;
    if (f) f.close();
    return false;
  }
  // Строки файла идут с шириной из заголовка: после смены ориентации экрана
  // она отличается от SCREEN_W, но bgUsable это пары не допускает.
  const int fw = readU16LE(head);
  const int fh = readU16LE(head + 2);
  const int rows = (fw < 1 || fw > PANEL_SIDE_LONG) ? 0 : min(kStripRows, fh - firstRow);
  if (rows <= 0 || !f.seek(4 + static_cast<size_t>(firstRow) * fw * 2)) {
    f.close();
    stripSlot_ = stripFirstRow_ = stripRows_ = -1;
    return false;
  }
  const size_t got = f.read(reinterpret_cast<uint8_t*>(strip_),
                            static_cast<size_t>(rows) * fw * 2);
  f.close();
  stripSlot_ = slot;
  stripFirstRow_ = firstRow;
  stripRows_ = (got == static_cast<size_t>(rows) * fw * 2) ? rows : 0;
  return stripRows_ > 0;
}

bool SpriteStore::drawBgStrip(TFT_eSprite& target, int slot, int firstRow) {
  if (!bgUsable(slot) || !ensureStrip(slot, firstRow)) return false;
  target.setSwapBytes(true);
  target.pushImage(0, 0, SCREEN_W, stripRows_, strip_);
  return true;
}

bool SpriteStore::drawBgRegion(TFT_eSPI& tft, int x, int y, int w, int h, int slot) {
  if (!bgUsable(slot) || w <= 0 || h <= 0) return false;

  int x1 = x;
  int x2 = x + w;
  int y1 = y;
  int y2 = y + h;
  if (x1 < 0) x1 = 0;
  if (y1 < 0) y1 = 0;
  if (x2 > SCREEN_W) x2 = SCREEN_W;
  if (y2 > SCREEN_H) y2 = SCREEN_H;
  if (x1 >= x2 || y1 >= y2) return false;

  for (int row = y1; row < y2;) {
    const int stripStart = (row / kStripRows) * kStripRows;
    if (!ensureStrip(slot, stripStart)) return false;
    const int last = min(stripStart + kStripRows, y2);
    if (x1 == 0 && x2 == SCREEN_W) {
      // Область на всю ширину — можно отдать целый блок строк.
      pushRgb565(tft, 0, row, SCREEN_W, last - row,
                 strip_ + static_cast<size_t>(row - stripStart) * SCREEN_W);
    } else {
      for (int r = row; r < last; r++) {
        pushRgb565(tft, x1, r, x2 - x1, 1,
                   strip_ + static_cast<size_t>(r - stripStart) * SCREEN_W + x1);
      }
    }
    row = last;
  }
  return true;
}

bool SpriteStore::drawIconCentered(TFT_eSPI& tft, int cx, int cy, int slot) {
  if (!hasIcon(slot)) return false;

  int w = 0, h = 0;
  uint32_t pixels = 0;
  if (!loadHeader(kIconPaths[slot], w, h, pixels)) return false;

  // Статический буфер: 8 КБ стека loopTask не рассчитаны на 2 КБ локальных данных.
  static uint16_t buf[SPRITE_ICON_MAX * SPRITE_ICON_MAX];
  File f = LittleFS.open(kIconPaths[slot], "r");
  if (!f) return false;
  if (!f.seek(4)) {
    f.close();
    return false;
  }
  const size_t want = static_cast<size_t>(w) * h * 2;
  const bool ok = f.read(reinterpret_cast<uint8_t*>(buf), want) == want;
  f.close();
  if (!ok) return false;

  pushRgb565(tft, cx - w / 2, cy - h / 2, w, h, buf);
  return true;
}

bool SpriteStore::openRaw(const String& kind, int slot, File& out) {
  if (!mounted_) return false;
  const String path = pathFor(kind, slot);
  if (!path.length()) return false;
  if (kind == "bg" ? !hasBg(slot) : !hasIcon(slot)) return false;
  out = LittleFS.open(path.c_str(), "r");
  return static_cast<bool>(out);
}

String SpriteStore::statusJson() const {
  String out = "{\"bg\":[";
  for (int i = 0; i < SPRITE_BG_SLOTS; i++) out += (i ? "," : "") + String(bgPresent_[i] ? "true" : "false");
  out += "],\"icon\":[";
  for (int i = 0; i < SPRITE_ICON_SLOTS; i++) out += (i ? "," : "") + String(iconPresent_[i] ? "true" : "false");
  out += "]}";
  return out;
}
