#include <WiFi.h>
#include <time.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <DHT.h>
#include <Adafruit_NeoPixel.h>

// Font vettoriali puliti (già inclusi in Adafruit GFX Library)
#include <Fonts/FreeSansBold24pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSans9pt7b.h>

// ==========================================
// 1. CONFIGURAZIONE WI-FI & SENSORE LUCE
// ==========================================
const char* WIFI_SSID = "Wing-Fibra";
const char* WIFI_PASS = "baggiocostantinis18082001";

// Fuso orario Italia (CET/CEST automatico)
const char* TZ_INFO = "CET-1CEST,M3.5.0,M10.5.0/3";

// Se coprendo l'LDR lo schermo si schiarisce invece di scurirsi, metti 'true'
#define LDR_INVERT false

// ==========================================
// 2. PINOUT DEFINITIVO ESP32-S3
// ==========================================
#define TFT_CS     10
#define TFT_RST    9
#define TFT_DC     8
#define TFT_MOSI   11
#define TFT_SCK    12
#define TFT_MISO   13
#define TFT_LED    14

#define ENC_CLK    15
#define ENC_DT     16
#define ENC_SW     17

#define LDR_PIN    3   // ADC1_CH2
#define DHT_PIN    5
#define DHT_TYPE   DHT22
#define LED_PIN    7   // WS2812B DIN (con resistenza 330 Ohm)
#define BUZZER_PIN 21  // Buzzer passivo

#define NUM_LEDS   6

// ==========================================
// 3. OGGETTI HARDWARE
// ==========================================
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);
DHT dht(DHT_PIN, DHT_TYPE);
Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

// ==========================================
// 4. PALETTE COLORI (RGB565) - STILE MINIMAL
// ==========================================
struct Theme {
  uint16_t bg;
  uint16_t card;
  uint16_t textPrimary;
  uint16_t textMuted;
  uint16_t accent;
  uint16_t divider;
  uint16_t okColor;
};

const Theme LIGHT_THEME = {
  0xF79E, // #F5F2EB Crema caldo
  0xEF3B, // #EAE4DA Card morbida
  0x2104, // #222222 Antracite
  0x73AE, // #757575 Grigio caldo
  0xE323, // #E5651A Arancione Braun
  0xDEDB, // #DCD9D0 Divisore
  0x3CA9  // #3D964D Verde salvia
};

const Theme DARK_THEME = {
  0x10A2, // #121414 Nero opaco
  0x2125, // #212428 Card scura
  0xF7BE, // #F5F5F0 Bianco caldo
  0x8C71, // #8C8E8C Grigio chiaro
  0xFC80, // #FF9000 Ambra caldo
  0x3186, // #333333 Divisore
  0x4D8B  // #4BB25C Verde morbido
};

bool darkMode = false;
Theme th = LIGHT_THEME;

// ==========================================
// 5. STATO APPLICAZIONE
// ==========================================
enum Page { PAGE_CLOCK = 0, PAGE_POMODORO = 1, PAGE_CLIMATE = 2 };
Page currentPage = PAGE_CLOCK;
bool needsFullRedraw = true;

// Sensori
float currentTemp = 21.0;
float currentHum = 50.0;
unsigned long lastDhtRead = 0;
unsigned long lastLdrRead = 0;
int smoothLdr = 2000;

// Orologio
int lastMinute = -1;
int lastSecond = -1;
bool wifiConnected = false;

// Pomodoro
int pomoMinutes = 25;
int pomoSecondsLeft = 25 * 60;
bool pomoRunning = false;
bool pomoEditMode = false; // Attivabile con doppio click
unsigned long lastPomoTick = 0;

// Encoder & Gestione Click / Doppio Click / Pressione Lunga
int lastEncClk = HIGH;
bool btnPressed = false;
bool longPressHandled = false;
unsigned long btnDownTime = 0;
int clickCount = 0;
unsigned long lastReleaseTime = 0;

const char* GIORNI[] = {"DOM", "LUN", "MAR", "MER", "GIO", "VEN", "SAB"};
const char* MESI[]   = {"GEN", "FEB", "MAR", "APR", "MAG", "GIU", "LUG", "AGO", "SET", "OTT", "NOV", "DIC"};

