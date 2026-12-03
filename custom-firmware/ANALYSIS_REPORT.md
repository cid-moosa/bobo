# BOBO-S3 — Workspace Reconnaissance & Architecture Analysis Report

**Target Hardware:** ESP32-S3-WROOM-1 N16R8 (Dual-core Xtensa LX7 @ 240 MHz, 16 MB QIO Flash, 8 MB Octal OPI PSRAM, Native USB OTG CDC)  
**Target Toolchain:** PlatformIO (`pioarduino/platform-espressif32 @ 55.03.39`, Arduino-ESP32 `3.3.9`, ESP-IDF `5.5.4`) + Host `[env:native]` (Unity `2.6.1`, `g++ -std=gnu++17`)  
**Scope:** Read-only reconnaissance of workspace repositories, vendored libraries, and data assets; compatibility audit against ESP32-S3 N16R8 and Arduino-ESP32 v3.x; and target architecture / Port-vs.-Rewrite plan for `./custom-firmware/`.

---

## 1. Workspace Inventory

### 1.1 Root Scaffolding
The workspace root (`c:\Users\CIDMOOSA\Desktop\programing\esp32 s3 firmware project\`) contains empty structural directories alongside the read-only source trees:

| Path | Contents / State | Role |
|---|---|---|
| `include/` | Empty directory | Unused root header placeholder |
| `lib/` | Empty directory | Unused root library placeholder |
| `src/hal/` | Empty directory (`src/` contains only empty `hal/`) | Unused root HAL placeholder |
| `reference/` | 14 read-only upstream & local reference repositories | Architecture, driver, and feature reference corpus |
| `vendor/` | 14 read-only vendored libraries + `vendor/LOCK.txt` | Pinned dependency corpus (curated subset used in `lib_deps`) |
| `data/` | `data/ir/Flipper-IRDB/` and `data/portals/evilportals/` | Static IR signal definitions and captive portal HTML templates |
| `custom-firmware/` | Target production firmware workspace (`ANALYSIS_REPORT.md`, `platformio.ini`, `partitions.csv`, `include/`, `src/`, `test/`) | Clean BOBO-S3 PlatformIO project |

### 1.2 Reference Repositories (`reference/` — 14 Repositories)
All 14 repositories in `reference/` are kept as read-only sources.

| # | Repository | Commit (`HEAD`) | Build System(s) | Target MCU(s) | Primary Subsystems & Reference Value |
|---|---|---|---|---|---|
| 1 | `bruce` | `2b6ba4d` (`1.17`) | PlatformIO (`platformio.ini`, `boards/`) | ESP32, ESP32-S3 (`esp32-s3-n16r8-st7789v`, `esp32s3-ili9341`, `t-embed-cc1101`, `cardputer`), ESP32-C5 | Modular `src/core/`, `bus_HAL` (I2C 9-clock recovery), `configPins`, `webInterface`, 802.11 diagnostics, BLE 5.0 advertising/GATT, CC1101 Sub-GHz, nRF24L01+, IR, PN532 NFC, USB HID, GPS, SD/LittleFS |
| 2 | `capibarazero` | `d28f327` | PlatformIO + ESP-IDF (`platformio.ini`, `CMakeLists.txt`) | ESP32-S3 (`esp32-s3-devkitc-1`, `lilygo_t_embed_cc1101`, `arduino_nano_esp32`) | ESP32-S3 multi-protocol framework: 802.11 monitor/portal, BLE advertising/GATT, Sub-GHz transceiver (`lib/SubGHZ`), IR, NFC, SD helper, UI framework |
| 3 | `esp32-captive-portal` | `ac41e23` | PlatformIO + Arduino (`platformio.ini`, `EvilPortal_v1.2.ino`) | ESP32 (Arduino Core 2.0.x) | Standalone and Flipper-UART bridged 802.11 AP captive portal + DNS redirector and HTML template loader |
| 4 | `ESP32-DIV` | `90f7967` | Arduino IDE (`.ino` + `Libraries/`) | ESP32, ESP32-S3 (CYD / multi-radio) | 802.11 packet/channel monitor, BLE scanner/advertising, CC1101 Sub-GHz analyzer, 2.4 GHz nRF24 spectrum/ESB, IR, touchscreen UI, SPI clock conflict documentation |
| 5 | `ESP32-WiFi-Hash-Monster` | `2208f59` | PlatformIO + Arduino (`platformio.ini`, `.ino`) | ESP32 (`m5stack-core`, `m5stack-fire`, `m5stack-core2`, `odroid_esp32`) | 802.11 promiscuous EAPOL/PMKID frame capture, PSRAM/ring PCAP buffer pattern, channel hopper, SD card PCAP storage |
| 6 | `esp32-wifi-penetration-tool` | `e346e28` | ESP-IDF (`CMakeLists.txt`, `components/`) | ESP32 | Clean modular ESP-IDF C architecture: `wifi_controller`, `frame_analyzer`, `pcap_serializer`, `hccapx_serializer`, `webserver` |
| 7 | `ESP32Marauder` | `d9197cf` (`v1.21.0`) | PlatformIO + Arduino + Unity (`platformio.ini`, `test/`) | ESP32, ESP32-S2, ESP32-S3 (`cardputer`, `t-display`), ESP32-C5 | Promiscuous 802.11 frame parser, EAPOL/PMKID extraction, PCAP serializer, BLE advertising/detection, GPS NMEA wardriving, Serial CLI, `[env:native]` Unity test harness pattern |
| 8 | `esp8266_deauther` | `b98f159` | Arduino CLI (`arduino-cli.yaml`, `.ino`) | ESP8266 | Lightweight 802.11 management frame state machine, compact Serial CLI command dispatch, OLED menu layout, web asset pipeline |
| 9 | `Evil-M5Project` | `0644df4` | Arduino (`.ino` per board + `src/` headers) | ESP32, ESP32-S3 (`AtomS3`, `Cardputer`, `CoreS3`, `Dial`), ESP32-C6 | Multi-board LovyanGFX shim (`awok/awok_lgfx.h`), IR remote controller, multi-protocol NFC/RFID parsers, 802.11 / BLE utilities, WiGLE geofence & offline map tiles |
| 10 | `ghostesp` | `51b5c8b` | ESP-IDF (`CMakeLists.txt`, `configs/sdkconfig.*`) | ESP32, ESP32-S3, ESP32-C3, ESP32-C5, ESP32-C6, ESP32-P4 | Pure ESP-IDF dual-OTA partition patterns, LVGL/display manager, PN532/ST25R3916 NFC components, 802.11/BLE/IR/GPS/WebUI architecture |
| 11 | `h4-mousejack` | `9a1fbc9` | Arduino + Python host tools (`firmware/h4_mousejack/`, `host/`, `tests/`) | ESP32 / nRF24L01+ | 2.4 GHz ESB radio sniffer, HID frame framing, and nRF24L01+ register/channel sweep state machine |
| 12 | `esp32s3-nrf24-controller` | `local` | PlatformIO (`platformio.ini`) | ESP32-S3 | Standalone 2.4 GHz nRF24 channel scanner & SPI pattern (active RF jamming excluded) |
| 13 | `esp32s3-wps-fetcher` | `local` | PlatformIO (`platformio.ini`) | ESP32-S3 | Authorized WPS Push-Button (`WPS_TYPE_PBC`) station provisioning & WebUI/OLED retrieval |
| 14 | `snorty-esp32` | `local` | PlatformIO (`platformio.ini`) | ESP32 | Snorty Pig pixel-art mascot, FSPL RSSI distance estimator, and AP security posture display (third-party credential guessing & Telegram exfil excluded) |

### 1.3 Vendored Libraries (`vendor/` — 14 Directories + `LOCK.txt`)
All 14 folders in `vendor/` match their pinned commit SHA-1 hashes in `vendor/LOCK.txt` and have clean `git status`. Because `vendor/` contains conflicting dependencies and non-library app trees, **global `lib_extra_dirs = ../vendor` MUST NOT be used**; instead, `platformio.ini` pins individual clean `file://../vendor/<name>` entries plus PlatformIO Registry packages.

| # | `vendor/` Folder | `LOCK.txt` SHA (Prefix) | Manifest(s) | Version & Key Dependencies | Verdict for Sentinel-S3 |
|---|---|---|---|---|---|
| 1 | `Adafruit_TinyUSB_Arduino` | `f88ae55` | `library.json`, `library.properties` | `3.8.1`; depends on `Adafruit SPIFlash`, `MIDI Library`, `SdFat - Adafruit Fork` | **EXCLUDE** — pulls `SdFat - Adafruit Fork` (collides with `SdFat 2.3.1`). Use built-in Arduino-ESP32 `3.3.9` `USB` (`USBHIDKeyboard.h`, `USBMSC.h`). |
| 2 | `AsyncTCP` | `3afa37b` | `library.json`, `library.properties` | `3.3.2` (`mathieucarbou/AsyncTCP`) | **USE** (`file://../vendor/AsyncTCP`). |
| 3 | `Button2` | `2f8ba6a` | `library.json`, `library.properties` | `2.7.0` (`LennartHennigs/Button2`) | **USE** (`file://../vendor/Button2`). |
| 4 | `ESP32Encoder` | `92532f2` | `library.json`, `library.properties` | `0.11.8` (`library.json`) / `5.0.0` (`library.properties`); supports `-DESP32ENCODER_USE_NEW_PCNT` | **USE** (`file://../vendor/ESP32Encoder`) with `-DESP32ENCODER_USE_NEW_PCNT`. |
| 5 | `ESPAsyncWebServer` | `feb92de` | `library.json`, `library.properties` | `3.6.0` (`mathieucarbou/ESPAsyncWebServer`); depends on `mathieucarbou/AsyncTCP@^3.3.2` | **USE** (`file://../vendor/ESPAsyncWebServer`). |
| 6 | `EvilAppleJuice-ESP32` | `347053d` | None (app `platformio.ini` + `src/main.cpp`) | App sketch using Bluedroid `<BLEDevice.h>`, GPIO `12/13`, `BOOT_BUTTON_PIN 9` | **EXCLUDE** from `lib_deps` — extract static BLE Continuity payload tables into `BleModule` on NimBLE 3.x. |
| 7 | `EvilPortal` | `1a406cb` | `library.json` | `1.12` (`CapibaraZero/EvilPortal`); depends on `esphome/ESPAsyncWebServer-esphome: ^3.1.0`; blocking `for(;;)` | **EXCLUDE** — conflicts with `ESPAsyncWebServer 3.6.0` and blocks caller thread. Rewrite `PortalModule` on `ESPAsyncWebServer` + `DNSServer`. |
| 8 | `HijelHID_BLEKeyboard` | `920dab5` | `library.properties` | `0.6.0`; requires `NimBLE-Arduino >= 2.3.8` & `ESP32 Arduino Core >= 3.3.7` | **USE** (`file://../vendor/HijelHID_BLEKeyboard`). |
| 9 | `IRremoteESP8266` | `1e2f0f3` | `library.json`, `library.properties` | `2.9.0`; contains `ESP_ARDUINO_VERSION >= 3.0.0` RMT v3 guards | **USE** (`file://../vendor/IRremoteESP8266`). |
| 10 | `NimBLE-Arduino` | `084b1c3` | `library.properties` | `3.0.0-dev`; `NimBLEScanCallbacks` API, `nimble_port.h` present | **USE** (`file://../vendor/NimBLE-Arduino`). |
| 11 | `PN532` | `8b05896` | None (split Elechouse subdirs) | `PN532_SPI.cpp` clobbers global SPI (`begin()`, `LSBFIRST`) and calls `delay(1)` | **EXCLUDE** from `lib_deps` — implement clean, mutex-guarded `Wire` / `SPISettings` `Pn532Driver`. |
| 12 | `RF24` | `5ab6301` | `library.json`, `library.properties` | `1.6.2` (`nRF24/RF24`) | **USE** (`file://../vendor/RF24`). |
| 13 | `SdFat` | `cda0573` | `library.properties` | `2.3.1` (`greiman/SdFat`) | **USE** (`file://../vendor/SdFat`). |
| 14 | `U8g2` | `8d8be18` | None in repo root (raw upstream tree) | Raw `olikraus/u8g2` source lacking `library.json`/`library.properties` | **EXCLUDE** `vendor/U8g2` path — pin `olikraus/U8g2 @ 2.36.18` from PlatformIO Registry. |

**Registry-Pinned Additions (verified via `pio pkg search`):**
- `bblanchon/ArduinoJson @ 7.4.3`
- `olikraus/U8g2 @ 2.36.18`
- `lovyan03/LovyanGFX @ 1.3.0` (preferred over `TFT_eSPI` because SPI pins are runtime-configurable via `ConfigManager`)
- `fastled/FastLED @ 3.10.10` (with `-DFASTLED_RMT_BUILTIN_DRIVER=1`)
- `mikalhart/TinyGPSPlus @ 1.1.0`
- `jgromes/RadioLib @ 8.0.0` (CC1101 Sub-GHz transceiver with explicit `SPIClass` + `SPISettings` isolation)
- `throwtheswitch/Unity @ 2.6.1` (for `[env:native]` host unit/integration tests)

### 1.4 Static Data Assets (`data/`)
Both asset repositories in `data/` have clean `git status`:
- **`data/ir/Flipper-IRDB/`**: **`8,901` `.ir` files** organized by appliance category (`TVs/`, `ACs/`, `Projectors/`, `Fans/`, `Audio_and_Video_Receivers/`, etc.), using the Flipper `Filetype: IR signals file` key-value format (parsed/raw NEC, Samsung, Sony, RC5, RC6, Kaseikyo, Raw timings — e.g., `Fans/Eton/Eton_NDY-DT2-Portable-Evaporative-Tower-Fan.ir:1-35`).
- **`data/portals/evilportals/`**: **`27` `.html` files** across `portals/`, `esp32/`, `flipper/`, and `Single File Bins/`. Note: `data/portals/evilportals/esp32/EvilPortal/EvilPortal.ino:1-120` is a legacy reference sketch with hardcoded LED pins `4, 5, 6` and is not compiled.

---

## 2. Inferred Firmware Identity & Goal

- **Unified Firmware Name:** **BOBO-S3**
- **Target Board:** **ESP32-S3-WROOM-1 N16R8** (Dual-core Xtensa LX7 @ 240 MHz, 16 MB QIO SPI Flash, 8 MB Octal OPI PSRAM, memory mode `qio_opi`, Native USB OTG CDC with `-DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1`).
- **Inferred Main Goal:** Consolidate the multi-protocol wireless, RF, optical, NFC, USB HID, and location-logging capabilities observed across the 14 reference repositories into a single, modular, production-grade ESP32-S3 N16R8 diagnostics firmware in `./custom-firmware/`. Specifically, BOBO-S3 resolves the hardware fragmentation, pin-collision hazards, blocking loops, and Arduino-ESP32 v3.x incompatibilities in the reference corpus by introducing:
  1. **Compile-time and runtime N16R8 GPIO guardrails** (`PinGuardrails` + `ConfigManager` persisted in NVS and LittleFS).
  2. **Mutex-arbitrated, dual-SPI + I2C bus isolation** (`BusManager` separating high-speed Display/SD on `SPI2/FSPI` from RF transceivers on `SPI3/HSPI`, plus non-blocking 9-clock I2C bus recovery).
  3. **Explicit PSRAM buffer discipline** (`PsramAllocator` with `psramFound()` verification and internal DRAM fallback).
  4. **Graceful peripheral degradation & dynamic capability discovery** (all drivers/modules implement `.init()`, `.update()`, `.status()` and expose only connected + enabled modules in menus).
  5. **Hybrid UI with strict Web UI lifecycle governance** (Display Menu, Serial CLI over HWCDC, and a Web UI that remains auto-OFF when a display is present unless enabled via the display menu, is CLI-toggleable only in headless mode, and auto-disables when zero clients remain connected).

---

## 3. Extracted Drivers, Bus Topologies & Default N16R8 Pinout

### 3.1 Bus Topologies & Peripheral Interfaces
- **`SPI2 (FSPI`, Arduino `SPI` index `0`):** High-speed display & storage bus (`MOSI=11`, `SCK=12`, `MISO=13`), shared under `BusManager::spi2Mutex()` across:
  - SPI TFT Display (`LovyanGFX`: `CS=10`, `DC=7`, `RST=6`, `BL=38`)
  - MicroSD Card (`SdFat`: `CS=4`)
  - Optional SPI Touch Controller (`CS=15`)
