#ifndef UI_GFX_H
#define UI_GFX_H

#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SPITFT.h>
#include <stdint.h>

#include "qr_gen.h"
#include "weather_service.h"

class AACanvas : public Adafruit_GFX {
public:
  AACanvas(int16_t w, int16_t h);
  ~AACanvas();

  // Alloca il framebuffer RGB565 (150 KB) in 8 MB OPI PSRAM (fallback automatico DRAM)
  bool begin();
  bool isReady() const { return _buf != nullptr; }
  bool isInPsram() const { return _inPsram; }

  // Override Adafruit_GFX per rendering veloce su buffer
  void drawPixel(int16_t x, int16_t y, uint16_t color) override;
  void fillScreen(uint16_t color) override;
  void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override;
  void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override;
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override;

  // Trasferimento su display SPI (schermo intero o solo rettangolo sporco)
  void pushFull(Adafruit_SPITFT& tft);
  void pushRect(Adafruit_SPITFT& tft, int16_t x, int16_t y, int16_t w, int16_t h);

  // Blending RGB565
  static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha);
  static uint16_t rgb888to565(uint8_t r, uint8_t g, uint8_t b);
  void blendPixel(int16_t x, int16_t y, uint16_t color, uint8_t alpha);

  // Primitive SDF Anti-Aliased (zero scalettatura / effetto pixelato)
  void fillCircleAA(float cx, float cy, float r, uint16_t color);
  void drawCircleAA(float cx, float cy, float r, float thickness, uint16_t color);
  void fillRoundRectAA(float x, float y, float w, float h, float r, uint16_t color);
  void drawRoundRectAA(float x, float y, float w, float h, float r, float thickness, uint16_t color);
  void drawCapsuleAA(float x0, float y0, float x1, float y1, float radius, uint16_t color);
  void drawArcAA(float cx, float cy, float r, float startDeg, float endDeg, float thickness, uint16_t color);

  // Pannello morbido arrotondato anti-aliased veloce (calcola SDF solo nei 4 angoli, zero drop-shadow pesanti)
  void drawTechPanel(int16_t x, int16_t y, int16_t w, int16_t h,
                     uint16_t fill, uint16_t border,
                     bool active = false, uint16_t accentCol = 0,
                     float radius = 14.0f);

  // Barra di progresso pill con estremità arrotondate morbide
  void drawPillProgress(int16_t x, int16_t y, int16_t w, int16_t h,
                        float progress, uint16_t trackCol, uint16_t fillCol);

  // Card arrotondata morbida anti-aliased
  void drawCard(int16_t x, int16_t y, int16_t w, int16_t h, float r,
                uint16_t fill, uint16_t border, uint16_t shadow);

  // Testo centrato e vincolato dentro un box (impossibile uscire dai bordi)
  void drawFittedText(const char* text, int16_t boxX, int16_t boxY,
                      int16_t boxW, int16_t boxH,
                      const GFXfont* primaryFont, const GFXfont* fallbackFont,
                      uint16_t color, int16_t padX = 8);

  // Testo allineato a sinistra e centrato verticalmente dentro un box
  void drawLeftTextInBox(const char* text, int16_t boxX, int16_t boxY,
                         int16_t boxW, int16_t boxH,
                         const GFXfont* font, uint16_t color);

  // Testo allineato a destra e centrato verticalmente dentro un box
  void drawRightTextInBox(const char* text, int16_t boxX, int16_t boxY,
                          int16_t boxW, int16_t boxH,
                          const GFXfont* font, uint16_t color);

  // Cifre vettoriali arrotondate anti-aliased (stile Braun / Teenage Engineering)
  void drawRoundedDigitAA(uint8_t digit, float x, float y, float w, float h,
                          float stroke, uint16_t color);
  void drawTimeDisplayAA(uint8_t leftVal, uint8_t rightVal,
                         int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                         float digitW, float digitH, float stroke,
                         uint16_t digitCol, uint16_t colonCol);

  // Icone vettoriali anti-aliased (Home + Menu 3x2 + Meteo)
  void drawWifiIconAA(float cx, float cy, float size, uint16_t color, bool connected);
  void drawThermoIconAA(float cx, float cy, float size, uint16_t color);
  void drawDropIconAA(float cx, float cy, float size, uint16_t color);
  void drawPlayIconAA(float cx, float cy, float size, uint16_t color);
  void drawPauseIconAA(float cx, float cy, float size, uint16_t color);

  void drawBulbIconAA(float cx, float cy, float size, uint16_t color);
  void drawBellIconAA(float cx, float cy, float size, uint16_t color);
  void drawWeatherIconAA(float cx, float cy, float size, WeatherIcon icon,
                         uint16_t sunCol, uint16_t cloudCol, uint16_t rainCol);
  void drawTimerIconAA(float cx, float cy, float size, uint16_t color);
  void drawStopwatchIconAA(float cx, float cy, float size, uint16_t color);
  void drawGearIconAA(float cx, float cy, float size, uint16_t color);
  void drawGlobeIconAA(float cx, float cy, float size, uint16_t color);
  void drawBreathIconAA(float cx, float cy, float size, uint16_t color);
  void drawSpeedIconAA(float cx, float cy, float size, uint16_t color);
  void drawCalendarIconAA(float cx, float cy, float size, uint16_t color);
  void drawQrLinkIconAA(float cx, float cy, float size, uint16_t color);

  // Rendering QR Code nitido centrato in un box
  void drawQrCode(const QrCode& qr, int16_t boxX, int16_t boxY, int16_t boxW, int16_t boxH,
                  uint16_t fgColor, uint16_t bgColor);

private:
  uint16_t* _buf;
  bool _inPsram;
};

#endif // UI_GFX_H