// ==========================================
// 6. AUDIO (BUZZER)
// ==========================================
void beepClick() {
  tone(BUZZER_PIN, 2400, 15);
}

void beepConfirm() {
  tone(BUZZER_PIN, 1800, 35);
  delay(45);
  tone(BUZZER_PIN, 2600, 50);
}

void beepAlarm() {
  for (int i = 0; i < 3; i++) {
    tone(BUZZER_PIN, 2000, 150);
    delay(220);
  }
}

// ==========================================
// 7. LED UNDERGLOW & LUMINOSITÀ AUTOMATICA
// ==========================================
void updateLighting() {
  int raw = analogRead(LDR_PIN);
  if (LDR_INVERT) raw = 4095 - raw;

  smoothLdr = (smoothLdr * 7 + raw * 3) / 10;

  int tftBri = map(constrain(smoothLdr, 300, 3600), 300, 3600, 50, 255);
  analogWrite(TFT_LED, tftBri);

  int ledBri = map(constrain(smoothLdr, 300, 3600), 300, 3600, 18, 85);
  if (darkMode) ledBri = min(ledBri, 35);

  strip.setBrightness(ledBri);
  uint32_t col = pomoRunning ? strip.Color(255, 100, 15) : strip.Color(255, 175, 80);
  for (int i = 0; i < NUM_LEDS; i++) {
    strip.setPixelColor(i, col);
  }
  strip.show();
}

// ==========================================
// 8. HELPER GRAFICI (CENTRATURA FONT PULITA)
// ==========================================
void drawCenteredText(const char* text, int centerX, int baselineY, const GFXfont* font, uint16_t color) {
  tft.setFont(font);
  tft.setTextSize(1);
  tft.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds(text, 0, baselineY, &x1, &y1, &w, &h);
  tft.setCursor(centerX - (w / 2) - x1, baselineY);
  tft.print(text);
}

void drawPageDots() {
  int startX = 140;
  int y = 228;
  for (int i = 0; i < 3; i++) {
    if (i == (int)currentPage) {
      tft.fillRoundRect(startX + i * 18 - 6, y - 3, 16, 6, 3, th.accent);
    } else {
      tft.fillCircle(startX + i * 18 + 2, y, 3, th.divider);
    }
  }
}

void drawWifiBadge(int x, int y, bool connected) {
  tft.fillRoundRect(x, y, 54, 22, 11, th.card);
  uint16_t dotCol = connected ? th.okColor : th.accent;
  tft.fillCircle(x + 12, y + 11, 4, dotCol);
  tft.setFont(&FreeSans9pt7b);
  tft.setTextSize(1);
  tft.setTextColor(th.textMuted);
  tft.setCursor(x + 22, y + 16);
  tft.print(connected ? "ON" : "NO");
}

// ==========================================
// 9. PAGINA 1: OROLOGIO MINIMAL
// ==========================================
void drawClockStatic() {
  tft.fillScreen(th.bg);

  // Badge Wi-Fi in alto a destra
  drawWifiBadge(248, 14, wifiConnected);

  // Card principale centrale per l'orologio
  tft.fillRoundRect(18, 46, 284, 96, 18, th.card);

  // Due mini-card arrotondate in basso per Temp & Umidità
  tft.fillRoundRect(18, 154, 136, 56, 14, th.card);
  tft.fillRoundRect(166, 154, 136, 56, 14, th.card);

  tft.setFont(&FreeSans9pt7b);
  tft.setTextColor(th.textMuted);
  tft.setCursor(32, 174);  tft.print("TEMP");
  tft.setCursor(180, 174); tft.print("UMIDITA");

  drawPageDots();
  lastMinute = -1;
}

