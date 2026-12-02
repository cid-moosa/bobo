#pragma once

#include <cstddef>
#include <cstdint>

#include "pins.h"

enum class PinRole : uint8_t {
    INPUT_BUTTON = 0,
    GPIO_OUTPUT = 1,
    OUTPUT_CS,
    OUTPUT_SIGNAL,
    OUTPUT_PWM,
    OUTPUT_LED,
    SPI_MOSI,
    SPI_MISO,
    SPI_SCK,
    I2C_SDA,
    I2C_SCL,
    UART_TX,
    UART_RX,
    RMT_TX,
    RMT_RX,
    INPUT_IRQ,
    ADC1
};

enum class PinErrorCode : uint8_t {
    OK = 0,
    OUT_OF_RANGE,
    NONEXISTENT_S3_GPIO,
    INTERNAL_FLASH_PIN,
    OPI_PSRAM_PIN,
    PSRAM_ADJACENT_PIN,
    NATIVE_USB_PIN,
    UNSAFE_STRAPPING_PIN,
    DUPLICATE_PIN
};

struct PinValidationResult {
    bool valid = true;
    PinErrorCode code = PinErrorCode::OK;
    int8_t offendingPin = -1;
    const char* signalA = nullptr;
    const char* signalB = nullptr;
    char message[96] = {0};
};

struct PinConfig {
    int8_t spi2Mosi = SentinelPins::SPI2_MOSI;
    int8_t spi2Sck = SentinelPins::SPI2_SCK;
    int8_t spi2Miso = SentinelPins::SPI2_MISO;
    int8_t tftCs = SentinelPins::TFT_CS;
    int8_t tftDc = SentinelPins::TFT_DC;
    int8_t tftRst = SentinelPins::TFT_RST;
    int8_t tftBl = SentinelPins::TFT_BL;
    int8_t sdCs = SentinelPins::SD_CS;
    int8_t touchCs = SentinelPins::TOUCH_CS;

    int8_t spi3Miso = SentinelPins::SPI3_MISO;
    int8_t spi3Sck = SentinelPins::SPI3_SCK;
    int8_t spi3Mosi = SentinelPins::SPI3_MOSI;
    int8_t cc1101Cs = SentinelPins::CC1101_CS;
    int8_t cc1101Gdo0 = SentinelPins::CC1101_GDO0;
    int8_t cc1101Gdo2 = SentinelPins::CC1101_GDO2;
    int8_t nrf24Csn = SentinelPins::NRF24_CSN;
    int8_t nrf24Ce = SentinelPins::NRF24_CE;

    int8_t i2cSda = SentinelPins::I2C0_SDA;
    int8_t i2cScl = SentinelPins::I2C0_SCL;

    int8_t gpsTx = SentinelPins::GPS_TX;
    int8_t gpsRx = SentinelPins::GPS_RX;

    int8_t irRx = SentinelPins::IR_RX;
    int8_t irTx = SentinelPins::IR_TX;
    int8_t rgbLed = SentinelPins::RGB_LED;
    int8_t batAdc = SentinelPins::BAT_ADC;

    int8_t btnSel = SentinelPins::BTN_SEL;
    int8_t btnUp = SentinelPins::BTN_UP;
    int8_t btnDown = SentinelPins::BTN_DOWN;
    int8_t encA = SentinelPins::ENC_A;
    int8_t encB = SentinelPins::ENC_B;

    int8_t nfcSpiCs = SentinelPins::NFC_SPI_CS;
    int8_t nfcIrq = SentinelPins::NFC_IRQ;
    int8_t nfcRst = SentinelPins::NFC_RST;

    static PinConfig defaults();
};

class PinGuardrails {
  public:
#if defined(ARDUINO_USB_MODE) && (ARDUINO_USB_MODE == 0)
    static constexpr bool kDefaultUsbActive = true;
#else
    static constexpr bool kDefaultUsbActive = true;
#endif

    static bool isValidEsp32S3Gpio(int8_t gpio);
    static PinValidationResult validatePin(int8_t gpio, PinRole role,
                                           bool usbActive = kDefaultUsbActive);
    static PinValidationResult validateConfig(const PinConfig& cfg,
                                              bool usbActive = kDefaultUsbActive);
};
