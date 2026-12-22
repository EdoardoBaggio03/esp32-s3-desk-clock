#include "ui_gfx.h"

#include <esp_heap_caps.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static inline float clampf_ui(float v, float lo, float hi) {
  return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline uint8_t covToAlpha(float d) {
  float cov = clampf_ui(0.5f - d, 0.0f, 1.0f);
  return (uint8_t)(cov * 255.0f + 0.5f);
}

// ==========================================
// COSTRUTTORE / ALLOCAZIONE BUFFER
// ==========================================
AACanvas::AACanvas(int16_t w, int16_t h)
    : Adafruit_GFX(w, h), _buf(nullptr), _inPsram(false) {}

AACanvas::~AACanvas() {
  if (_buf) {
    free(_buf);
    _buf = nullptr;
  }
  _inPsram = false;
}

bool AACanvas::begin() {
  if (_buf) return true;
  const size_t bytes = (size_t)_width * (size_t)_height * sizeof(uint16_t);
  _buf = static_cast<uint16_t*>(
      heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (_buf) {
    _inPsram = true;
  } else {
    _buf = static_cast<uint16_t*>(malloc(bytes));
    _inPsram = false;
  }
  if (_buf) {
    memset(_buf, 0, bytes);
    return true;
  }
  return false;
}

// ==========================================
// PRIMITIVE VELOCI SU BUFFER
// ==========================================
void AACanvas::drawPixel(int16_t x, int16_t y, uint16_t color) {
  if (!_buf || x < 0 || y < 0 || x >= _width || y >= _height) return;
  _buf[(int32_t)y * _width + x] = color;
}

void AACanvas::fillScreen(uint16_t color) {
  if (!_buf) return;
  const uint32_t count = (uint32_t)_width * (uint32_t)_height;
  for (uint32_t i = 0; i < count; i++) {
    _buf[i] = color;
  }
}

void AACanvas::writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
  if (!_buf || y < 0 || y >= _height || w <= 0) return;
  if (x < 0) { w += x; x = 0; }
  if (x + w > _width) w = _width - x;
  if (w <= 0) return;
  uint16_t* row = &_buf[(int32_t)y * _width + x];
  for (int16_t i = 0; i < w; i++) {
    row[i] = color;
  }
}

void AACanvas::writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
  if (!_buf || x < 0 || x >= _width || h <= 0) return;
  if (y < 0) { h += y; y = 0; }
  if (y + h > _height) h = _height - y;
  if (h <= 0) return;
  uint16_t* p = &_buf[(int32_t)y * _width + x];
  for (int16_t i = 0; i < h; i++) {
    *p = color;
    p += _width;
  }
}

void AACanvas::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
  if (!_buf || w <= 0 || h <= 0) return;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > _width)  w = _width - x;
  if (y + h > _height) h = _height - y;
  if (w <= 0 || h <= 0) return;

  for (int16_t row = 0; row < h; row++) {
    uint16_t* dst = &_buf[(int32_t)(y + row) * _width + x];
    for (int16_t col = 0; col < w; col++) {
      dst[col] = color;
    }
  }
}

// ==========================================
// TRASFERIMENTO SPI AL DISPLAY
// ==========================================
void AACanvas::pushFull(Adafruit_SPITFT& tft) {
  if (!_buf) return;
  tft.startWrite();
  tft.setAddrWindow(0, 0, _width, _height);
  tft.writePixels(_buf, (uint32_t)_width * (uint32_t)_height, true);
  tft.endWrite();
}

void AACanvas::pushRect(Adafruit_SPITFT& tft, int16_t x, int16_t y, int16_t w, int16_t h) {
  if (!_buf || w <= 0 || h <= 0) return;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > _width)  w = _width - x;
  if (y + h > _height) h = _height - y;
  if (w <= 0 || h <= 0) return;

  tft.startWrite();
  tft.setAddrWindow(x, y, w, h);
  if (x == 0 && w == _width) {
    // Striscia contigua a larghezza piena: singolo burst SPI velocissimo
    tft.writePixels(&_buf[(int32_t)y * _width], (uint32_t)_width * (uint32_t)h, true);
  } else {
    for (int16_t row = 0; row < h; row++) {
      tft.writePixels(&_buf[(int32_t)(y + row) * _width + x], (uint32_t)w, true);
    }
  }
  tft.endWrite();
}

// ==========================================
// ALPHA BLENDING RGB565
// ==========================================
uint16_t AACanvas::blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
  if (alpha == 0) return bg;
  if (alpha == 255) return fg;
  const uint16_t a = (uint16_t)alpha + 1;
  const uint16_t inv = 256 - a;

  const uint16_t fgR = (fg >> 11) & 0x1F;
  const uint16_t fgG = (fg >> 5)  & 0x3F;
  const uint16_t fgB =  fg        & 0x1F;

  const uint16_t bgR = (bg >> 11) & 0x1F;
  const uint16_t bgG = (bg >> 5)  & 0x3F;
  const uint16_t bgB =  bg        & 0x1F;

  const uint16_t outR = (fgR * a + bgR * inv) >> 8;
  const uint16_t outG = (fgG * a + bgG * inv) >> 8;
  const uint16_t outB = (fgB * a + bgB * inv) >> 8;

  return (outR << 11) | (outG << 5) | outB;
}

uint16_t AACanvas::rgb888to565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

void AACanvas::blendPixel(int16_t x, int16_t y, uint16_t color, uint8_t alpha) {
  if (!_buf || alpha == 0 || x < 0 || y < 0 || x >= _width || y >= _height) return;
  uint16_t& dst = _buf[(int32_t)y * _width + x];
  dst = (alpha == 255) ? color : blend565(color, dst, alpha);
}