- **`SPI3 (HSPI`, Arduino `_spi3` index `1`):** Dedicated RF transceiver bus (`MISO=39`, `SCK=40`, `MOSI=41`), isolated from MicroSD clock transitions and protected by `BusManager::spi3Mutex()`:
  - CC1101 Sub-GHz OOK/FSK transceiver (`RadioLib`: `CS=42`, `GDO0=14`, `GDO2=21`)
  - nRF24L01+ 2.4 GHz ESB radio (`RF24`: `CSN=47`, `CE=16`)
- **`I2C0 (Wire`, `TwoWire(0)`):** Low-pin-count sensor/display bus (`SDA=8`, `SCL=9`, default `100 kHz`, configurable to `400 kHz`), protected by `BusManager::i2c0Mutex()` with non-blocking `millis()` stuck-SDA detection (`1500 ms`) and 9-clock open-drain recovery:
  - OLED Display (`U8g2` SSD1306/SH1106 at `0x3C`/`0x3D`, auto-probed at boot)
  - PN532 NFC ISO14443A controller (`0x24`, with optional SPI fallback configurable via `ConfigManager`)
- **`UART1 (Serial1)`:** NMEA 0183 GPS receiver (`TinyGPSPlus`: `TX=17`, `RX=18`).
- **`RMT` Peripheral:**
  - IR Receiver & IR Transmitter (`IRremoteESP8266`: `IR_RX=1`, `IR_TX=2`)
  - Addressable RGB Status LED (`FastLED` with `-DFASTLED_RMT_BUILTIN_DRIVER=1`: `RGB_LED=48`)
