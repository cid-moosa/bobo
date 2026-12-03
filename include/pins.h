#pragma once

#include <cstddef>
#include <cstdint>

namespace SentinelPins {

// SPI2 (FSPI): Display (TFT), MicroSD, optional SPI Touch
constexpr int8_t SPI2_MOSI = 11;
constexpr int8_t SPI2_SCK = 12;
constexpr int8_t SPI2_MISO = 13;

constexpr int8_t TFT_CS = -1;  // Optional SPI TFT CS (set 10 via CLI/WebUI when wiring ST7789; I2C OLED auto-probes on 8/9)
constexpr int8_t TFT_DC = 7;
constexpr int8_t TFT_RST = 6;
constexpr int8_t TFT_BL = 38;

constexpr int8_t SD_CS = 4;
constexpr int8_t TOUCH_CS = -1;  // Optional XPT2046 SPI Touch CS (reassignable in WebUI/CLI)

// SPI3 (HSPI): Isolated RF bus for CC1101 + nRF24L01+
constexpr int8_t SPI3_MISO = 39;
constexpr int8_t SPI3_SCK = 40;
constexpr int8_t SPI3_MOSI = 41;

constexpr int8_t CC1101_CS = 42;
constexpr int8_t CC1101_GDO0 = 14;
constexpr int8_t CC1101_GDO2 = -1;  // Optional secondary GDO2 IRQ (RADIOLIB_NC when -1)

constexpr int8_t NRF24_CSN = 47;
constexpr int8_t NRF24_CE = 16;

// I2C0 (Wire): SSD1306/SH1106 OLED, PN532 NFC, optional I2C peripherals
constexpr int8_t I2C0_SDA = 8;
constexpr int8_t I2C0_SCL = 9;

// UART1 (Serial1): NMEA GPS
constexpr int8_t GPS_TX = 17;
constexpr int8_t GPS_RX = 18;

// RMT: Infrared RX/TX & Onboard WS2812 RGB LED
constexpr int8_t IR_RX = 1;
constexpr int8_t IR_TX = 2;
constexpr int8_t RGB_LED = 48;

// ADC1 (Wi-Fi safe): Battery Voltage Sense
constexpr int8_t BAT_ADC = 5;

// User Input (KY-040 Rotary Encoder first-class default):
// BTN_SEL = GPIO 0 (KY-040 SW + DevKit BOOT button, safe post-boot active-LOW INPUT_PULLUP)
// ENC_A   = GPIO 15 (KY-040 CLK)
// ENC_B   = GPIO 21 (KY-040 DT)
constexpr int8_t BTN_SEL = 0;
constexpr int8_t BTN_UP = -1;
constexpr int8_t BTN_DOWN = -1;
constexpr int8_t ENC_A = 15;
constexpr int8_t ENC_B = 21;

// Optional PN532 SPI / IRQ / RST (I2C0 0x24 used by default)
constexpr int8_t NFC_SPI_CS = -1;
constexpr int8_t NFC_IRQ = -1;
constexpr int8_t NFC_RST = -1;

// Compile-time ESP32-S3-WROOM-1 N16R8 GPIO Guardrail Checks
constexpr bool isValidS3Gpio(int8_t gpio) {
    return (gpio >= 0 && gpio <= 21) || (gpio >= 26 && gpio <= 48);
}

constexpr bool isForbiddenN16R8Default(int8_t gpio) {
    if (!isValidS3Gpio(gpio)) {
        return true;  // Covers <0, 22-25 (non-bonded on S3), >48
    }
    if (gpio >= 26 && gpio <= 32) {
        return true;  // Internal Quad SPI Flash
    }
    if (gpio >= 35 && gpio <= 37) {
        return true;  // Internal Octal OPI PSRAM
    }
    if (gpio == 33 || gpio == 34) {
        return true;  // PSRAM-adjacent pins avoided on N16R8
    }
    if (gpio == 19 || gpio == 20) {
        return true;  // Native USB OTG D-/D+ (ARDUINO_USB_MODE=1)
    }
    if (gpio == 3 || gpio == 45 || gpio == 46) {
        return true;  // Sensitive strapping pins
    }
    return false;
}

constexpr int8_t kDefaultActivePins[] = {
    SPI2_MOSI, SPI2_SCK, SPI2_MISO,
    TFT_DC, TFT_RST, TFT_BL,
    SD_CS,
    SPI3_MISO, SPI3_SCK, SPI3_MOSI,
    CC1101_CS, CC1101_GDO0,
    NRF24_CSN, NRF24_CE,
    I2C0_SDA, I2C0_SCL,
    GPS_TX, GPS_RX,
    IR_RX, IR_TX, RGB_LED,
    BAT_ADC, BTN_SEL, ENC_A, ENC_B
};

constexpr int8_t kDefaultOutputAndBusPins[] = {
    SPI2_MOSI, SPI2_SCK, SPI2_MISO,
    TFT_DC, TFT_RST, TFT_BL,
    SD_CS,
    SPI3_MISO, SPI3_SCK, SPI3_MOSI,
    CC1101_CS, CC1101_GDO0,
    NRF24_CSN, NRF24_CE,
    I2C0_SDA, I2C0_SCL,
    GPS_TX, GPS_RX,
    IR_RX, IR_TX, RGB_LED,
    BAT_ADC
};

constexpr bool allDefaultPinsSafe() {
    constexpr size_t nActive = sizeof(kDefaultActivePins) / sizeof(kDefaultActivePins[0]);
    for (size_t i = 0; i < nActive; ++i) {
        if (!isValidS3Gpio(kDefaultActivePins[i]) ||
            isForbiddenN16R8Default(kDefaultActivePins[i])) {
            return false;
        }
        for (size_t j = i + 1; j < nActive; ++j) {
            if (kDefaultActivePins[i] == kDefaultActivePins[j]) {
                return false;
            }
        }
    }
    constexpr size_t nBusOut =
        sizeof(kDefaultOutputAndBusPins) / sizeof(kDefaultOutputAndBusPins[0]);
    for (size_t i = 0; i < nBusOut; ++i) {
        if (kDefaultOutputAndBusPins[i] == 0) {
            return false;
        }
    }
    return true;
}

static_assert(allDefaultPinsSafe(),
              "Default N16R8 pinout violates ESP32-S3-WROOM-1 GPIO guardrails");

}  // namespace SentinelPins