void updateClockDynamic() {
  struct tm timeinfo;
  bool hasTime = getLocalTime(&timeinfo, 10);

  int h = hasTime ? timeinfo.tm_hour : 16;
  int m = hasTime ? timeinfo.tm_min  : 24;
  int s = hasTime ? timeinfo.tm_sec  : (millis() / 1000) % 60;

  // Aggiorna data in alto a sinistra e ora centrale al cambio minuto
  if (m != lastMinute) {
    lastMinute = m;

    // Data in alto a sinistra
    tft.fillRect(18, 12, 220, 26, th.bg);
    tft.setFont(&FreeSans9pt7b);
    tft.setTextColor(th.textMuted);
    tft.setCursor(22, 30);
    if (hasTime) {
      char dateBuf[24];
      snprintf(dateBuf, sizeof(dateBuf), "%s  %d %s",
               GIORNI[timeinfo.tm_wday], timeinfo.tm_mday, MESI[timeinfo.tm_mon]);
      tft.print(dateBuf);
    } else {
      tft.print("SINCRONIZZAZIONE...");
    }

    // Ora grande centrata nella card (senza effetto pixel)
    tft.fillRoundRect(30, 56, 260, 76, 12, th.card);
    char timeBuf[8];
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", h, m);
    drawCenteredText(timeBuf, 160, 112, &FreeSansBold24pt7b, th.textPrimary);
  }

  // Pallino secondi pulsante discreto in basso a destra nella card ora
  if (s != lastSecond) {
    lastSecond = s;
    uint16_t dotCol = (s % 2 == 0) ? th.accent : th.card;
    tft.fillCircle(284, 124, 4, dotCol);
  }

  // Valori Temperatura e Umidità nelle due card inferiori
  tft.fillRect(28, 178, 116, 28, th.card);
  char tBuf[12];
  snprintf(tBuf, sizeof(tBuf), "%.1f C", currentTemp);
  drawCenteredText(tBuf, 86, 200, &FreeSansBold12pt7b, th.textPrimary);

  tft.fillRect(176, 178, 116, 28, th.card);
  char hBuf[12];
  snprintf(hBuf, sizeof(hBuf), "%d%%", (int)currentHum);
  drawCenteredText(hBuf, 234, 200, &FreeSansBold12pt7b, th.textPrimary);
}

// ==========================================
// 10. PAGINA 2: POMODORO FOCUS
// ==========================================
void drawPomodoroStatic() {
  tft.fillScreen(th.bg);

  tft.setFont(&FreeSans9pt7b);
  tft.setTextColor(th.textMuted);
  tft.setCursor(22, 30);
  tft.print("POMODORO FOCUS");

  // Card centrale timer
  tft.fillRoundRect(24, 48, 272, 102, 18, th.card);

  drawPageDots();
}

void updatePomodoroDynamic() {
  int mm = pomoSecondsLeft / 60;
  int ss = pomoSecondsLeft % 60;

  // Ridisegna card centrale (con bordo arancione se in modalità modifica durata)
  tft.fillRoundRect(24, 48, 272, 102, 18, th.card);
  if (pomoEditMode) {
    tft.drawRoundRect(24, 48, 272, 102, 18, th.accent);
    tft.drawRoundRect(25, 49, 270, 100, 17, th.accent);
  }

  // Numeri timer
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", mm, ss);
  uint16_t numCol = (pomoRunning || pomoEditMode) ? th.accent : th.textPrimary;
  drawCenteredText(buf, 160, 106, &FreeSansBold24pt7b, numCol);

  // Barra di progresso arrotondata dentro la card
  int barX = 48, barY = 128, barW = 224, barH = 8;
  tft.fillRoundRect(barX, barY, barW, barH, 4, th.bg);
  float progress = (float)pomoSecondsLeft / (float)(pomoMinutes * 60);
  int fillW = max(8, (int)(barW * progress));
  tft.fillRoundRect(barX, barY, fillW, barH, 4, th.accent);

  // Pillola stato/azione in basso
  tft.fillRect(20, 162, 280, 44, th.bg);
  uint16_t pillBg = pomoRunning ? th.accent : th.card;
  uint16_t pillTxt = pomoRunning ? th.bg : th.textPrimary;
  tft.fillRoundRect(56, 166, 208, 36, 18, pillBg);

  if (pomoEditMode) {
    drawCenteredText("RUOTA MINUTI  |  CLICK OK", 160, 190, &FreeSans9pt7b, th.accent);
  } else if (pomoRunning) {
    drawCenteredText("IN CORSO  (CLICK PAUSA)", 160, 190, &FreeSans9pt7b, pillTxt);
  } else {
    drawCenteredText("START  |  2x CLICK DURATA", 160, 190, &FreeSans9pt7b, pillTxt);
  }
}