- **`ADC1`:** Battery voltage divider monitor (`BAT_ADC=5`, `ADC1_CH4` — safe while Wi-Fi is active; ADC2 is avoided).
- **`Native USB OTG` (`GPIO 19` D-, `GPIO 20` D+):** Reserved exclusively for `HWCDCSerial` (`ARDUINO_USB_MODE=1`) and TinyUSB HID (`USBHIDKeyboard`).
- **Integrated Radios (Internal):** 2.4 GHz IEEE 802.11 b/g/n Wi-Fi (`WiFi` / `esp_wifi` promiscuous + AP/STA) & BLE 5.0 (`NimBLE-Arduino` 3.x + `HijelHID_BLEKeyboard`).

### 3.2 Validated Default ESP32-S3-WROOM-1 N16R8 Pinout (26 Active GPIOs)
All 26 default active GPIOs reside in valid ESP32-S3 GPIO banks (`0–18`, `21`, `38–42`, `47–48`), have zero duplicates, avoid internal Flash (`26–32`), Octal PSRAM (`35–37`), PSRAM-adjacent (`33–34`), non-existent GPIOs (`22–25`), Native USB (`19–20`), and hazardous strapping pins (`3`, `45`, `46`).

| Signal | GPIO | Bus / Peripheral | Role | Notes / Guardrail Compliance |
|---|---|---|---|---|
| `SPI2_MOSI` | `11` | `SPI2 (FSPI)` | `BUS_SPI` | Standard ESP32-S3 FSPI MOSI |
| `SPI2_SCK` | `12` | `SPI2 (FSPI)` | `BUS_SPI` | Standard ESP32-S3 FSPI SCK |
| `SPI2_MISO` | `13` | `SPI2 (FSPI)` | `BUS_SPI` | Standard ESP32-S3 FSPI MISO |
| `TFT_CS` | `10` | `SPI2 (FSPI)` | `OUTPUT_CS` | Pre-deselected HIGH before `SPI.begin()` |
| `TFT_DC` | `7` | `SPI2` / TFT | `OUTPUT_SIGNAL` | Data/Command control |
| `TFT_RST` | `6` | `SPI2` / TFT | `OUTPUT_SIGNAL` | Hardware reset |
| `TFT_BL` | `38` | TFT Backlight | `OUTPUT_PWM` | Safe post-PSRAM GPIO (`38–42` free on N16R8) |
| `SD_CS` | `4` | `SPI2 (FSPI)` | `OUTPUT_CS` | MicroSD (`SdFat`); pre-deselected HIGH |
| `TOUCH_CS` | `15` | `SPI2 (FSPI)` | `OUTPUT_CS` | Optional XPT2046 touch (`-1` if unused) |
| `SPI3_MISO` | `39` | `SPI3 (HSPI)` | `BUS_SPI` | Isolated RF SPI MISO |
| `SPI3_SCK` | `40` | `SPI3 (HSPI)` | `BUS_SPI` | Isolated RF SPI SCK |
| `SPI3_MOSI` | `41` | `SPI3 (HSPI)` | `BUS_SPI` | Isolated RF SPI MOSI |
| `CC1101_CS` | `42` | `SPI3 (HSPI)` | `OUTPUT_CS` | Sub-GHz CS; pre-deselected HIGH |
| `CC1101_GDO0` | `14` | CC1101 | `INPUT_IRQ` | Sub-GHz TX/RX data & sync IRQ |
| `CC1101_GDO2` | `21` | CC1101 | `INPUT_IRQ` | Sub-GHz FIFO / carrier sense |
| `NRF24_CSN` | `47` | `SPI3 (HSPI)` | `OUTPUT_CS` | nRF24L01+ CSN; pre-deselected HIGH |
| `NRF24_CE` | `16` | nRF24L01+ | `OUTPUT_SIGNAL` | Driven LOW at pre-init |
| `I2C0_SDA` | `8` | `I2C0 (Wire)` | `BUS_I2C` | OLED (`0x3C`/`0x3D`), PN532 (`0x24`) |
| `I2C0_SCL` | `9` | `I2C0 (Wire)` | `BUS_I2C` | 9-clock recovery capable |
| `GPS_TX` | `17` | `UART1 (Serial1)` | `BUS_UART` | ESP32-S3 TX -> GPS RX |
| `GPS_RX` | `18` | `UART1 (Serial1)` | `BUS_UART` | ESP32-S3 RX <- GPS TX |
| `IR_RX` | `1` | `RMT` | `INPUT_IRQ` | 38 kHz demodulator input |
| `IR_TX` | `2` | `RMT` | `OUTPUT_PWM` | IR LED carrier output |
| `BAT_ADC` | `5` | `ADC1_CH4` | `INPUT_ADC` | Wi-Fi safe (`ADC1`) battery sense |
| `BTN_SEL` | `0` | Input | `INPUT_BTN` | BOOT strapping pin; safe **only** as active-LOW `INPUT_PULLUP` post-boot |
| `RGB_LED` | `48` | `RMT` | `OUTPUT_LED` | Onboard N16R8 DevKitC-1 WS2812 RGB LED |

