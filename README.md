# ESP32-S3 Smart Desk-Clock (`MAINFRAME`)

[![Platform](https://img.shields.io/badge/MCU-ESP32--S3%20N16R8-E7352C?logo=espressif&logoColor=white)](https://www.espressif.com/)
[![CAD](https://img.shields.io/badge/CAD-Autodesk%20Fusion-FF6A00?logo=autodesk&logoColor=white)](cad/)
[![3D Print](https://img.shields.io/badge/3D%20Print-FDM%20PLA%2B-2EA44F)](docs/PRINTING_AND_ASSEMBLY.md)
[![Wokwi](https://img.shields.io/badge/Simulator-Wokwi%20Ready-4C1?logo=arduino&logoColor=white)](firmware/wokwi/)
[![Firmware License](https://img.shields.io/badge/Firmware-MIT-blue.svg)](#license)
[![Hardware License](https://img.shields.io/badge/CAD%20%26%20Docs-CC%20BY--SA%204.0-lightgrey.svg)](#license)

A minimal, retro-modern **Wi-Fi Smart Desk-Clock & Pomodoro Timer** powered by an **ESP32-S3**, inspired by classic Dieter Rams / Braun industrial design. Features a **20° slanted recessed bezel**, snap-fit screwless faceplate, knurled aluminum rotary encoder, invisible top capacitive touch control, thermally isolated DHT22 climate sensor, discreet top LDR pinhole, and a 360° perimeter **WS2812B RGB underglow**.

<p align="center">
  <img src="docs/images/01_Hero_Frontale_3_4.png" alt="ESP32-S3 Desk-Clock Front 3/4 Hero Render" width="49%" />
  <img src="docs/images/02_Retro_3_4.png" alt="ESP32-S3 Desk-Clock Rear 3/4 Render" width="49%" />
</p>

---

## Design Philosophy

- **Clean, screwless front face:** The 2.8" TFT display sits behind a 2.0 mm snap-fit faceplate (`Placca_Display`) that completely hides the LCD's white bezel and mounting screws while blending flush with the concave front surround.
- **Ergonomic desktop geometry:** Overall footprint of **`115.0 × 72.4 × 100.6 mm`** (`77.7 mm` depth including the rotary knob) with a **`20°` viewing tilt** optimized for seated desk use.
- **Invisible controls & sensors:** A capacitive `TTP223` touch pad operates through a 2.0 mm thinned ceiling marked only by a subtle tactile ring (`Ø 11 mm`), paired with a discreet `Ø 2.2 mm` ambient light pinhole for the internal LDR.
- **360° ambient underglow:** A dedicated 2.8 mm translucent diffuser (`Diffusore_Base_LED`) sandwiched between the main body and a wider lower plinth (`Base_Inferiore`) projects soft, diffused RGB light onto the desk surface.
- **Single-fastener BOM:** The entire enclosure—display, flush rear cover, and lower LED base—assembles using only **`10× M3 × 10 mm`** button-head screws and **`10× M3`** hex nuts seated in captive hexagonal pockets.

---

## Key Features

- **Wi-Fi NTP Clock:** Automatic network time synchronization with timezone and Daylight Saving Time (DST) handling.
- **Minimal 3-Screen UI** navigated via the rotary encoder:
  1. **Home:** Live time, date, Wi-Fi status icon, indoor temperature, and relative humidity.
  2. **Pomodoro Focus Timer:** Adjustable duration in 5-minute steps via rotary turn, start/pause on push-click, and audible completion alert.
  3. **Environment / Climate:** Dedicated temperature, humidity, and indoor comfort indicator cards.
- **Invisible Top Touch Control (`TTP223`):** Instant one-tap toggle between **Braun Cream Light Mode** and **Dark Mode** through the top shell.
- **Discreet Acoustic Feedback:** Passive buzzer for subtle UI clicks and Pomodoro end-of-session chimes.
- **Perimeter RGB Underglow (`WS2812B`):** 30 LEDs/m addressable strip housed in a dedicated bottom channel with a 360° light-diffusing plinth.
- **Browser Simulation Ready:** Firmware and pinout structured for rapid testing in **Wokwi** (`firmware/wokwi/`) before physical assembly.

---

## Hardware Bill of Materials (BOM)

| Category | Component | Qty | Notes |
| :--- | :--- | :---: | :--- |
| **MCU** | `ESP32-S3-DevKitC-1 (N16R8)` | 1 | Dual USB-C accessible on left side |
| **Display** | `2.8" SPI TFT LCD (ILI9341, 320×240)` | 1 | Active area 57.6 × 43.2 mm, PCB 82 × 50 mm |
| **Rotary Input** | `KY-040 Rotary Encoder` + Aluminum Knob | 1 | M7 bushing, knurled knob Ø 16.5 × 13.5 mm |
| **Climate** | `DHT22 (AM2302)` Temperature & Humidity | 1 | Rear thermal baffle + 6-slit grille |
| **Touch** | `TTP223` Capacitive Touch Module | 1 | 15 × 11 mm ceiling pocket (2.0 mm wall) |
| **Ambient Light** | `5 mm Photoresistor (LDR)` | 1 | Top internal pocket behind Ø 2.2 mm pinhole |
| **Audio** | `Passive Piezo Buzzer (5V / 3.3V)` | 1 | Discrete UI ticks & Pomodoro alarm |
| **Lighting** | `WS2812B Addressable RGB Strip (30 LEDs/m)` | 1 | 10 mm wide, cut & wired in perimeter loop + `330 Ω` resistor on `DIN` |
| **Fasteners** | `M3 × 10 mm` Button-Head Screws (ISO 7380-1) | 10 | 4× Display, 4× Rear Cover, 2× Lower Base |
| **Fasteners** | `M3` Hex Nuts (ISO 4032) | 10 | Press/drop-fit into captive hex pockets |
| **Feet** | Adhesive Silicone Pads (`Ø 8 mm`) | 4 | Applied directly to flat bottom of `Base_Inferiore` |
| **Filament** | `ELEGOO PLA+ White (1.75 mm)` | ~220 g | Same filament works for enclosure and LED diffuser |

> **Note on LED Strip Count:** At `30 LEDs/m` (`33.33 mm` per LED), the `96.0 × 52.5 mm` bottom LED channel (`Canale_LED_Base`) cleanly fits **6 LEDs** in a `2 + 1 + 2 + 1` perimeter loop with corner jumper clearance (or up to **8–12 LEDs** if using a `60 LEDs/m` strip). Full wiring details are in [docs/WIRING_AND_BOM.md](docs/WIRING_AND_BOM.md).

---

## ESP32-S3 Pinout

> **Safe GPIO Selection:** This pinout intentionally avoids ESP32-S3 strapping pins (`GPIO0, 3, 45, 46`), native USB (`GPIO19, 20`), SPI Flash (`GPIO26–32`), and Octal PSRAM (`GPIO33–37` on N16R8 modules).

| Peripheral | Signal | ESP32-S3 GPIO | Notes |
| :--- | :--- | :---: | :--- |
| **TFT ILI9341 (SPI)** | `CS` | `GPIO10` | Chip Select |
| **TFT ILI9341 (SPI)** | `RST` | `GPIO9` | Hardware Reset |
| **TFT ILI9341 (SPI)** | `DC` | `GPIO8` | Data / Command |
| **TFT ILI9341 (SPI)** | `MOSI` | `GPIO11` | Hardware SPI MOSI |
| **TFT ILI9341 (SPI)** | `SCK` | `GPIO12` | Hardware SPI Clock |
| **TFT ILI9341 (SPI)** | `MISO` | `GPIO13` | Hardware SPI MISO |
| **TFT ILI9341 (SPI)** | `LED` | `GPIO14` | PWM Backlight Control |
| **Encoder KY-040** | `CLK` | `GPIO15` | Quadrature A |
| **Encoder KY-040** | `DT` | `GPIO16` | Quadrature B |
| **Encoder KY-040** | `SW` | `GPIO17` | Push Switch (active low) |
| **DHT22 Sensor** | `DATA` | `GPIO5` | Single-wire data (`10 kΩ` pull-up if bare sensor) |
| **LDR Sensor** | `AO` | `GPIO4` | `ADC1_CH3` (Wi-Fi safe ADC1) |
| **Touch TTP223** | `OUT` | `GPIO6` | Digital capacitive touch output |
| **Passive Buzzer** | `SIG` | `GPIO7` | PWM tone output |
| **WS2812B LEDs** | `DIN` | `GPIO18` | `330 Ω` series resistor; strip powered from `5V VBUS` |

See [docs/WIRING_AND_BOM.md](docs/WIRING_AND_BOM.md) for power distribution, voltage-divider values for the LDR, and soldering notes.

---

## Mechanical Specs & 3D Printing

All values below are extracted directly from the parametric Fusion 360 assembly (`MAINFRAME`, 0 interferences, 100% healthy timeline).

<p align="center">
  <img src="docs/images/04_Profilo_Top_3_4.png" alt="Side and Top 3/4 Profile showing 20 degree tilt and top touch ring" width="49%" />
  <img src="docs/images/03_Sotto_Base_LED.png" alt="Bottom Angled View showing Base_Inferiore and LED Diffuser" width="49%" />
</p>

| Printable Part | Suggested File | Dimensions (W × D × H) | Volume | Est. PLA+ Weight* | Recommended Settings |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **Main Enclosure** (`Corpo1`) | `cad/stl/Corpo1.stl` | `115.0 × 72.4 × 92.6 mm` | `197.9 cm³` | `~135 g` | 0.20 mm layer, 3 perimeters, 20% gyroid infill |
| **Front Faceplate** (`Placca_Display`) | `cad/stl/Placca_Display.stl` | `98.6 × 73.0 × 2.0 mm` | `7.8 cm³` | `~8 g` | 0.16 mm layer, print **flat face-down** on textured/smooth sheet |
| **Rear Cover** (`Coperchio_Posteriore`) | `cad/stl/Coperchio_Posteriore.stl` | `104.6 × 69.6 × 11.5 mm` | `20.5 cm³` | `~22 g` | 0.20 mm layer, print **back face-down**, no supports |
| **LED Diffuser** (`Diffusore_Base_LED`) | `cad/stl/Diffusore_Base_LED.stl` | `107.0 × 61.5 × 2.8 mm` | `12.1 cm³` | `~15 g` | **100% walls (0% infill)** in White PLA+ for clean light diffusion |
| **Lower Plinth** (`Base_Inferiore`) | `cad/stl/Base_Inferiore.stl` | `111.0 × 64.5 × 5.2 mm` | `36.0 cm³` | `~38 g` | 0.20 mm layer, 3 perimeters, 20% infill |
| **Total** | — | **`115.0 × 72.4 × 100.6 mm`** | **`274.3 cm³`** | **`~218 g`** | *PLA+ density `1.24 g/cm³`, ~55–100% effective fill* |

> **Pro Tip for the LED Diffuser:** Print `Diffusore_Base_LED` with the exact same **White PLA+** (`1.2 mm` floor, `1.6 mm` perimeter wall) using **100% concentric/perimeter walls and 0% infill**. Eliminating internal infill patterns prevents visible grid shadows when backlit by the WS2812B LEDs.

For full slicing orientation, tolerances, and step-by-step hardware assembly, read [docs/PRINTING_AND_ASSEMBLY.md](docs/PRINTING_AND_ASSEMBLY.md).

---

## Repository Structure

```text
esp32-s3-desk-clock/
├── README.md
├── .gitignore
├── cad/
│   ├── stl/                      # Ready-to-slice STL exports (5 printable parts)
│   └── step/                     # Parametric STEP assemblies for remixing
├── docs/
│   ├── WIRING_AND_BOM.md         # Full pinout, power notes & detailed BOM
│   ├── PRINTING_AND_ASSEMBLY.md  # Slicing profiles, clearances & assembly guide
│   └── images/                   # Native Fusion 360 ray-traced studio renders
└── firmware/
    └── wokwi/                    # Wokwi diagram.json & libraries.txt for browser simulation
```

---

## Roadmap & Future Ideas

- [ ] **Live Weather Integration:** Fetch local forecast and outdoor temperature via [Open-Meteo API](https://open-meteo.com/) (no API key required).
- [ ] **Auto-Brightness via LDR:** Smoothly adapt TFT backlight (`GPIO14` PWM) and WS2812B underglow intensity using `GPIO4` ambient light readings.
- [ ] **Wi-Fi Captive Portal:** Zero-code Wi-Fi & timezone setup via `WiFiManager` AP mode.
- [ ] **Pomodoro Ambient Lighting:** Sync the perimeter RGB underglow color with focus sessions (warm amber), short breaks (soft teal), and night-lamp mode.
- [ ] **Optional Side Touch Gestures:** Utilize the two pre-modeled internal side pockets (`26 × 32 mm`, `2.0 mm` wall) with copper foil + `TTP223` pads for side-tap snooze/brightness controls.

---

## License

This project uses a standard open-source hardware dual-license:
- **Firmware & Software (`firmware/`):** Licensed under the **MIT License**.
- **3D CAD Models & Documentation (`cad/`, `docs/`):** Licensed under **Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0)**.