// ==========================================
// 11. PAGINA 3: AMBIENTE / CLIMA
// ==========================================
void drawClimateStatic() {
  tft.fillScreen(th.bg);

  tft.setFont(&FreeSans9pt7b);
  tft.setTextColor(th.textMuted);
  tft.setCursor(22, 30);
  tft.print("AMBIENTE STANZA");

  // Due grandi card arrotondate
  tft.fillRoundRect(18, 48, 136, 106, 18, th.card);
  tft.fillRoundRect(166, 48, 136, 106, 18, th.card);

  tft.setFont(&FreeSans9pt7b);
  tft.setTextColor(th.textMuted);
  drawCenteredText("TEMPERATURA", 86, 72, &FreeSans9pt7b, th.textMuted);
  drawCenteredText("UMIDITA", 234, 72, &FreeSans9pt7b, th.textMuted);

  drawPageDots();
}

void updateClimateDynamic() {
  // Valore Temperatura
  tft.fillRect(26, 86, 120, 56, th.card);
  char tBuf[10];
  snprintf(tBuf, sizeof(tBuf), "%.1f", currentTemp);
  drawCenteredText(tBuf, 80, 126, &FreeSansBold18pt7b, th.textPrimary);
  tft.setFont(&FreeSans9pt7b);
  tft.setTextColor(th.textMuted);
  tft.setCursor(124, 112);
  tft.print("C");

  // Valore Umidità
  tft.fillRect(174, 86, 120, 56, th.card);
  char hBuf[10];
  snprintf(hBuf, sizeof(hBuf), "%d%%", (int)currentHum);
  drawCenteredText(hBuf, 234, 126, &FreeSansBold18pt7b, th.textPrimary);

  // Pillola Comfort in basso
  tft.fillRoundRect(18, 168, 284, 38, 19, th.card);
  if (currentHum < 35) {
    tft.fillCircle(42, 187, 5, th.accent);
    drawCenteredText("ARIA SECCA", 168, 193, &FreeSans9pt7b, th.accent);
  } else if (currentHum > 65) {
    tft.fillCircle(42, 187, 5, th.accent);
    drawCenteredText("AMBIENTE UMIDO", 168, 193, &FreeSans9pt7b, th.accent);
  } else {
    tft.fillCircle(42, 187, 5, th.okColor);
    drawCenteredText("COMFORT IDEALE", 168, 193, &FreeSans9pt7b, th.textPrimary);
  }
}

// ==========================================
// 12. INPUT ENCODER (ROTAZIONE + CLICK + DOPPIO CLICK + LONG PRESS)
// ==========================================
void handleSingleClick() {
  if (currentPage == PAGE_POMODORO) {
    if (pomoEditMode) {
      // Conferma durata ed esce dalla modifica
      pomoEditMode = false;
      beepConfirm();
      updatePomodoroDynamic();
    } else {
      // Avvia o mette in pausa il Pomodoro
      pomoRunning = !pomoRunning;
      lastPomoTick = millis();
      beepConfirm();
      updateLighting();
      updatePomodoroDynamic();
    }
  } else {
    // Da altre pagine: vai veloce al Pomodoro
    beepClick();
    currentPage = PAGE_POMODORO;
    needsFullRedraw = true;
  }
}

void handleDoubleClick() {
  if (currentPage == PAGE_POMODORO) {
    pomoRunning = false;
    pomoEditMode = !pomoEditMode;
    beepConfirm();
    updateLighting();
    updatePomodoroDynamic();
  }
}