*Optional unassigned defaults (`-1`, user-configurable via `ConfigManager`):* `BTN_UP = -1`, `BTN_DOWN = -1`, `ENC_A = -1`, `ENC_B = -1` (UART0 `GPIO 43/44` are free if USB CDC only is used), `NFC_SPI_CS = -1`, `NFC_IRQ = -1`, `NFC_RST = -1`.  
*Reserved hardware pins (never assignable):* `USB_DM = 19`, `USB_DP = 20`.

---

## 4. ESP32-S3 N16R8 & Arduino-ESP32 v3.x Compatibility Conflicts

Every conflict below was directly verified against the workspace reference sources and the cached `pioarduino/platform-espressif32 @ 55.03.39` (`framework-arduinoespressif32 @ 3.3.9`, ESP-IDF `5.5.4`) SDK headers.

### 4.1 Deprecated Arduino-ESP32 v2.x / ESP-IDF v4.x APIs
| Conflict | Reference Citation(s) | Impact on Arduino-ESP32 `3.3.9` | Sentinel-S3 Resolution |
|---|---|---|---|
| `ledcSetup()` / `ledcAttachPin()` | `reference/ESP32-DIV/ESP32-DIV/ESP32-DIV.ino:4520-4521`, `reference/ESP32-DIV/ESP32-DIV/subghz.cpp:588` | Removed in Arduino-ESP32 v3.x (replaced by `ledcAttach(pin, freq, res)` and `ledcWrite(pin, duty)`). | Use v3.x pin-centric `ledcAttach()` / `ledcWrite()` or `LovyanGFX` PWM backlight. |
| `esp_event_loop.h` & `system_event_t` | `reference/ESP32-DIV/ESP32-DIV/config.h:26`, `wifi.cpp:508`; `reference/ESP32-WiFi-Hash-Monster/ESP32-WiFi-Hash-Monster/ESP32-WiFi-Hash-Monster.ino:55,60` | Legacy ESP-IDF v3/v4 event types removed in IDF 5.x / Core 3.x. | Replace with `esp_event.h` and `WiFi.onEvent(arduino_event_id_t)` callbacks. |
| `WiFiEventId_t` legacy event signatures | `reference/ESP32Marauder/esp32_marauder/WiFiScan.cpp:28` | Deprecated/changed event types between Core 2.x and 3.x. | Use Arduino-ESP32 `3.3.9` `WiFiEventId_t` / `WiFiEventInfo_t` signatures cleanly. |
| Core 2.0.x lock-in & `SPIFFS.h` | `reference/esp32-captive-portal/src/main.cpp:18,33` (`ESP32 Core: 2.0.x (NOT 3.x)`, `#include <SPIFFS.h>`) | Hard-targets deprecated Core 2.0.x and legacy SPIFFS filesystem. | Rewrite on Core `3.3.9` using `LittleFS.h` (note: `LittleFS.begin()` defaults `partitionLabel = "spiffs"` per `LittleFS.h:29`). |

