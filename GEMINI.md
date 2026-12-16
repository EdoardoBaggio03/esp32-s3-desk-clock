# Regole di Progetto — ESP32-S3 Desk Clock (Sveglia)

Queste direttive sono permanenti e si applicano a tutto lo sviluppo firmware in questo workspace.

## 1. Target Hardware
- **Microcontrollore:** ESP32-S3.

## 2. Ambiente di Destinazione (100% Arduino IDE)
- Il codice deve **sempre compilare ed eseguire direttamente su Arduino IDE**.
- Mantieni la struttura standard di Arduino: file principale `.ino` nella cartella dello sketch, con eventuali moduli `.h`/`.cpp` nella stessa cartella dello sketch.
- Usa esclusivamente librerie installabili dal **Library Manager di Arduino** (o integrate nel core Arduino-ESP32).
- **Non** introdurre configurazioni, dipendenze o strutture esclusive di PlatformIO (`platformio.ini`, `src/`, `lib/`) o di ESP-IDF puro (`CMakeLists.txt`, `app_main()`).

## 3. Uso Obbligatorio delle Skill Locali
- Prima di scrivere, modificare o fare debug sul firmware, **consulta e applica sempre** le skill presenti in `.gemini/skills/`.
- In particolare, sfrutta le skill Arduino (`esp32-arduino`, `arduino-sketch-structure`, `arduino-timing-and-scheduling`, `arduino-memory`, `arduino-debugging`, `arduino-code-review`, `arduino-toolchain`, `arduino-library-authoring`) e le skill embedded (`embedded-micro`, `embedded-triage`, `read-telemetry`).

## 4. Vincoli Specifici per la Sveglia (Funzionamento 24/7)
- **Codice non bloccante:** Nessun `delay()` nel `loop()` principale (e in generale evitare attese bloccanti che congelino display, input o rete). Usare macchine a stati e temporizzazioni asincrone.
- **Rollover di `millis()`:** Gestire sempre il rollover a 49,7 giorni usando aritmetica unsigned (`uint32_t` / `unsigned long`) con sottrazione: `(millis() - previousMillis) >= interval`.
- **Nessuna frammentazione dell'heap:** Evitare oggetti `String` dinamici usati in modo ricorsivo o ripetitivo nel `loop()`. Preferire buffer `char[]` a dimensione fissa e funzioni sicure come `snprintf()`.
- **Particolarità dell'ESP32-S3:**
  - **USB CDC on Boot:** Tenere conto della configurazione `USB CDC On Boot` per il funzionamento corretto di `Serial` su USB nativo.
  - **Pin strapping:** Evitare i pin di strapping critici al boot (es. `GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`) o gestirli in modo sicuro rispetto allo stato hardware collegato.
  - **Sincronizzazione oraria (Wi-Fi/NTP o RTC):** Gestire riconnessioni Wi-Fi non bloccanti, timeout NTP e fallback/persistenza su RTC (interno o esterno) per garantire continuità dell'ora.
  - **PSRAM:** Tenere conto dell'eventuale presenza e allocazione in PSRAM (es. per buffer grafici/display o asset) quando configurata nella scheda Arduino IDE.
