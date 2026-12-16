# 3D Printing & Assembly Guide

## 1. Key Mechanical Dimensions (Verified from Fusion 360 CAD)

- **Overall Assembled Footprint:** `115.0 × 72.4 × 100.6 mm` (`77.7 mm` depth including the rotary knob)
- **Front Panel Tilt:** `20.0°`
- **Encoder Mounting Wall:** `Ø 7.4 mm` bore through `1.90 mm` solid wall on `Corpo1`, recessed inside a `Ø 16.0 × 5.0 mm` counterbore that completely conceals the M7 washer and hex nut behind the faceplate.
- **Capacitive Touch Ceiling (`TTP223`):** `11.4 × 15.4 mm` internal ceiling pocket leaving an exact **`2.00 mm`** top wall for reliable touch detection through PLA+. *(Two additional `26 × 32 mm` internal side pockets with `2.00 mm` walls are pre-modeled for optional side touch/foil expansion.)*
- **Ambient Light Pinhole (`LDR`):** `Ø 2.2 mm` top pinhole centered behind the touch ring, internally thinned to **`1.20 mm`** (`Ø 5.5 mm` internal pocket).
- **Thermal Isolation (`DHT22`):** Internal U-shaped thermal baffle on `Coperchio_Posteriore` shields the DHT22 from ESP32-S3 heat while exposing it directly to room air via a framed 6-slit rear grille.
- **Fastener Clearances:** `0.20 mm` sliding/snap clearances throughout; captive M3 hex pockets sized at `5.75 mm` across-flats for drop/press-fit ISO 4032 M3 nuts.

---

## 2. Slicing & Print Orientation

Tested for standard **0.4 mm nozzle** FDM printers using **ELEGOO PLA+ White (1.75 mm)**:

| Part | Volume | Est. Weight | Orientation on Build Plate | Layer Height | Walls / Infill | Supports |
| :--- | :---: | :---: | :--- | :---: | :---: | :---: |
| **`Corpo1`** | `197.9 cm³` | `~135 g` | **Rear opening down** (back face `Y = 65` on bed) or upright on bottom face | `0.20 mm` | 3 walls, 20% Gyroid | Tree supports (touching buildplate only, if needed for front bezel overhang) |
| **`Placca_Display`** | `7.8 cm³` | `~8 g` | **Front face down** (snap-fit hooks pointing up) | `0.16 mm` | 3 walls, 100% solid | None (or minimal support under 1.0 mm hook barb) |
| **`Coperchio_Posteriore`** | `20.5 cm³` | `~22 g` | **Outer rear face down** (DHT22 baffle pointing up) | `0.20 mm` | 3 walls, 20% infill | None |
| **`Diffusore_Base_LED`** | `12.1 cm³` | `~15 g` | **Flat bottom face down** | `0.16–0.20 mm` | **100% walls (0% infill)** | None |
| **`Base_Inferiore`** | `36.0 cm³` | `~38 g` | **Top flat face down** (counterbores pointing up) | `0.20 mm` | 3 walls, 20% infill | None |

> **Diffuser Printing Tip:** Printing `Diffusore_Base_LED` in **White PLA+** with **0% infill and 100% perimeters** ensures smooth, uniform light transmission without visible diagonal infill lines when the WS2812B LEDs are lit.

---

## 3. Step-by-Step Hardware Assembly

### Step 1 — Pre-Install Captive M3 Nuts (`10×`)
Insert all **10× M3 hex nuts** into their captive pockets inside `Corpo1`:
1. **4× Display nuts** in the front internal corner pockets (`Ribasso_Sedi_Dadi_M3`).
2. **4× Rear Cover nuts** in the 4 rear corner bosses (`Sedi_Dadi_M3_Coperchio`).
3. **2× Lower Base nuts** dropped from inside `Corpo1` into `Sedi_Dadi_M3_Diffusore` (left nut drops down the center of the ESP32 support bed; right nut drops from the open internal floor).

### Step 2 — Mount Display & Rotary Encoder
1. Seat the **2.8" ILI9341 TFT** from the inside into the display recess and fasten with **4× M3 × 10 mm** screws through the integrated `5.5 mm` standoffs (the screw tips stop cleanly inside the display PCB without protruding forward).
2. Insert the **KY-040 Rotary Encoder** from the inside through `Foro_Encoder_M7` (its PCB fits into the `Scasso_Fondo_PCB_Encoder` floor relief) and tighten the **M7 washer + M7 hex nut** inside the front counterbore.
3. Align the two cantilever snap-fit hooks of **`Placca_Display`** with the front slots (`Asole_Alette_Placca`) and press gently until the faceplate clicks flush into the recessed front bezel.
4. Push the **knurled aluminum knob** onto the KY-040 D-shaft (its lower collar tucks neatly into the Ø 16 mm faceplate opening).

### Step 3 — Install Top Sensors & ESP32-S3
1. Place the **TTP223 touch board** (touch pad facing upward) into the `11.4 × 15.4 mm` ceiling pocket (`Sede_Sensore_Touch`) and secure with a dab of hot glue or double-sided tape.
2. Seat the **5 mm LDR** head flush against the ceiling inside `Sede_Interna_LDR_Top` directly under the Ø 2.2 mm pinhole.
3. Seat the **ESP32-S3-DevKitC-1** onto `Supporto_ESP32` (pin headers resting cleanly in the twin `Canali_Pin_ESP32` floor channels, USB-C ports aligned with the left side cutout, right edge supported by `Fermo_Destro_ESP32`).
4. Complete internal wiring per [WIRING_AND_BOM.md](WIRING_AND_BOM.md) and tuck the passive buzzer inside the open right cavity.

### Step 4 — Install Perimeter LED Strip & Lower Base
1. Solder the 4 cut WS2812B segments (`2 + 1 + 2 + 1` LEDs) with short corner wires and feed the 3-wire lead (`5V`, `GND`, `DIN` via `330 Ω`) up through `Foro_Cavi_LED_Base` (`Ø 5.5 mm`) to the ESP32-S3.
2. Peel the adhesive backing and press the LED segments face-down into `Canale_LED_Base`.
3. Align **`Diffusore_Base_LED`** and **`Base_Inferiore`** underneath `Corpo1`, then clamp all three layers together from below using **2× M3 × 10 mm** screws into the 2 captive M3 nuts.
4. Stick **4× silicone feet** onto the corners of the flat underside of `Base_Inferiore`.

### Step 5 — Mount DHT22 & Close Rear Cover
1. Seat the **DHT22** module inside the thermal baffle (`Sede_Interna_DHT22`) on `Coperchio_Posteriore` with its sensing grille facing the rear slits, and plug its 3-pin lead into the ESP32-S3.
2. Place **`Coperchio_Posteriore`** flush into the rear opening and secure with the remaining **4× M3 × 10 mm** screws.
