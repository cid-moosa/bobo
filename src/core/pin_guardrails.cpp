#include "pin_guardrails.h"

#include <cstdio>

namespace {

struct PinFieldDesc {
    const char* name;
    PinRole role;
    int8_t PinConfig::* member;
};

constexpr PinFieldDesc kPinFields[] = {
    {"spi2Mosi", PinRole::SPI_MOSI, &PinConfig::spi2Mosi},
    {"spi2Sck", PinRole::SPI_SCK, &PinConfig::spi2Sck},
    {"spi2Miso", PinRole::SPI_MISO, &PinConfig::spi2Miso},
    {"tftCs", PinRole::OUTPUT_CS, &PinConfig::tftCs},
    {"tftDc", PinRole::OUTPUT_SIGNAL, &PinConfig::tftDc},
    {"tftRst", PinRole::OUTPUT_SIGNAL, &PinConfig::tftRst},
    {"tftBl", PinRole::OUTPUT_PWM, &PinConfig::tftBl},
    {"sdCs", PinRole::OUTPUT_CS, &PinConfig::sdCs},
    {"touchCs", PinRole::OUTPUT_CS, &PinConfig::touchCs},
    {"spi3Miso", PinRole::SPI_MISO, &PinConfig::spi3Miso},
    {"spi3Sck", PinRole::SPI_SCK, &PinConfig::spi3Sck},
    {"spi3Mosi", PinRole::SPI_MOSI, &PinConfig::spi3Mosi},
    {"cc1101Cs", PinRole::OUTPUT_CS, &PinConfig::cc1101Cs},
    {"cc1101Gdo0", PinRole::INPUT_IRQ, &PinConfig::cc1101Gdo0},
    {"cc1101Gdo2", PinRole::INPUT_IRQ, &PinConfig::cc1101Gdo2},
    {"nrf24Csn", PinRole::OUTPUT_CS, &PinConfig::nrf24Csn},
    {"nrf24Ce", PinRole::OUTPUT_SIGNAL, &PinConfig::nrf24Ce},
    {"i2cSda", PinRole::I2C_SDA, &PinConfig::i2cSda},
    {"i2cScl", PinRole::I2C_SCL, &PinConfig::i2cScl},
    {"gpsTx", PinRole::UART_TX, &PinConfig::gpsTx},
    {"gpsRx", PinRole::UART_RX, &PinConfig::gpsRx},
    {"irRx", PinRole::RMT_RX, &PinConfig::irRx},
    {"irTx", PinRole::RMT_TX, &PinConfig::irTx},
    {"rgbLed", PinRole::OUTPUT_LED, &PinConfig::rgbLed},
    {"batAdc", PinRole::ADC1, &PinConfig::batAdc},
    {"btnSel", PinRole::INPUT_BUTTON, &PinConfig::btnSel},
    {"btnUp", PinRole::INPUT_BUTTON, &PinConfig::btnUp},
    {"btnDown", PinRole::INPUT_BUTTON, &PinConfig::btnDown},
    {"encA", PinRole::INPUT_BUTTON, &PinConfig::encA},
    {"encB", PinRole::INPUT_BUTTON, &PinConfig::encB},
    {"nfcSpiCs", PinRole::OUTPUT_CS, &PinConfig::nfcSpiCs},
    {"nfcIrq", PinRole::INPUT_IRQ, &PinConfig::nfcIrq},
    {"nfcRst", PinRole::OUTPUT_SIGNAL, &PinConfig::nfcRst},
};

PinValidationResult makeError(PinErrorCode code, int8_t gpio, const char* signalA,
                              const char* signalB, const char* detail) {
    PinValidationResult res;
    res.valid = false;
    res.code = code;
    res.offendingPin = gpio;
    res.signalA = signalA;
    res.signalB = signalB;
    if (signalA != nullptr && signalB != nullptr) {
        std::snprintf(res.message, sizeof(res.message), "%s: GPIO %d (%s vs %s)",
                      detail, static_cast<int>(gpio), signalA, signalB);
    } else if (signalA != nullptr) {
        std::snprintf(res.message, sizeof(res.message), "%s: GPIO %d (%s)",
                      detail, static_cast<int>(gpio), signalA);
    } else {
        std::snprintf(res.message, sizeof(res.message), "%s: GPIO %d",
                      detail, static_cast<int>(gpio));
    }
    return res;
}

}  // namespace