### 4.2 Classic Bluetooth Absence & NimBLE v3.x API Breakage
- **Classic Bluetooth Unavailable on ESP32-S3:** ESP32-S3 integrates BLE 5.0 only (no BR/EDR Classic BT controller). `reference/ESP32-DIV/ESP32-DIV/config.h:33-35` unconditionally includes `esp_bt.h`, `esp_bt_main.h`, and `esp_gap_bt_api.h`, and `vendor/EvilAppleJuice-ESP32/src/main.cpp:6-8` pulls Bluedroid `<BLEDevice.h>` (which conflicts with `NimBLE-Arduino` and inflates flash/RAM).
- **`NimBLE` v3.x Callback Rename:** `reference/ESP32-DIV/ESP32-DIV/BleCompat.h:12` references `NimBLEAdvertisedDeviceCallbacks`, which was removed in `vendor/NimBLE-Arduino/src/NimBLEScan.h:40` (`NimBLE 3.0.0-dev`) in favor of `NimBLEScanCallbacks`.
- **Resolution:** Standardize exclusively on `vendor/NimBLE-Arduino` (`3.0.0-dev`) with `NimBLEScanCallbacks` and `HijelHID_BLEKeyboard` (`0.6.0`), extracting only the raw advertising payload tables from `EvilAppleJuice-ESP32`.

### 4.3 `VSPI` Absence & `SPIClass` Host Index Mismatch
- **Verified SDK Behavior (`esp32-hal-spi.h:30-37`, `SPI.cpp:356-357`, `spi_types.h:21-28`):**
  - On ESP32-S3, `VSPI` is **not defined**. Only `FSPI = 0` (SPI2) and `HSPI = 1` (SPI3) exist (`SPI_COUNT = 2`).
  - `SPIClass(uint8_t spi_bus = HSPI)` takes the **Arduino bus index** (`FSPI = 0` or `HSPI = 1`), **not** the ESP-IDF `spi_host_device_t` enum (`SPI2_HOST = 1`, `SPI3_HOST = 2`). Passing `SPI2_HOST` (`1`) to `SPIClass` silently maps to `HSPI` (`SPI3`) and collides with a second `HSPI` instance.
  - Global `extern SPIClass SPI;` is already instantiated as `SPIClass SPI(FSPI);`, and `SPIClass::begin()` returns early (`if (_spi) return true;`) without updating pins unless `end()` is called first.
- **Resolution:** `BusManager` wraps `&SPI` (`FSPI = 0`) for `SPI2` and a dedicated `SPIClass _spi3{HSPI}` (`1`) for `SPI3`.