// ==========================================
// PRIMITIVE SDF ANTI-ALIASED
// ==========================================
void AACanvas::fillCircleAA(float cx, float cy, float r, uint16_t color) {
  if (!_buf || r <= 0.0f) return;
  const int16_t x0 = (int16_t)floorf(cx - r - 1.0f);
  const int16_t x1 = (int16_t)ceilf(cx + r + 1.0f);
  const int16_t y0 = (int16_t)floorf(cy - r - 1.0f);
  const int16_t y1 = (int16_t)ceilf(cy + r + 1.0f);

  for (int16_t py = y0; py <= y1; py++) {
    if (py < 0 || py >= _height) continue;
    const float dy = (float)py - cy;
    for (int16_t px = x0; px <= x1; px++) {
      if (px < 0 || px >= _width) continue;
      const float dx = (float)px - cx;
      const float d = sqrtf(dx * dx + dy * dy) - r;
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

void AACanvas::drawCircleAA(float cx, float cy, float r, float thickness, uint16_t color) {
  if (!_buf || r <= 0.0f || thickness <= 0.0f) return;
  const float halfT = thickness * 0.5f;
  const float outer = r + halfT + 1.0f;
  const float inner = fmaxf(0.0f, r - halfT - 1.5f);
  const float innerSq = inner * inner;
  const float outerSq = outer * outer;

  const int16_t x0 = (int16_t)floorf(cx - outer);
  const int16_t x1 = (int16_t)ceilf(cx + outer);
  const int16_t y0 = (int16_t)floorf(cy - outer);
  const int16_t y1 = (int16_t)ceilf(cy + outer);

  for (int16_t py = y0; py <= y1; py++) {
    if (py < 0 || py >= _height) continue;
    const float dy = (float)py - cy;
    const float dySq = dy * dy;
    for (int16_t px = x0; px <= x1; px++) {
      if (px < 0 || px >= _width) continue;
      const float dx = (float)px - cx;
      const float distSq = dx * dx + dySq;
      if (distSq > outerSq || distSq < innerSq) continue;
      const float d = fabsf(sqrtf(distSq) - r) - halfT;
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

static inline float sdRoundBox(float px, float py, float cx, float cy,
                               float bx, float by, float r) {
  const float qx = fabsf(px - cx) - (bx - r);
  const float qy = fabsf(py - cy) - (by - r);
  const float mx = fmaxf(qx, 0.0f);
  const float my = fmaxf(qy, 0.0f);
  return sqrtf(mx * mx + my * my) + fminf(fmaxf(qx, qy), 0.0f) - r;
}

void AACanvas::fillRoundRectAA(float x, float y, float w, float h, float r, uint16_t color) {
  if (!_buf || w <= 0.0f || h <= 0.0f) return;
  const float bx = w * 0.5f;
  const float by = h * 0.5f;
  const float cx = x + bx;
  const float cy = y + by;
  r = clampf_ui(r, 0.0f, fminf(bx, by));

  const int16_t ix0 = (int16_t)floorf(x - 1.0f);
  const int16_t ix1 = (int16_t)ceilf(x + w + 1.0f);
  const int16_t iy0 = (int16_t)floorf(y - 1.0f);
  const int16_t iy1 = (int16_t)ceilf(y + h + 1.0f);

  const int16_t solidX0 = (int16_t)ceilf(x + 1.0f);
  const int16_t solidX1 = (int16_t)floorf(x + w - 1.0f);
  const int16_t solidY0 = (int16_t)ceilf(y + r + 1.0f);
  const int16_t solidY1 = (int16_t)floorf(y + h - r - 1.0f);

  const int16_t coreX0 = (int16_t)ceilf(x + r + 1.0f);
  const int16_t coreX1 = (int16_t)floorf(x + w - r - 1.0f);

  for (int16_t py = iy0; py <= iy1; py++) {
    if (py < 0 || py >= _height) continue;
    const bool inMidBand = (py >= solidY0 && py <= solidY1);
    const bool inCoreY   = (py >= (int16_t)ceilf(y + 1.0f) && py <= (int16_t)floorf(y + h - 1.0f));

    for (int16_t px = ix0; px <= ix1; px++) {
      if (px < 0 || px >= _width) continue;
      if (inMidBand && px >= solidX0 && px <= solidX1) {
        _buf[(int32_t)py * _width + px] = color;
        continue;
      }
      if (inCoreY && px >= coreX0 && px <= coreX1) {
        _buf[(int32_t)py * _width + px] = color;
        continue;
      }
      const float d = sdRoundBox((float)px, (float)py, cx, cy, bx, by, r);
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

void AACanvas::drawRoundRectAA(float x, float y, float w, float h, float r,
                               float thickness, uint16_t color) {
  if (!_buf || w <= 0.0f || h <= 0.0f || thickness <= 0.0f) return;
  const float bx = w * 0.5f;
  const float by = h * 0.5f;
  const float cx = x + bx;
  const float cy = y + by;
  r = clampf_ui(r, 0.0f, fminf(bx, by));
  const float halfT = thickness * 0.5f;

  const int16_t ix0 = (int16_t)floorf(x - halfT - 1.0f);
  const int16_t ix1 = (int16_t)ceilf(x + w + halfT + 1.0f);
  const int16_t iy0 = (int16_t)floorf(y - halfT - 1.0f);
  const int16_t iy1 = (int16_t)ceilf(y + h + halfT + 1.0f);

  const float skipX = bx - r - halfT - 2.0f;
  const float skipY = by - r - halfT - 2.0f;

  for (int16_t py = iy0; py <= iy1; py++) {
    if (py < 0 || py >= _height) continue;
    const float ay = fabsf((float)py - cy);
    for (int16_t px = ix0; px <= ix1; px++) {
      if (px < 0 || px >= _width) continue;
      if (ay < skipY && fabsf((float)px - cx) < skipX) continue;
      const float sd = sdRoundBox((float)px, (float)py, cx, cy, bx, by, r);
      const float d = fabsf(sd) - halfT;
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

void AACanvas::drawCapsuleAA(float x0, float y0, float x1, float y1,
                             float radius, uint16_t color) {
  if (!_buf || radius <= 0.0f) return;
  const float minX = fminf(x0, x1) - radius - 1.0f;
  const float maxX = fmaxf(x0, x1) + radius + 1.0f;
  const float minY = fminf(y0, y1) - radius - 1.0f;
  const float maxY = fmaxf(y0, y1) + radius + 1.0f;

  const float bax = x1 - x0;
  const float bay = y1 - y0;
  const float baDot = bax * bax + bay * bay;

  const int16_t ix0 = (int16_t)floorf(minX);
  const int16_t ix1 = (int16_t)ceilf(maxX);
  const int16_t iy0 = (int16_t)floorf(minY);
  const int16_t iy1 = (int16_t)ceilf(maxY);

  for (int16_t py = iy0; py <= iy1; py++) {
    if (py < 0 || py >= _height) continue;
    const float pay = (float)py - y0;
    for (int16_t px = ix0; px <= ix1; px++) {
      if (px < 0 || px >= _width) continue;
      const float pax = (float)px - x0;
      float h = (baDot > 0.0001f) ? clampf_ui((pax * bax + pay * bay) / baDot, 0.0f, 1.0f) : 0.0f;
      const float dx = pax - bax * h;
      const float dy = pay - bay * h;
      const float d = sqrtf(dx * dx + dy * dy) - radius;
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

void AACanvas::drawArcAA(float cx, float cy, float r, float startDeg, float endDeg,
                         float thickness, uint16_t color) {
  if (!_buf || r <= 0.0f || thickness <= 0.0f) return;
  const float span = endDeg - startDeg;
  if (span >= 360.0f) {
    drawCircleAA(cx, cy, r, thickness, color);
    return;
  }
  if (span <= 0.0f) return;

  const float halfT = thickness * 0.5f;
  const float outer = r + halfT + 1.5f;
  const float inner = fmaxf(0.0f, r - halfT - 1.5f);
  const float outerSq = outer * outer;
  const float innerSq = inner * inner;

  const float radStart = startDeg * (3.14159265f / 180.0f);
  const float radEnd   = endDeg   * (3.14159265f / 180.0f);
  const float sx = cx + r * cosf(radStart);
  const float sy = cy + r * sinf(radStart);
  const float ex = cx + r * cosf(radEnd);
  const float ey = cy + r * sinf(radEnd);

  float normStart = fmodf(startDeg, 360.0f);
  if (normStart < 0.0f) normStart += 360.0f;

  const int16_t ix0 = (int16_t)floorf(cx - outer);
  const int16_t ix1 = (int16_t)ceilf(cx + outer);
  const int16_t iy0 = (int16_t)floorf(cy - outer);
  const int16_t iy1 = (int16_t)ceilf(cy + outer);

  for (int16_t py = iy0; py <= iy1; py++) {
    if (py < 0 || py >= _height) continue;
    const float dy = (float)py - cy;
    const float dySq = dy * dy;
    for (int16_t px = ix0; px <= ix1; px++) {
      if (px < 0 || px >= _width) continue;
      const float dx = (float)px - cx;
      const float distSq = dx * dx + dySq;
      if (distSq > outerSq || distSq < innerSq) continue;

      float ang = atan2f(dy, dx) * (180.0f / 3.14159265f);
      if (ang < 0.0f) ang += 360.0f;
      float rel = ang - normStart;
      if (rel < 0.0f) rel += 360.0f;

      float d;
      if (rel <= span) {
        d = fabsf(sqrtf(distSq) - r) - halfT;
      } else {
        const float dsx = (float)px - sx;
        const float dsy = (float)py - sy;
        const float dex = (float)px - ex;
        const float dey = (float)py - ey;
        const float d1 = sqrtf(dsx * dsx + dsy * dsy) - halfT;
        const float d2 = sqrtf(dex * dex + dey * dey) - halfT;
        d = fminf(d1, d2);
      }
      if (d < 0.5f) {
        blendPixel(px, py, color, covToAlpha(d));
      }
    }
  }
}

// ==========================================
// PANNELLO ARROTONDATO ANTI-ALIASED VELOCE + PILL PROGRESS
// Calcola l'SDF esclusivamente nei 4 quadratini d'angolo (r x r) e usa fillRect intero
// nel 95%+ dell'area interna: morbidezza sub-pixel senza penalità di frame-time!
// ==========================================
void AACanvas::drawTechPanel(int16_t x, int16_t y, int16_t w, int16_t h,
                             uint16_t fill, uint16_t border,
                             bool active, uint16_t accentCol,
                             float radius) {
  if (!_buf || w < 4 || h < 4) return;

  const float maxR = 0.5f * (float)((w < h) ? w : h);
  float r = clampf_ui(radius, 2.0f, maxR);
  const int16_t ir = (int16_t)ceilf(r);
  const bool hasBorder = (border != fill);

  // 1. Riempimento intero velocissimo delle fasce rettangolari centrali (zero float)
  const int16_t innerX0 = x + ir;
  const int16_t innerX1 = x + w - ir; // esclusivo
  const int16_t innerY0 = y + ir;
  const int16_t innerY1 = y + h - ir; // esclusivo

  if (innerX1 > innerX0) {
    const int16_t topOff = hasBorder ? 1 : 0;
    const int16_t midH   = h - (hasBorder ? 2 : 0);
    if (midH > 0) {
      fillRect(innerX0, y + topOff, innerX1 - innerX0, midH, fill);
    }
    if (hasBorder) {
      writeFastHLine(innerX0, y, innerX1 - innerX0, border);
      writeFastHLine(innerX0, y + h - 1, innerX1 - innerX0, border);
    }
  }

  if (innerY1 > innerY0) {
    const int16_t sideOff = hasBorder ? 1 : 0;
    const int16_t sideW   = ir - sideOff;
    if (sideW > 0) {
      fillRect(x + sideOff, innerY0, sideW, innerY1 - innerY0, fill);
      fillRect(innerX1, innerY0, sideW, innerY1 - innerY0, fill);
    }
    if (hasBorder) {
      writeFastVLine(x, innerY0, innerY1 - innerY0, border);
      writeFastVLine(x + w - 1, innerY0, innerY1 - innerY0, border);
    }
  }

  // 2. Anti-aliasing sub-pixel solo nei 4 angoli (continuità tangente perfetta con i bordi dritti)
  const float rad     = r;
  const float cLeft   = (float)x + r - 0.5f;
  const float cRight  = (float)(x + w) - r - 0.5f;
  const float cTop    = (float)y + r - 0.5f;
  const float cBottom = (float)(y + h) - r - 0.5f;

  auto renderCorner = [&](int16_t xStart, int16_t xEnd, int16_t yStart, int16_t yEnd,
                          float cx, float cy) {
    for (int16_t py = yStart; py < yEnd; py++) {
      if (py < 0 || py >= _height) continue;
      const float dy = (float)py - cy;
      const float dy2 = dy * dy;
      for (int16_t px = xStart; px < xEnd; px++) {
        if (px < 0 || px >= _width) continue;
        const float dx = (float)px - cx;
        const float dist = sqrtf(dx * dx + dy2);
        const float dOuter = dist - rad;
        if (dOuter >= 0.5f) continue;

        const uint8_t outerAlpha = covToAlpha(dOuter);
        if (!hasBorder) {
          blendPixel(px, py, fill, outerAlpha);
        } else {
          // Bordo morbido da 1.0 px sfumato verso il riempimento interno
          const float dInner = dist - (rad - 1.0f);
          if (dInner <= -0.5f) {
            _buf[(int32_t)py * _width + px] = fill;
          } else if (dInner >= 0.5f) {
            blendPixel(px, py, border, outerAlpha);
          } else {
            const uint8_t fillMix = covToAlpha(dInner);
            const uint16_t edgeCol = blend565(fill, border, fillMix);
            blendPixel(px, py, edgeCol, outerAlpha);
          }
        }
      }
    }
  };

  renderCorner(x, innerX0, y, innerY0, cLeft, cTop);
  renderCorner(innerX1, x + w, y, innerY0, cRight, cTop);
  renderCorner(x, innerX0, innerY1, y + h, cLeft, cBottom);
  renderCorner(innerX1, x + w, innerY1, y + h, cRight, cBottom);

  // 3. Pillola laterale morbida d'accento se il pannello è attivo (ben rientrata dalla curva)
  if (active && h >= 28) {
    const float pillH = clampf_ui((float)h * 0.46f, 12.0f, 38.0f);
    const float pillY = (float)y + ((float)h - pillH) * 0.5f;
    fillRoundRectAA((float)(x + 6), pillY, 3.2f, pillH, 1.6f, accentCol);
  }
}

void AACanvas::drawPillProgress(int16_t x, int16_t y, int16_t w, int16_t h,
                                float progress, uint16_t trackCol, uint16_t fillCol) {
  if (w <= 0 || h <= 0) return;
  const float r = (float)h * 0.5f;
  fillRoundRectAA((float)x, (float)y, (float)w, (float)h, r, trackCol);
  const float p = clampf_ui(progress, 0.0f, 1.0f);
  if (p > 0.005f) {
    const float fw = fmaxf((float)h, (float)w * p);
    fillRoundRectAA((float)x, (float)y, fminf((float)w, fw), (float)h, r, fillCol);
  }
}

void AACanvas::drawCard(int16_t x, int16_t y, int16_t w, int16_t h, float r,
                        uint16_t fill, uint16_t border, uint16_t shadow) {
  (void)shadow;
  drawTechPanel(x, y, w, h, fill, border, false, 0, (r > 2.0f) ? r : 14.0f);
}

// ==========================================
// TESTO CENTRATO CON GARANZIA ANTI-OVERFLOW
// ==========================================
void AACanvas::drawFittedText(const char* text, int16_t boxX, int16_t boxY,
                              int16_t boxW, int16_t boxH,
                              const GFXfont* primaryFont, const GFXfont* fallbackFont,
                              uint16_t color, int16_t padX) {
  if (!text || !text[0]) return;
  const int16_t maxW = boxW - (padX * 2);
  if (maxW <= 4) return;

  setTextWrap(false);
  setTextSize(1);
  setTextColor(color);

  const GFXfont* chosenFont = primaryFont;
  setFont(chosenFont);

  int16_t x1 = 0, y1 = 0;
  uint16_t tw = 0, th = 0;
  getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);

  if ((int16_t)tw > maxW && fallbackFont != nullptr) {
    chosenFont = fallbackFont;
    setFont(chosenFont);
    getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);
  }
  if ((int16_t)tw > maxW) {
    chosenFont = nullptr;
    setFont(nullptr);
    getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);
  }

  char safeBuf[48];
  const char* toDraw = text;
  if ((int16_t)tw > maxW) {
    size_t len = strlen(text);
    if (len >= sizeof(safeBuf)) len = sizeof(safeBuf) - 1;
    memcpy(safeBuf, text, len);
    safeBuf[len] = '\0';
    while (len > 3) {
      len--;
      safeBuf[len - 2] = '.';
      safeBuf[len - 1] = '.';
      safeBuf[len] = '\0';
      getTextBounds(safeBuf, 0, 0, &x1, &y1, &tw, &th);
      if ((int16_t)tw <= maxW) break;
    }
    toDraw = safeBuf;
  }

  const int16_t cx = boxX + (boxW - (int16_t)tw) / 2 - x1;
  const int16_t cy = boxY + (boxH - (int16_t)th) / 2 - y1;
  setCursor(cx, cy);
  print(toDraw);
}

void AACanvas::drawLeftTextInBox(const char* text, int16_t boxX, int16_t boxY,
                                 int16_t boxW, int16_t boxH,
                                 const GFXfont* font, uint16_t color) {
  if (!text || !text[0]) return;
  setTextWrap(false);
  setTextSize(1);
  setFont(font);
  setTextColor(color);

  int16_t x1 = 0, y1 = 0;
  uint16_t tw = 0, th = 0;
  getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);

  char safeBuf[48];
  const char* toDraw = text;
  if ((int16_t)tw > boxW) {
    size_t len = strlen(text);
    if (len >= sizeof(safeBuf)) len = sizeof(safeBuf) - 1;
    memcpy(safeBuf, text, len);
    safeBuf[len] = '\0';
    while (len > 3) {
      len--;
      safeBuf[len - 2] = '.';
      safeBuf[len - 1] = '.';
      safeBuf[len] = '\0';
      getTextBounds(safeBuf, 0, 0, &x1, &y1, &tw, &th);
      if ((int16_t)tw <= boxW) break;
    }
    toDraw = safeBuf;
  }

  const int16_t cx = boxX - x1;
  const int16_t cy = boxY + (boxH - (int16_t)th) / 2 - y1;
  setCursor(cx, cy);
  print(toDraw);
}

void AACanvas::drawRightTextInBox(const char* text, int16_t boxX, int16_t boxY,
                                  int16_t boxW, int16_t boxH,
                                  const GFXfont* font, uint16_t color) {
  if (!text || !text[0]) return;
  setTextWrap(false);
  setTextSize(1);
  setFont(font);
  setTextColor(color);

  int16_t x1 = 0, y1 = 0;
  uint16_t tw = 0, th = 0;
  getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);

  char safeBuf[48];
  const char* toDraw = text;
  if ((int16_t)tw > boxW) {
    size_t len = strlen(text);
    if (len >= sizeof(safeBuf)) len = sizeof(safeBuf) - 1;
    memcpy(safeBuf, text, len);
    safeBuf[len] = '\0';
    while (len > 3) {
      len--;
      safeBuf[len - 2] = '.';
      safeBuf[len - 1] = '.';
      safeBuf[len] = '\0';
      getTextBounds(safeBuf, 0, 0, &x1, &y1, &tw, &th);
      if ((int16_t)tw <= boxW) break;
    }
    toDraw = safeBuf;
  }

  const int16_t cx = boxX + boxW - (int16_t)tw - x1;
  const int16_t cy = boxY + (boxH - (int16_t)th) / 2 - y1;
  setCursor(cx, cy);
  print(toDraw);
}

// ==========================================
// CIFRE VETTORIALI ARROTONDATE ANTI-ALIASED
// ==========================================
void AACanvas::drawRoundedDigitAA(uint8_t digit, float x, float y, float w, float h,
                                  float stroke, uint16_t color) {
  const float rad = stroke * 0.5f;
  const float x0 = x + rad;
  const float x1 = x + w - rad;
  const float y0 = y + rad;
  const float y1 = y + h - rad;
  const float bw = x1 - x0;
  const float bh = y1 - y0;
  const float cx = (x0 + x1) * 0.5f;
  const float r = fminf(bw * 0.5f, bh * 0.34f);

  switch (digit) {
    case 0: {
      const float topCy = y0 + r;
      const float botCy = y1 - r;
      drawArcAA(cx, topCy, r, 180.0f, 360.0f, stroke, color);
      drawArcAA(cx, botCy, r, 0.0f, 180.0f, stroke, color);
      drawCapsuleAA(cx - r, topCy, cx - r, botCy, rad, color);
      drawCapsuleAA(cx + r, topCy, cx + r, botCy, rad, color);
      break;
    }
    case 1: {
      const float sx = cx + bw * 0.08f;
      drawCapsuleAA(sx, y0, sx, y1, rad, color);
      drawCapsuleAA(sx, y0, sx - bw * 0.36f, y0 + bh * 0.18f, rad, color);
      drawCapsuleAA(x0 + bw * 0.10f, y1, x1 - bw * 0.04f, y1, rad, color);
      break;
    }
    case 2: {
      const float topCy = y0 + r;
      drawArcAA(cx, topCy, r, 195.0f, 395.0f, stroke, color);
      const float endRad = 35.0f * (3.14159265f / 180.0f);
      const float ex = cx + r * cosf(endRad);
      const float ey = topCy + r * sinf(endRad);
      drawCapsuleAA(ex, ey, x0, y1, rad, color);
      drawCapsuleAA(x0, y1, x1, y1, rad, color);
      break;
    }
    case 3: {
      const float rTop = fminf(bh * 0.235f, bw * 0.50f);
      const float rBot = fminf(bh * 0.265f, bw * 0.52f);
      const float cTopY = y0 + rTop;
      const float cBotY = y1 - rBot;
      const float cTopX = x1 - rTop;
      const float cBotX = x1 - rBot;
      drawArcAA(cTopX, cTopY, rTop, 200.0f, 450.0f, stroke, color);
      drawCapsuleAA(cx - bw * 0.08f, cTopY + rTop, cTopX, cTopY + rTop, rad, color);
      drawArcAA(cBotX, cBotY, rBot, 270.0f, 520.0f, stroke, color);
      break;
    }
    case 4: {
      const float sx = x1 - bw * 0.22f;
      const float cy4 = y0 + bh * 0.67f;
      drawCapsuleAA(sx, y0, sx, y1, rad, color);
      drawCapsuleAA(sx, y0, x0, cy4, rad, color);
      drawCapsuleAA(x0, cy4, x1, cy4, rad, color);
      break;
    }
    case 5: {
      const float r5 = fminf(bh * 0.285f, bw * 0.54f);
      const float cx5 = x1 - r5;
      const float cy5 = y1 - r5;
      const float waistY = cy5 - r5;
      drawCapsuleAA(x1 - bw * 0.04f, y0, x0 + bw * 0.06f, y0, rad, color);
      drawCapsuleAA(x0 + bw * 0.06f, y0, x0 + bw * 0.03f, waistY, rad, color);
      drawCapsuleAA(x0 + bw * 0.03f, waistY, cx5, waistY, rad, color);
      drawArcAA(cx5, cy5, r5, 270.0f, 515.0f, stroke, color);
      break;
    }
    case 6: {
      const float r6 = fminf(bw * 0.5f, bh * 0.29f);
      const float botCy = y1 - r6;
      const float topCy = y0 + r6;
      drawCircleAA(cx, botCy, r6, stroke, color);
      drawCapsuleAA(cx - r6, botCy, cx - r6, topCy, rad, color);
      drawArcAA(cx, topCy, r6, 180.0f, 325.0f, stroke, color);
      break;
    }
    case 7: {
      drawCapsuleAA(x0, y0, x1, y0, rad, color);
      drawCapsuleAA(x1, y0, x0 + bw * 0.26f, y1, rad, color);
      break;
    }
    case 8: {
      const float rTop = fminf(bh * 0.235f, bw * 0.46f);
      const float rBot = fminf(bh * 0.265f, bw * 0.50f);
      const float topCy = y0 + rTop;
      const float botCy = y1 - rBot;
      drawCircleAA(cx, topCy, rTop, stroke, color);
      drawCircleAA(cx, botCy, rBot, stroke, color);
      break;
    }
    case 9: {
      const float r9 = fminf(bw * 0.5f, bh * 0.29f);
      const float topCy = y0 + r9;
      const float botCy = y1 - r9;
      drawCircleAA(cx, topCy, r9, stroke, color);
      drawCapsuleAA(cx + r9, topCy, cx + r9, botCy, rad, color);
      drawArcAA(cx, botCy, r9, 0.0f, 145.0f, stroke, color);
      break;
    }
    default:
      break;
  }
}

void AACanvas::drawTimeDisplayAA(uint8_t leftVal, uint8_t rightVal,
                                 int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                                 float digitW, float digitH, float stroke,
                                 uint16_t digitCol, uint16_t colonCol) {
  const float pairGap = digitW * 0.26f;
  const float colonW  = digitW * 0.44f;
  const float totalW  = (digitW * 4.0f) + (pairGap * 2.0f) + colonW;

  const float startX = (float)boxX + ((float)boxW - totalW) * 0.5f;
  const float startY = (float)boxY + ((float)boxH - digitH) * 0.5f;

  const uint8_t d0 = (leftVal / 10) % 10;
  const uint8_t d1 = leftVal % 10;
  const uint8_t d2 = (rightVal / 10) % 10;
  const uint8_t d3 = rightVal % 10;

  float x = startX;
  drawRoundedDigitAA(d0, x, startY, digitW, digitH, stroke, digitCol);
  x += digitW + pairGap;
  drawRoundedDigitAA(d1, x, startY, digitW, digitH, stroke, digitCol);
  x += digitW;

  const float colonX = x + colonW * 0.5f;
  const float dotR = stroke * 0.52f;
  fillCircleAA(colonX, startY + digitH * 0.33f, dotR, colonCol);
  fillCircleAA(colonX, startY + digitH * 0.67f, dotR, colonCol);

  x += colonW;
  drawRoundedDigitAA(d2, x, startY, digitW, digitH, stroke, digitCol);
  x += digitW + pairGap;
  drawRoundedDigitAA(d3, x, startY, digitW, digitH, stroke, digitCol);
}

// ==========================================
// ICONE VETTORIALI ANTI-ALIASED
// ==========================================
void AACanvas::drawWifiIconAA(float cx, float cy, float size, uint16_t color, bool connected) {
  const float baseY = cy + size * 0.38f;
  const float thick = fmaxf(1.4f, size * 0.14f);
  fillCircleAA(cx, baseY, thick * 0.72f, color);
  drawArcAA(cx, baseY, size * 0.38f, 225.0f, 315.0f, thick, color);
  drawArcAA(cx, baseY, size * 0.68f, 225.0f, 315.0f, thick, color);
  if (!connected) {
    drawCapsuleAA(cx - size * 0.45f, cy - size * 0.35f,
                  cx + size * 0.45f, cy + size * 0.42f, thick * 0.48f, color);
  }
}

void AACanvas::drawThermoIconAA(float cx, float cy, float size, uint16_t color) {
  const float bulbR = size * 0.24f;
  const float stemR = size * 0.11f;
  const float topY  = cy - size * 0.42f;
  const float bulbY = cy + size * 0.26f;
  drawCapsuleAA(cx, topY, cx, bulbY, stemR, color);
  fillCircleAA(cx, bulbY, bulbR, color);
}

void AACanvas::drawDropIconAA(float cx, float cy, float size, uint16_t color) {
  const float r = size * 0.27f;
  const float botY = cy + size * 0.16f;
  const float tipY = cy - size * 0.40f;
  fillCircleAA(cx, botY, r, color);
  drawCapsuleAA(cx, tipY, cx - r * 0.56f, botY - r * 0.18f, r * 0.44f, color);
  drawCapsuleAA(cx, tipY, cx + r * 0.56f, botY - r * 0.18f, r * 0.44f, color);
}

void AACanvas::drawPlayIconAA(float cx, float cy, float size, uint16_t color) {
  const float r = size * 0.14f;
  const float xL = cx - size * 0.28f;
  const float xR = cx + size * 0.34f;
  const float yT = cy - size * 0.36f;
  const float yB = cy + size * 0.36f;
  drawCapsuleAA(xL, yT, xL, yB, r, color);
  drawCapsuleAA(xL, yT, xR, cy, r, color);
  drawCapsuleAA(xL, yB, xR, cy, r, color);
  fillCircleAA(cx - size * 0.08f, cy, size * 0.20f, color);
}

void AACanvas::drawPauseIconAA(float cx, float cy, float size, uint16_t color) {
  const float r = size * 0.14f;
  const float dx = size * 0.20f;
  const float halfH = size * 0.32f;
  drawCapsuleAA(cx - dx, cy - halfH, cx - dx, cy + halfH, r, color);
  drawCapsuleAA(cx + dx, cy - halfH, cx + dx, cy + halfH, r, color);
}

void AACanvas::drawBulbIconAA(float cx, float cy, float size, uint16_t color) {
  const float r = size * 0.32f;
  const float bulbY = cy - size * 0.12f;
  const float t = fmaxf(1.8f, size * 0.10f);
  drawCircleAA(cx, bulbY, r, t, color);
  drawCapsuleAA(cx - size * 0.16f, cy + size * 0.26f, cx + size * 0.16f, cy + size * 0.26f, t * 0.55f, color);
  drawCapsuleAA(cx - size * 0.11f, cy + size * 0.42f, cx + size * 0.11f, cy + size * 0.42f, t * 0.50f, color);
}

void AACanvas::drawBellIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.8f, size * 0.10f);
  const float r = size * 0.28f;
  drawArcAA(cx, cy - size * 0.06f, r, 180.0f, 360.0f, t, color);
  drawCapsuleAA(cx - r, cy - size * 0.06f, cx - r * 1.15f, cy + size * 0.24f, t * 0.5f, color);
  drawCapsuleAA(cx + r, cy - size * 0.06f, cx + r * 1.15f, cy + size * 0.24f, t * 0.5f, color);
  drawCapsuleAA(cx - size * 0.38f, cy + size * 0.24f, cx + size * 0.38f, cy + size * 0.24f, t * 0.5f, color);
  fillCircleAA(cx, cy + size * 0.39f, t * 0.72f, color);
}

void AACanvas::drawWeatherIconAA(float cx, float cy, float size, WeatherIcon icon,
                                 uint16_t sunCol, uint16_t cloudCol, uint16_t rainCol) {
  const float t = fmaxf(1.6f, size * 0.075f);

  auto drawSun = [&](float sx, float sy, float sr) {
    fillCircleAA(sx, sy, sr, sunCol);
    for (int i = 0; i < 8; i++) {
      const float a = (float)i * (3.14159265f / 4.0f);
      const float r1 = sr * 1.38f;
      const float r2 = sr * 1.78f;
      drawCapsuleAA(sx + cosf(a) * r1, sy + sinf(a) * r1,
                    sx + cosf(a) * r2, sy + sinf(a) * r2, t * 0.45f, sunCol);
    }
  };

  auto drawCloud = [&](float x, float y, float s) {
    fillCircleAA(x - s * 0.22f, y + s * 0.06f, s * 0.22f, cloudCol);
    fillCircleAA(x + s * 0.02f, y - s * 0.08f, s * 0.28f, cloudCol);
    fillCircleAA(x + s * 0.26f, y + s * 0.08f, s * 0.20f, cloudCol);
    fillRoundRectAA(x - s * 0.30f, y + s * 0.04f, s * 0.62f, s * 0.24f, s * 0.12f, cloudCol);
  };

  switch (icon) {
    case WICON_SUN:
      drawSun(cx, cy, size * 0.24f);
      break;
    case WICON_PARTLY:
      drawSun(cx + size * 0.16f, cy - size * 0.16f, size * 0.17f);
      drawCloud(cx - size * 0.05f, cy + size * 0.08f, size * 0.85f);
      break;
    case WICON_CLOUD:
      drawCloud(cx, cy, size * 0.95f);
      break;
    case WICON_RAIN:
      drawCloud(cx, cy - size * 0.12f, size * 0.88f);
      drawCapsuleAA(cx - size * 0.20f, cy + size * 0.22f, cx - size * 0.28f, cy + size * 0.40f, t * 0.5f, rainCol);
      drawCapsuleAA(cx,                cy + size * 0.24f, cx - size * 0.08f, cy + size * 0.42f, t * 0.5f, rainCol);
      drawCapsuleAA(cx + size * 0.20f, cy + size * 0.22f, cx + size * 0.12f, cy + size * 0.40f, t * 0.5f, rainCol);
      break;
    case WICON_SNOW:
      drawCloud(cx, cy - size * 0.12f, size * 0.88f);
      fillCircleAA(cx - size * 0.20f, cy + size * 0.32f, t * 0.9f, rainCol);
      fillCircleAA(cx,                cy + size * 0.36f, t * 0.9f, rainCol);
      fillCircleAA(cx + size * 0.20f, cy + size * 0.32f, t * 0.9f, rainCol);
      break;
    case WICON_STORM:
      drawCloud(cx, cy - size * 0.14f, size * 0.88f);
      drawCapsuleAA(cx + size * 0.04f, cy + size * 0.14f, cx - size * 0.08f, cy + size * 0.30f, t * 0.55f, sunCol);
      drawCapsuleAA(cx - size * 0.08f, cy + size * 0.30f, cx + size * 0.06f, cy + size * 0.30f, t * 0.55f, sunCol);
      drawCapsuleAA(cx + size * 0.06f, cy + size * 0.30f, cx - size * 0.04f, cy + size * 0.46f, t * 0.55f, sunCol);
      break;
  }
}

void AACanvas::drawTimerIconAA(float cx, float cy, float size, uint16_t color) {
  // Clessidra minimal anti-aliased
  const float r = fmaxf(1.1f, size * 0.065f);
  const float hw = size * 0.30f;
  const float hh = size * 0.38f;
  drawCapsuleAA(cx - hw, cy - hh, cx + hw, cy - hh, r, color);
  drawCapsuleAA(cx - hw, cy + hh, cx + hw, cy + hh, r, color);
  drawCapsuleAA(cx - hw * 0.85f, cy - hh, cx + hw * 0.85f, cy + hh, r * 0.9f, color);
  drawCapsuleAA(cx + hw * 0.85f, cy - hh, cx - hw * 0.85f, cy + hh, r * 0.9f, color);
}

void AACanvas::drawStopwatchIconAA(float cx, float cy, float size, uint16_t color) {
  // Cronometro minimal con tasto superiore e lancetta
  const float t = fmaxf(1.6f, size * 0.09f);
  const float r = size * 0.33f;
  const float cY = cy + size * 0.06f;
  drawCircleAA(cx, cY, r, t, color);
  drawCapsuleAA(cx - size * 0.14f, cY - r - size * 0.14f,
                cx + size * 0.14f, cY - r - size * 0.14f, t * 0.55f, color);
  drawCapsuleAA(cx, cY - r - size * 0.12f, cx, cY - r, t * 0.48f, color);
  drawCapsuleAA(cx, cY, cx + r * 0.52f, cY - r * 0.42f, t * 0.50f, color);
  fillCircleAA(cx, cY, t * 0.72f, color);
}

void AACanvas::drawGearIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.8f, size * 0.10f);
  const float r = size * 0.24f;
  drawCircleAA(cx, cy, r, t, color);
  for (int i = 0; i < 6; i++) {
    const float a = (float)i * (3.14159265f / 3.0f);
    const float r1 = r + t * 0.35f;
    const float r2 = r + size * 0.16f;
    drawCapsuleAA(cx + cosf(a) * r1, cy + sinf(a) * r1,
                  cx + cosf(a) * r2, cy + sinf(a) * r2, t * 0.55f, color);
  }
}

void AACanvas::drawGlobeIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.6f, size * 0.085f);
  const float r = size * 0.38f;
  drawCircleAA(cx, cy, r, t, color);
  drawCapsuleAA(cx - r, cy, cx + r, cy, t * 0.45f, color);
  drawCapsuleAA(cx, cy - r, cx, cy + r, t * 0.45f, color);
  drawArcAA(cx - r * 0.45f, cy, r * 0.85f, 305.0f, 415.0f, t * 0.85f, color);
  drawArcAA(cx + r * 0.45f, cy, r * 0.85f, 125.0f, 235.0f, t * 0.85f, color);
}

void AACanvas::drawBreathIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.5f, size * 0.085f);
  fillCircleAA(cx, cy, size * 0.13f, color);
  drawCircleAA(cx, cy, size * 0.27f, t, color);
  drawCircleAA(cx, cy, size * 0.41f, t * 0.85f, color);
}

void AACanvas::drawSpeedIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.6f, size * 0.09f);
  // Tachimetro minimal con lancetta inclinata
  const float r = size * 0.38f;
  drawArcAA(cx, cy + size * 0.08f, r, 150.0f, 390.0f, t, color);
  fillCircleAA(cx, cy + size * 0.08f, t * 0.8f, color);
  drawCapsuleAA(cx, cy + size * 0.08f, cx + r * 0.58f, cy - r * 0.42f, t * 0.55f, color);
}

