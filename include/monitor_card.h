#ifndef MONITOR_CARD_H
#define MONITOR_CARD_H

struct MonitorCardLayout {
  bool stacked;
  int scale;
  int valueY;
  int graphY;
  int graphH;
  int barH;
};

inline MonitorCardLayout monitorCardLayout(int width, int height, bool big,
                                          int valueGlyphs, bool graphUseful) {
  MonitorCardLayout c = {};
  c.stacked = height >= 38;
  c.scale = big && height >= 54 && valueGlyphs * 16 <= width - 4 ? 2 : 1;
  const int valueH = 16 * c.scale;
  const int textBottom = c.stacked ? 20 + valueH : 17;
  const int spare = height - textBottom - 7;
  if (graphUseful && c.stacked && width >= 64 && spare >= 18) {
    c.graphH = spare / 2 > 18 ? spare / 2 : 18;
    c.graphY = height - 3 - c.graphH;
  }
  c.barH = !big && !c.graphH && height >= 22 ? 2 : 0;
  const int valueBottom = c.graphH ? c.graphY - 4 : height - 2 - (c.barH ? 5 : 0);
  c.valueY = c.stacked ? 19 + (valueBottom - 19 - valueH) / 2 : 1;
  return c;
}

#endif