### 4.4 Fatal ESP32-S3 N16R8 Pin Overlaps & Non-Existent GPIOs
| Forbidden Range / Pin | Hardware Function on N16R8 | Reference Overlap Citation(s) | Consequence if Assigned |
|---|---|---|---|
| **GPIO `35–37`** | Octal OPI PSRAM (`SPIDQS`, `SPIIO6`, `SPIIO7`) | `reference/capibarazero/include/boards/esp32_s3_devkitc/pins.h:40-42` (`SD_CARD_MOSI/SCK/MISO = 35/36/37`); `reference/ESP32-DIV/ESP32-DIV/shared.h:326,335,344` (`XPT2046`); `reference/ESP32Marauder/esp32_marauder/configs.h:1383-1387` (`CARDPUTER` `TFT_MOSI/SCLK/CS = 35/36/37`) | Immediate PSRAM bus corruption, LoadProhibited / Cache error panics, bootloop |
| **GPIO `26–32`** | Internal Quad SPI Flash (`SPICS0`, `SPICLK`, `SPIQ`, `SPID`, `SPIHD`, `SPIWP`) | `reference/h4-mousejack/firmware/h4_mousejack/h4_mousejack.ino:33-34` (`CE=27, CSN=26`); `reference/ESP32Marauder/esp32_marauder/SDInterface.cpp:152` (`SPI_MOSI=26`) | Flash XIP stall, instruction fetch fault, watchdog reset |
| **GPIO `33–34`** | PSRAM-adjacent pins (blocked on N16R8 in `qio_opi`) | `reference/ESP32Marauder/esp32_marauder/configs.h:1386-1387` (`TFT_DC/RST = 34/33`) | Risk of Octal Flash/PSRAM bus conflict depending on package bonding |
| **GPIO `22–25`** | **Do not exist on ESP32-S3** (`soc_caps.h:187` `SOC_GPIO_VALID_GPIO_MASK` clears `BIT22–BIT25`) | Legacy ESP32 configs assigning pins `22–25` (`bruce/src/core/configPins.cpp:503` only checks `> 49`) | Silent `gpio_config` failure / unroutable peripheral signals |
| **GPIO `19–20`** | Native USB OTG `D-` / `D+` (`HWCDCSerial` & `USBHID`) | Assigned as general I/O in non-USB boards | Kills USB CDC Serial monitor and TinyUSB HID |
| **Strapping `0, 3, 45, 46`** | Boot mode (`0`, `46`), JTAG source (`3`), VDD_SPI voltage (`45`) | `reference/capibarazero/include/boards/lilygo_t_embed_cc1101/pins.h:59` (`PN532_RST 45`); `reference/bruce/boards/esp32s3-ili9341/esp32s3-ili9341.ini:72` (`TOUCH_CS=3`); `vendor/EvilAppleJuice-ESP32/src/main.cpp:27` (`BOOT_BUTTON_PIN 9` instead of `0`) | Pulling `45` HIGH switches `VDD_SPI` to 1.8 V (bricking 3.3 V flash boot); driving `0`/`46` alters download-boot mode |

### 4.5 Dependency, Driver & Concurrency Hazards
1. **Conflicting Vendor Dependencies:**
   - `vendor/Adafruit_TinyUSB_Arduino/library.properties:12` pulls `SdFat - Adafruit Fork`, colliding with `vendor/SdFat` (`2.3.1`).
   - `vendor/EvilPortal/library.json:16` pulls `esphome/ESPAsyncWebServer-esphome: ^3.1.0`, colliding with `vendor/ESPAsyncWebServer` (`3.6.0` by `mathieucarbou`).
   - `vendor/EvilPortal/evilportal.cpp:64-67` executes an infinite `for(;;)` loop that blocks the caller task permanently.
2. **SPI Bus Clobbering & Missing Mutexes:**
   - `vendor/PN532/PN532_SPI/PN532_SPI.cpp:21-25,49,67` calls `_spi->begin()` directly, mutates global bit order to `LSBFIRST`, and blocks with `delay(1)`.
   - `reference/ESP32-DIV/ESP32-DIV/utils.cpp:1052,1118` documents `SD.begin()` raising the SPI clock to 16–40 MHz and breaking CC1101 operation on a shared SPI bus.
   - `reference/bruce/src/core/bus_HAL.cpp:424` uses blocking `delay(10)` and lacks a scoped `BusLock` RAII mutex across `CS LOW -> transfer -> CS HIGH`.
3. **Configuration Validation & File-Handle Bugs:**
   - `reference/bruce/src/core/configPins.cpp:502-519`: `validateSpiPins(SPIPins value)`, `validateI2CPins(I2CPins value)`, and `validateUARTPins(UARTPins value)` accept structs **by value**, silently discarding all validation adjustments.
   - `reference/bruce/src/core/configPins.cpp:453-457`: `setW5500Pins()` erroneously assigns `LoRa_bus = value;`.
   - `reference/bruce/src/core/configPins.cpp:348-350,374`: early returns omit `file.close()` on JSON deserialization error and call `file.close()` on a falsy `File`.
   - `Preferences.cpp:303`: NVS keys `> 15` chars fail (`PT_INVALID`); all NVS keys in `ConfigManager` must be `<= 15` chars.
4. **Web Server & PSRAM Memory Safety Bugs:**
   - `reference/bruce/src/core/wifi/webInterface.cpp:47,235-240,764`: `stopWebUi()` dereferences `server` without a null check; `handleUpload()` enters an infinite `goto RETRY;` loop if file open fails; `ps_malloc()` lacks null-pointer handling.
   - `reference/ESP32Marauder/esp32_marauder/Buffer.cpp:5-8` and `reference/ESP32-WiFi-Hash-Monster/ESP32-WiFi-Hash-Monster/Buffer.h:14`: perform global/pre-`psramInit()` allocations or unguarded `ps_malloc()` calls without `psramFound()` DRAM fallback.
5. **Native USB Headless Boot Trap & Compile-Time Pin Coupling:**
   - `HardwareSerial.h:440-442` & `HWCDC.h:104`: with `-DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1`, `Serial` is `HWCDCSerial`. `operator bool()` returns `false` when no USB host terminal is attached, so `while (!Serial)` deadlocks headless battery boots.
   - `reference/bruce/boards/esp32-s3-n16r8-st7789v/esp32-s3-n16r8-st7789v.ini:37-43`: `TFT_eSPI` binds SPI pins at compile time via `-DTFT_*` macros, preventing runtime pin reconfiguration (`LovyanGFX` solves this via runtime bus/panel structs).
   - `esp32-s3-devkitc-1.json:4-15`: defaults to 8 MB flash and no PSRAM; `platformio.ini` must explicitly override `board_build.arduino.memory_type = qio_opi`, `board_build.flash_mode = qio`, `board_build.psram_type = opi`, `board_upload.flash_size = 16MB`, `board_upload.maximum_size = 16777216`, `-DBOARD_HAS_PSRAM`, and `-DARDUINO_USB_CDC_ON_BOOT=1`.

---

## 5. Port vs. Rewrite Plan & Target Architecture

### 5.1 Per-Module Port vs. Rewrite Matrix
Every component in `./custom-firmware/` uses clean C++17 interfaces (`IModule`, `BusLock`, `PinGuardrails`) with zero blind copy-pasting of legacy `.ino` sketches.