void AACanvas::drawCalendarIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.5f, size * 0.082f);
  const float w = size * 0.76f;
  const float h = size * 0.70f;
  const float x = cx - w * 0.5f;
  const float y = cy - h * 0.44f;
  const float r = fmaxf(2.5f, size * 0.14f);

  drawRoundRectAA(x, y, w, h, r, t, color);
  // Barra intestazione calendario
  drawCapsuleAA(x + t * 0.6f, y + h * 0.31f, x + w - t * 0.6f, y + h * 0.31f, t * 0.42f, color);
  // Due anelli superiori arrotondati
  drawCapsuleAA(cx - w * 0.24f, y - size * 0.10f, cx - w * 0.24f, y + size * 0.06f, t * 0.55f, color);
  drawCapsuleAA(cx + w * 0.24f, y - size * 0.10f, cx + w * 0.24f, y + size * 0.06f, t * 0.55f, color);
  // Punti evento interni
  const float dr = fmaxf(1.2f, size * 0.055f);
  fillCircleAA(cx - w * 0.20f, y + h * 0.56f, dr, color);
  fillCircleAA(cx + w * 0.02f, y + h * 0.56f, dr, color);
  fillCircleAA(cx + w * 0.24f, y + h * 0.56f, dr, color);
  fillCircleAA(cx - w * 0.20f, y + h * 0.77f, dr, color);
}

