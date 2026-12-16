# Wiring Guide & Bill of Materials (BOM)

## 1. Complete Bill of Materials

### Electronics
| Component | Specification | Qty | Purpose |
| :--- | :--- | :---: | :--- |
| **ESP32-S3-DevKitC-1** | `N16R8` (16 MB Flash, 8 MB Octal PSRAM), dual USB-C | 1 | Main controller & Wi-Fi |
| **2.8" TFT Display** | `ILI9341` SPI, `320×240`, PCB `82 × 50 mm`, screen `69.4 × 50 × 3.2 mm` | 1 | Main UI display |
| **Rotary Encoder** | `KY-040` module (M7×7 mm bushing, 6 mm D-shaft, EC11) | 1 | Screen navigation & Pomodoro control |
| **Rotary Knob** | Knurled Aluminum Knob (`Ø 16.5 × H 13.5 mm`, 6 mm D-shaft) | 1 | Ergonomic front dial |
| **DHT22 (AM2302)** | Digital Temperature & Humidity module (`36.8 × 13.1 mm`) | 1 | Rear climate sensing |
| **TTP223 Touch Sensor** | Red breakout board (`15 × 11 mm`) | 1 | Invisible top light/dark theme toggle |
| **LDR Photoresistor** | `5 mm` GL5528 (or equivalent) + `10 kΩ` resistor | 1 | Ambient light sensing via top pinhole |
| **Passive Buzzer** | `5 V / 3.3 V` passive piezo (`Ø 12 mm`) | 1 | UI ticks & Pomodoro completion chime |
| **WS2812B LED Strip** | `5 V` Addressable RGB, `30 LEDs/m`, `10 mm` PCB width | ~25 cm | Bottom perimeter underglow (6 LEDs: 2+1+2+1) |
| **Resistor (LED DIN)** | `330 Ω` 1/4 W through-hole (or SMD) | 1 | Signal protection on `GPIO18` → `DIN` |
| **Hookup Wire** | `26–28 AWG` flexible silicone wire | ~1 m | Internal harnesses & LED corner jumpers |

### Mechanical & Consumables
| Item | Specification | Qty | Location |
| :--- | :--- | :---: | :--- |
| **M3 × 10 mm Screws** | ISO 7380-1 Button-Head Hex Socket | 10 | 4× Display, 4× Rear Cover, 2× Lower Base |
| **M3 Hex Nuts** | ISO 4032 Standard (`5.5 mm` across-flats, `2.4 mm` thick) | 10 | Captive hex pockets in `Corpo1` |
| **Silicone Feet** | `Ø 8 mm × 2 mm` self-adhesive pads | 4 | Underside corners of `Base_Inferiore` |
| **3D Printing Filament** | `ELEGOO PLA+ White (1.75 mm)` | ~220 g | All 5 printed enclosure parts |

---

## 2. Definitive ESP32-S3 Pinout

> **Hardware Safety Note:** All GPIOs below were selected specifically for the **ESP32-S3-DevKitC-1 (N16R8)** to avoid strapping pins (`0, 3, 45, 46`), native USB (`19, 20`), internal Flash (`26–32`), and Octal PSRAM (`33–37`).

| Module | Pin | ESP32-S3 GPIO | Power Rail | Remarks |
| :--- | :--- | :---: | :---: | :--- |
| **ILI9341 TFT** | `VCC` | — | `3.3V` | Check if your board's onboard LDO requires `3.3V` or `5V` |
| **ILI9341 TFT** | `GND` | — | `GND` | Common ground |
| **ILI9341 TFT** | `CS` | `GPIO10` | — | SPI Chip Select |
| **ILI9341 TFT** | `RESET` | `GPIO9` | — | Display Reset |
| **ILI9341 TFT** | `DC` | `GPIO8` | — | Data/Command |
| **ILI9341 TFT** | `SDI (MOSI)` | `GPIO11` | — | SPI MOSI |
| **ILI9341 TFT** | `SCK` | `GPIO12` | — | SPI Clock |
| **ILI9341 TFT** | `SDO (MISO)` | `GPIO13` | — | SPI MISO |
| **ILI9341 TFT** | `LED` | `GPIO14` | — | PWM Backlight (or via small MOSFET if >20 mA) |
| **KY-040 Encoder** | `+` / `GND` | — | `3.3V` / `GND` | Use `3.3V` logic for ESP32-S3 |
| **KY-040 Encoder** | `CLK` | `GPIO15` | — | Internal pull-up |
| **KY-040 Encoder** | `DT` | `GPIO16` | — | Internal pull-up |
| **KY-040 Encoder** | `SW` | `GPIO17` | — | Push button (`INPUT_PULLUP`) |
| **DHT22** | `+` / `-` | — | `3.3V` / `GND` | Breakout module has built-in pull-up |
| **DHT22** | `OUT` | `GPIO5` | — | Digital data |
| **LDR Divider** | `AO` | `GPIO4` | `3.3V` / `GND` | `3.3V` → `LDR` → `GPIO4` → `10 kΩ` → `GND` (`ADC1_CH3`) |
| **TTP223 Touch** | `VCC` / `GND` | — | `3.3V` / `GND` | Power cleanly from `3.3V` |
| **TTP223 Touch** | `I/O` | `GPIO6` | — | Active HIGH on touch (default jumper A=0, B=0) |
| **Passive Buzzer** | `+` / `-` | `GPIO7` / `GND` | — | Driven via `tone()` / LEDC PWM |
| **WS2812B Strip** | `5V` / `GND` | — | `5V (VBUS)` / `GND` | Powered directly from USB-C `5V` rail |
| **WS2812B Strip** | `DIN` | `GPIO18` | — | Add **`330 Ω`** series resistor close to first LED |

---

## 3. LED Strip Cutting & Wiring Layout (`Canale_LED_Base`)

The bottom LED recess (`96.0 × 52.5 mm`, channel width `11.0 mm`) is engineered for a standard `10 mm` wide `30 LEDs/m` (`33.33 mm` pitch) WS2812B strip cut into **4 straight segments** (**6 LEDs total**, leaving spare LEDs from a longer strip):

1. **Back Segment (2 LEDs, `66.7 mm`):** Starts near the rear-left wire pass-through hole (`Foro_Cavi_LED_Base`, Ø 5.5 mm).
2. **Right Segment (1 LED, `33.3 mm`):** Connected via 3 short silicone corner wires (`5V`, `GND`, `DOUT → DIN`).
3. **Front Segment (2 LEDs, `66.7 mm`):** Runs along the front bottom channel.
4. **Left Segment (1 LED, `33.3 mm`):** Completes the 360° perimeter loop.

> **Power Budget:** 6 × WS2812B LEDs at typical warm ambient brightness (30–50% duty cycle) draw only `~90–150 mA`, well within a standard `5V / 1A` USB-C power adapter alongside the ESP32-S3 and 2.8" TFT display.