| Layer / Component | Decision | Reference Origin(s) | Architectural Rationale & Changes |
|---|---|---|---|
| **Core HAL (`PinGuardrails`, `ConfigManager`, `BusManager`, `PsramAllocator`, `BootDiagnostics`, `ModuleRegistry`)** | **Rewrite (clean)** | Patterns from `bruce/bus_HAL`, `bruce/configPins`, `ESP32Marauder/test` | Pure C++17 host-testable guardrails/config/registry (`[env:native]`); RAII `BusLock` mutexes on `SPI2 (FSPI=0)`, `SPI3 (HSPI=1)`, `I2C0`; 9-clock I2C recovery; NVS (`<=15` char keys) + LittleFS `/config.json`; explicit `psramFound()` allocator; non-blocking boot diagnostics. |
| **Storage Driver (`StorageDriver`)** | **Port + Wrap** | `vendor/SdFat` (`2.3.1`), `LittleFS` | Wrap `SdFat` on `SPI2` under `BusLock(SPI2_FSPI)` with safe pre-init CS HIGH; mount `LittleFS` on `"spiffs"` partition; degrade gracefully if SD absent. |
| **Display Driver (`DisplayDriver`)** | **Rewrite (clean)** | `Evil-M5Project/awok_lgfx.h`, `U8g2` (`2.36.18`), `LovyanGFX` (`1.3.0`) | Auto-probe `I2C0` OLED (`0x3C`/`0x3D`) via `U8g2` under `BusLock(I2C0_WIRE)` + optional runtime-pinned `LovyanGFX` SPI TFT under `BusLock(SPI2_FSPI)`; exposes `isConnected()` for Web UI lifecycle. |
| **Input Driver (`InputDriver`)** | **Port + Wrap** | `vendor/Button2`, `vendor/ESP32Encoder` | Non-blocking `Button2` on `GPIO 0` (active-LOW post-boot) + optional nav buttons/PCNT rotary encoder (`-DESP32ENCODER_USE_NEW_PCNT`). |
| **nRF24 Driver (`Rf24Driver`)** | **Port + Wrap** | `vendor/RF24` (`1.6.2`), `h4-mousejack` | Bind `RF24` exclusively to `BusManager::spi3()` (`HSPI`) under `BusLock(SPI3_HSPI)` with `radio.isChipConnected()` probe. |
| **CC1101 Sub-GHz Driver (`Cc1101Driver`)** | **Rewrite on `RadioLib`** | `RadioLib` (`8.0.0`), `capibarazero/SubGHZ` | Isolate CC1101 on `SPI3` under `BusLock(SPI3_HSPI)` using `RadioLib` `Module(cs, gdo0, RADIOLIB_NC, gdo2, spi3, spiSettings)` with version/partnum probe. |
| **PN532 NFC Driver (`Pn532Driver`)** | **Rewrite (clean)** | Protocol flow from `vendor/PN532` / `ghostesp` | Replace `vendor/PN532` (removes `delay(1)` & global SPI clobber) with mutex-protected `Wire` (`0x24`) / `SPISettings` driver supporting ISO14443A UID & NDEF reads. |
| **IR Driver (`IrDriver`)** | **Port + Wrap** | `vendor/IRremoteESP8266` (`2.9.0`), `Flipper-IRDB` | Non-blocking RMT TX/RX wrapper + streaming Flipper `.ir` file parser (`Filetype: IR signals file`) reading `/ir/` from SD/LittleFS. |
| **GPS Driver (`GpsDriver`)** | **Port + Wrap** | `TinyGPSPlus` (`1.1.0`), `ESP32Marauder` | Non-blocking `Serial1` NMEA byte consumer on `UART1` (`TX=17, RX=18`) with fix/satellite timeout tracking. |
| **USB HID Driver (`UsbHidDriver`)** | **Rewrite on Core 3.x `USB`** | Built-in `USBHIDKeyboard.h`, `ESP32-DIV/ducky scripts` | Replace `Adafruit_TinyUSB_Arduino` with core `USBHIDKeyboard`; implement non-blocking `millis()` DuckyScript state machine. |
| **Wi-Fi Diagnostics (`WifiModule`)** | **Port (logic) + Rewrite** | `ESP32Marauder`, `esp32-wifi-penetration-tool`, `ESP32-WiFi-Hash-Monster` | Promiscuous 802.11 frame monitor, AP/STA scan, EAPOL/PMKID stats, and PSRAM-backed PCAP ring buffer (`PsramAllocator`) using Core 3.x `WiFi.onEvent`. |
| **Captive Portal (`PortalModule`)** | **Rewrite (clean)** | `esp32-captive-portal`, `data/portals/evilportals` | Non-blocking `ESPAsyncWebServer 3.6.0` + `DNSServer` serving HTML templates from `/portals/` (replaces conflicting/blocking `vendor/EvilPortal`). |
| **BLE 5.0 Suite (`BleModule`)** | **Rewrite on NimBLE 3.x** | `vendor/NimBLE-Arduino`, `HijelHID_BLEKeyboard`, `EvilAppleJuice-ESP32` | `NimBLEScanCallbacks` scanner, non-blocking `millis()` advertising packet broadcaster (Continuity tables extracted), and `HijelHID_BLEKeyboard` GATT HID profile. |
| **nRF24 2.4 GHz Suite (`Nrf24Module`)** | **Port (state machine)** | `h4-mousejack`, `ESP32-DIV` | Non-blocking channel spectrum sweep, ESB frame monitor, and HID frame testing under `BusLock(SPI3_HSPI)`. |
| **Sub-GHz Module (`SubGhzModule`)** | **Port + Rewrite** | `capibarazero/SubGHZ`, `ESP32-DIV/subghz` | Non-blocking RSSI frequency scanner, OOK/ASK signal recorder, and replay state machine via `Cc1101Driver`. |
| **Infrared Module (`IrModule`)** | **Rewrite (clean)** | `bruce`, `Evil-M5Project`, `Flipper-IRDB` | Non-blocking IR capture, `.ir` database browser (`8,901` Flipper-IRDB files on SD/LittleFS), and universal TX replay. |
| **NFC/RFID Module (`NfcModule`)** | **Port (parsers) + Rewrite** | `Evil-M5Project/src/nfc_*`, `bruce` | ISO14443A tag inventory, MIFARE/Ultralight/NTAG NDEF dump, and tag emulation/replay state machine via `Pn532Driver`. |
| **USB BadUSB Module (`UsbHidModule`)** | **Rewrite (clean)** | `bruce`, `ESP32-DIV/ducky scripts` | Script selector from SD/LittleFS and non-blocking DuckyScript execution via `UsbHidDriver`. |
| **GPS Wardriving (`GpsModule`)** | **Port (formatters)** | `ESP32Marauder`, `Evil-M5Project/wigle_geofence.h` | Correlates Wi-Fi/BLE scans with `GpsDriver` NMEA fixes to log WiGLE CSV / KML tracks to SD/LittleFS. |
| **Hybrid UI (`DisplayMenu`, `SerialCli`, `WebUiServer`, `WebUiLifecycle`)** | **Rewrite (clean)** | `esp8266_deauther` CLI, `bruce` WebUI (bugs fixed) | Dynamic `ModuleRegistry::getVisibleModules()` menu (`connected && enabled`), runtime pin/module configuration, and strict R5 Web UI lifecycle controller. |

