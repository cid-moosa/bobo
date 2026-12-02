# Sentinel-S3 (`ESP32-S3-WROOM-1 N16R8`)

Production-grade modular multi-protocol firmware (Wi-Fi, BLE 5.0, Captive Portal, Sub-GHz CC1101, 2.4 GHz nRF24L01+, Infrared, NFC PN532, Native USB BadUSB HID, NMEA GPS) featuring **KY-040 single-knob navigation**, **Flipper + Bruce Web Control Deck**, and **Senti** (106-frame 1-bit Cyber-Owl mascot animations).

![Sentinel-S3 Hardware Wiring Diagram](custom-firmware/docs/sentinel_s3_wiring_diagram.png)

## Quick Links
- **Firmware Source & Pinout Docs:** [`custom-firmware/README.md`](custom-firmware/README.md)
- **Engineering Analysis:** [`custom-firmware/ANALYSIS_REPORT.md`](custom-firmware/ANALYSIS_REPORT.md)
- **Mascot Scenario Specs:** [`custom-firmware/MASCOT_SCENARIOS.md`](custom-firmware/MASCOT_SCENARIOS.md)
- **Prebuilt Flashable Binaries:** Download from the GitHub [**Releases (`v0.1.0`)**](https://github.com/cid-moosa/sentinel-s3/releases/tag/v0.1.0) page (`...-factory-20261202.bin` @ `0x0`, `...-littlefs-20261202.bin` @ `0x910000`).

## KY-040 Minimum Hardware Quick Start
- **`+` → `3V3`** *(never `5V`)*, **`GND` → `GND`**, **`CLK` → `GPIO 15`**, **`DT` → `GPIO 21`**, **`SW` → `GPIO 0`** *(release knob at power-on/reset)*.
- **Controls:** Rotate **CW/CCW** = Down/Up · **Click** = Select/Save · **Double-Click or Hold (`>= 0.65 s`)** = Back/Home.

![Senti Animations Preview](custom-firmware/docs/senti_animations.gif)