void AACanvas::drawQrLinkIconAA(float cx, float cy, float size, uint16_t color) {
  const float t = fmaxf(1.4f, size * 0.08f);
  const float box = size * 0.31f;
  const float off = size * 0.21f;
  const float r   = fmaxf(1.8f, size * 0.08f);

  // 3 finder arrotondati QR
  drawRoundRectAA(cx - off - box * 0.5f, cy - off - box * 0.5f, box, box, r, t, color);
  drawRoundRectAA(cx + off - box * 0.5f, cy - off - box * 0.5f, box, box, r, t, color);
  drawRoundRectAA(cx - off - box * 0.5f, cy + off - box * 0.5f, box, box, r, t, color);
  // Moduli dati arrotondati in basso a destra
  const float dr = fmaxf(1.3f, size * 0.06f);
  fillCircleAA(cx + off - dr * 1.4f, cy + off - dr * 1.4f, dr, color);
  fillCircleAA(cx + off + dr * 1.4f, cy + off - dr * 1.4f, dr, color);
  fillCircleAA(cx + off - dr * 1.4f, cy + off + dr * 1.4f, dr, color);
  fillCircleAA(cx + off + dr * 1.4f, cy + off + dr * 1.4f, dr, color);
}

// ==========================================
// QR CODE NITIDO CENTRATO IN BOX
// ==========================================
void AACanvas::drawQrCode(const QrCode& qr, int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                          uint16_t fgColor, uint16_t bgColor) {
  const uint8_t sz = qr.size();
  if (sz == 0) return;

  const int16_t minDim = (boxW < boxH) ? boxW : boxH;
  const int16_t quiet = 2; // 2 moduli di margine bianco
  const int16_t scale = minDim / (int16_t)(sz + quiet * 2);
  if (scale < 1) return;

  const int16_t qrPx = (int16_t)sz * scale;
  const int16_t startX = boxX + (boxW - qrPx) / 2;
  const int16_t startY = boxY + (boxH - qrPx) / 2;

  fillRect(startX - quiet * scale, startY - quiet * scale,
           qrPx + quiet * 2 * scale, qrPx + quiet * 2 * scale, bgColor);

  for (uint8_t y = 0; y < sz; y++) {
    for (uint8_t x = 0; x < sz; x++) {
      if (qr.getModule(x, y)) {
        fillRect(startX + (int16_t)x * scale, startY + (int16_t)y * scale, scale, scale, fgColor);
      }
    }
  }
}