void handleInputs() {
  // 1. Rotazione
  int clkState = digitalRead(ENC_CLK);
  if (clkState != lastEncClk && clkState == LOW) {
    int dir = (digitalRead(ENC_DT) != clkState) ? 1 : -1;
    beepClick();

    if (currentPage == PAGE_POMODORO && pomoEditMode) {
      // Solo in modalità modifica cambia i minuti
      pomoMinutes = constrain(pomoMinutes + dir * 5, 5, 60);
      pomoSecondsLeft = pomoMinutes * 60;
      updatePomodoroDynamic();
    } else {
      // Altrimenti scorre SEMPRE tra le 3 pagine
      pomoEditMode = false;
      int next = ((int)currentPage + dir + 3) % 3;
      currentPage = (Page)next;
      needsFullRedraw = true;
    }
  }
  lastEncClk = clkState;

  // 2. Pulsante
  bool swDown = (digitalRead(ENC_SW) == LOW);

  if (swDown && !btnPressed) {
    btnPressed = true;
    longPressHandled = false;
    btnDownTime = millis();
  } else if (swDown && btnPressed && !longPressHandled) {
    if (millis() - btnDownTime >= 800) {
      // Pressione lunga -> Cambia tema Chiaro/Scuro
      longPressHandled = true;
      clickCount = 0;
      darkMode = !darkMode;
      th = darkMode ? DARK_THEME : LIGHT_THEME;
      beepConfirm();
      updateLighting();
      needsFullRedraw = true;
    }
  } else if (!swDown && btnPressed) {
    btnPressed = false;
    if (!longPressHandled && (millis() - btnDownTime >= 35)) {
      clickCount++;
      lastReleaseTime = millis();
      if (clickCount == 2) {
        clickCount = 0;
        handleDoubleClick();
      }
    }
  }

  // Timeout per distinguere click singolo da doppio click (320 ms)
  if (clickCount == 1 && !btnPressed && (millis() - lastReleaseTime > 320)) {
    clickCount = 0;
    handleSingleClick();
  }
}

// ==========================================
// 13. SETUP & LOOP
// ==========================================
void setup() {
  Serial.begin(115200);

  pinMode(TFT_LED, OUTPUT);
  analogWrite(TFT_LED, 200);

  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  dht.begin();

  strip.begin();
  strip.show();

  SPI.begin(TFT_SCK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.init(240, 320);
  tft.invertDisplay(false);
  tft.setRotation(1); // Metti 3 se capovolto

  // Splash iniziale pulito
  tft.fillScreen(th.bg);
  tft.fillRoundRect(46, 76, 228, 88, 20, th.card);
  drawCenteredText("DESK CLOCK", 160, 118, &FreeSansBold12pt7b, th.textPrimary);
  drawCenteredText("Connessione Wi-Fi...", 160, 144, &FreeSans9pt7b, th.textMuted);

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 8000) {
    delay(200);
  }
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
  }

  updateLighting();
  beepConfirm();
  needsFullRedraw = true;
}

void loop() {
  handleInputs();

  if (millis() - lastLdrRead > 400) {
    lastLdrRead = millis();
    updateLighting();
  }

  if (millis() - lastDhtRead > 3000) {
    lastDhtRead = millis();
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      currentTemp = t;
      currentHum = h;
      if (currentPage == PAGE_CLIMATE) updateClimateDynamic();
      if (currentPage == PAGE_CLOCK) updateClockDynamic();
    }
  }

  if (pomoRunning && millis() - lastPomoTick >= 1000) {
    lastPomoTick += 1000;
    if (pomoSecondsLeft > 0) {
      pomoSecondsLeft--;
      if (currentPage == PAGE_POMODORO) updatePomodoroDynamic();
    } else {
      pomoRunning = false;
      beepAlarm();
      pomoSecondsLeft = pomoMinutes * 60;
      updateLighting();
      if (currentPage == PAGE_POMODORO) updatePomodoroDynamic();
    }
  }

  if (needsFullRedraw) {
    needsFullRedraw = false;
    if (currentPage == PAGE_CLOCK)    { drawClockStatic();    updateClockDynamic(); }
    if (currentPage == PAGE_POMODORO) { drawPomodoroStatic(); updatePomodoroDynamic(); }
    if (currentPage == PAGE_CLIMATE)  { drawClimateStatic();  updateClimateDynamic(); }
  }

  if (currentPage == PAGE_CLOCK) {
    static unsigned long lastClockCheck = 0;
    if (millis() - lastClockCheck >= 500) {
      lastClockCheck = millis();
      updateClockDynamic();
    }
  }
}