PinConfig PinConfig::defaults() {
    return PinConfig{};
}

bool PinGuardrails::isValidEsp32S3Gpio(int8_t gpio) {
    return (gpio >= 0 && gpio <= 21) || (gpio >= 26 && gpio <= 48);
}

PinValidationResult PinGuardrails::validatePin(int8_t gpio, PinRole role, bool usbActive) {
    if (gpio < 0 || gpio > 48) {
        return makeError(PinErrorCode::OUT_OF_RANGE, gpio, nullptr, nullptr,
                         "GPIO out of valid range (0-48)");
    }
    if (gpio >= 22 && gpio <= 25) {
        return makeError(PinErrorCode::NONEXISTENT_S3_GPIO, gpio, nullptr, nullptr,
                         "GPIO 22-25 not bonded on ESP32-S3");
    }
    if (gpio >= 26 && gpio <= 32) {
        return makeError(PinErrorCode::INTERNAL_FLASH_PIN, gpio, nullptr, nullptr,
                         "GPIO 26-32 reserved for internal SPI flash");
    }
    if (gpio >= 35 && gpio <= 37) {
        return makeError(PinErrorCode::OPI_PSRAM_PIN, gpio, nullptr, nullptr,
                         "GPIO 35-37 reserved for Octal OPI PSRAM");
    }
    if (gpio == 33 || gpio == 34) {
        return makeError(PinErrorCode::PSRAM_ADJACENT_PIN, gpio, nullptr, nullptr,
                         "GPIO 33-34 PSRAM-adjacent restricted on N16R8");
    }
    if (usbActive && (gpio == 19 || gpio == 20)) {
        return makeError(PinErrorCode::NATIVE_USB_PIN, gpio, nullptr, nullptr,
                         "GPIO 19-20 reserved for Native USB OTG");
    }
    if (gpio == 3 || gpio == 45 || gpio == 46) {
        return makeError(PinErrorCode::UNSAFE_STRAPPING_PIN, gpio, nullptr, nullptr,
                         "GPIO 3/45/46 unsafe strapping pin");
    }
    if (gpio == 0 && role != PinRole::INPUT_BUTTON) {
        return makeError(PinErrorCode::UNSAFE_STRAPPING_PIN, gpio, nullptr, nullptr,
                         "GPIO 0 allowed only for input button");
    }

    PinValidationResult ok;
    ok.valid = true;
    ok.code = PinErrorCode::OK;
    ok.offendingPin = -1;
    return ok;
}

PinValidationResult PinGuardrails::validateConfig(const PinConfig& cfg, bool usbActive) {
    const char* seenSignals[49] = {nullptr};

    for (const auto& field : kPinFields) {
        const int8_t gpio = cfg.*(field.member);
        if (gpio == -1) {
            continue;  // Unassigned optional pin
        }

        PinValidationResult pinRes = validatePin(gpio, field.role, usbActive);
        if (!pinRes.valid) {
            pinRes.signalA = field.name;
            std::snprintf(pinRes.message, sizeof(pinRes.message),
                          "Invalid %s GPIO %d (err=%u)",
                          field.name, static_cast<int>(gpio),
                          static_cast<unsigned>(pinRes.code));
            return pinRes;
        }

        if (seenSignals[gpio] != nullptr) {
            return makeError(PinErrorCode::DUPLICATE_PIN, gpio,
                             seenSignals[gpio], field.name,
                             "Duplicate GPIO assignment");
        }
        seenSignals[gpio] = field.name;
    }

    PinValidationResult ok;
    ok.valid = true;
    ok.code = PinErrorCode::OK;
    ok.offendingPin = -1;
    return ok;
}