### 5.2 FreeRTOS Dual-Core Affinity & Task Architecture
- **Core 0 (`PRO_CPU` — Networking & Async I/O):**
  - Wi-Fi PHY/MAC driver, `NimBLE` 5.0 controller/host tasks, `AsyncTCP` (`-DCONFIG_ASYNC_TCP_RUNNING_CORE=0`, `-DCONFIG_ASYNC_TCP_USE_WDT=0`), `ESPAsyncWebServer` (`WebUiServer` & `PortalModule`), `DNSServer`, and async promiscuous 802.11 packet ring-buffer consumer.
- **Core 1 (`APP_CPU` — Real-Time HAL, Modules & UI):**
  - Arduino `loop()` task (`SET_LOOP_TASK_STACK_SIZE(16384)`), `BusManager::pollI2c0Recovery()`, `ModuleRegistry::updateAll()`, `DisplayMenu`, `SerialCli` (`HWCDCSerial`), `InputDriver`, `IrDriver`, `Rf24Driver`, `Cc1101Driver`, `Pn532Driver`, `GpsDriver`, `UsbHidDriver`, and `StorageDriver`.
  - Every `update()` method is strictly non-blocking (`millis()` / state machines) and yields via `vTaskDelay(pdMS_TO_TICKS(10))` in `loop()`.

### 5.3 PSRAM Allocation Discipline
- All large capture buffers (802.11 PCAP ring buffers, portal HTML caches, `.ir` file parse buffers, Wi-Fi/BLE scan tables, WebSocket TX staging) allocate exclusively through `PsramAllocator::alloc()` (`heap_caps_malloc(sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` guarded by `psramFound()`), with explicit null checks and bounded internal DRAM fallback (`MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`) when `allowDramFallback == true`.
- Global constructors never invoke `ps_malloc()`; all PSRAM allocations occur post-`setup()`.

### 5.4 Hybrid UI & Web UI Lifecycle State Machine (R5)
1. **Dynamic Capability Exposure:** `DisplayMenu`, `SerialCli`, and `WebUiServer` query `ModuleRegistry::getVisibleModules()`, displaying and enabling interaction only for modules where `isEnabled() && isConnected()`.
2. **Display-Connected Rule:** When `DisplayDriver::isConnected() == true`, `WebUiLifecycle` initializes the Web UI **OFF**, rejects `FROM_SERIAL_CLI` enable requests, and permits activation **only** via `FROM_DISPLAY_MENU`.
3. **Headless Rule:** When `DisplayDriver::isConnected() == false`, `WebUiLifecycle` allows toggling ON/OFF via `FROM_SERIAL_CLI` (`webui on` / `webui off`).
4. **Zero-Client Auto-OFF Rule:** `WebUiLifecycle` tracks active HTTP/WebSocket clients (`onClientCountChanged()` + `tick(nowMs)`); whenever active clients drop to `0` (either on disconnect or after a brief startup grace period with zero clients), the Web UI server shuts down automatically and frees network sockets.

### 5.5 16 MB Dual-OTA + LittleFS Partition Plan (`partitions.csv`)
Aligned to Arduino-ESP32 `3.3.9` (`boot_app0.bin` flashed at `0xE000`, `0x10000` 64 KB app alignment, and `LittleFS.h` default `"spiffs"` label), totaling exactly `16 MB` (`0x1000000` = `16,777,216` bytes):

```csv
# Name,     Type, SubType,  Offset,   Size,     Flags
nvs,        data, nvs,      0x9000,   0x5000,
otadata,    data, ota,      0xE000,   0x2000,
app0,       app,  ota_0,    0x10000,  0x480000,
app1,       app,  ota_1,    0x490000, 0x480000,
spiffs,     data, spiffs,   0x910000, 0x6E0000,
coredump,   data, coredump, 0xFF0000, 0x10000,
```

- `nvs`: `20 KB` (`0x5000`) — stores `bobo_cfg` (pinout & module enable flags, keys `<= 15` chars) and Wi-Fi calibration data.
- `otadata`: `8 KB` (`0x2000`) at `0xE000` — matches `boot_app0.bin` offset.
- `ota_0` / `ota_1`: `4.5 MB` each (`0x480000` = `4,718,592 B`) — ample headroom for Wi-Fi + NimBLE + ESPAsyncWebServer + LovyanGFX + RadioLib + IRremoteESP8266.
- `spiffs` (LittleFS): `6.875 MB` (`0x6E0000` = `7,208,960 B`) — stores `/config.json`, Web UI SPA assets, portal templates, and IR databases.
- `coredump`: `64 KB` (`0x10000`) at `0xFF0000` — crash diagnostics up to exact `0x1000000` boundary.
