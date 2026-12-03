#include "drivers/display_driver.h"

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "psram_allocator.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <U8g2lib.h>
#include <Wire.h>
#include <driver/spi_master.h>
#endif

#if !defined(UNIT_TEST) && defined(ARDUINO)
namespace {

class SentinelLgfxPanel : public lgfx::LGFX_Device {
  public:
    lgfx::Bus_SPI bus;
    lgfx::Panel_ST7789 panel;

    bool setup(const PinConfig& pins, const TftConfig& cfg) {
        auto bcfg = bus.config();
        bcfg.spi_host = SPI2_HOST;
        bcfg.spi_mode = 0;
        bcfg.freq_write = cfg.spiWriteHz;
        bcfg.freq_read = 16000000;
        bcfg.spi_3wire = false;
        bcfg.use_lock = true;
        bcfg.dma_channel = SPI_DMA_CH_AUTO;
        bcfg.pin_sclk = pins.spi2Sck;
        bcfg.pin_mosi = pins.spi2Mosi;
        bcfg.pin_miso = pins.spi2Miso;
        bcfg.pin_dc = pins.tftDc;
        bus.config(bcfg);
        panel.setBus(&bus);

        auto pcfg = panel.config();
        pcfg.pin_cs = pins.tftCs;
        pcfg.pin_rst = pins.tftRst;
        pcfg.pin_busy = -1;
        pcfg.panel_width = cfg.width;
        pcfg.panel_height = cfg.height;
        pcfg.memory_width = cfg.width;
        pcfg.memory_height = cfg.height;
        pcfg.offset_x = cfg.offsetX;
        pcfg.offset_y = cfg.offsetY;
        pcfg.offset_rotation = 0;
        pcfg.dummy_read_pixel = 8;
        pcfg.dummy_read_bits = 1;
        pcfg.readable = true;
        pcfg.invert = cfg.invertColors;
        pcfg.rgb_order = cfg.rgbOrder;
        pcfg.dlen_16bit = false;
        pcfg.bus_shared = true;
        panel.config(pcfg);

        setPanel(&panel);
        if (!lgfx::LGFX_Device::init()) {
            return false;
        }
        setRotation(cfg.rotation);
        return true;
    }
};

bool probeI2cOledAddress(TwoWire* wire, uint8_t addr, OledController* guessedCtrl) {
    if (wire == nullptr) {
        return false;
    }
    wire->beginTransmission(addr);
    if (wire->endTransmission(true) != 0) {
        return false;
    }
    if (guessedCtrl != nullptr) {
        *guessedCtrl = OledController::SSD1306;
    }
    return true;
}

}  // namespace
#endif

struct DisplayDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    U8G2* u8g2 = nullptr;
    SentinelLgfxPanel* tft = nullptr;
    LGFX_Sprite* sprite = nullptr;
#else
    uint8_t unused = 0;
#endif
};

DisplayDriver::DisplayDriver() = default;

DisplayDriver::~DisplayDriver() {
    teardownOled();
    teardownTft();
    delete _impl;
    _impl = nullptr;
}

bool DisplayDriver::init() {
    BusManager& bus = BusManager::instance();
    return init(bus, bus.activePins());
}

bool DisplayDriver::init(const PinConfig& pins) {
    return init(BusManager::instance(), pins);
}

bool DisplayDriver::init(BusManager& bus, const PinConfig& pins, const TftConfig& tftCfg, OledController oledCtrl) {
    _bus = &bus;
    _pins = pins;
    _tftCfg = tftCfg;
    _oledControllerPref = oledCtrl;

    if (_impl == nullptr) {
        _impl = new Impl();
    }

    teardownOled();
    teardownTft();

    _oledConnected = initOled(pins);
    _tftConnected = (!_oledConnected || tftCfg.enableWithOled) ? initTft(pins, tftCfg) : false;
    _initialized = true;

    if (isConnected()) {
        setBacklight(_backlight);
    }
    return isConnected();
}

bool DisplayDriver::configureTft(const PinConfig& pins, const TftConfig& tftCfg) {
    if (_bus == nullptr) {
        _bus = &BusManager::instance();
    }
    if (_impl == nullptr) {
        _impl = new Impl();
    }
    _pins = pins;
    _tftCfg = tftCfg;
    teardownTft();
    _tftConnected = initTft(pins, tftCfg);
    _initialized = true;
    if (_tftConnected) {
        setBacklight(_backlight);
    }
    return _tftConnected;
}

bool DisplayDriver::initOled(const PinConfig& pins) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || _impl == nullptr) {
        return false;
    }
    if (!_bus->isInitialized(BusId::I2C0_WIRE) || _bus->i2c0() == nullptr) {
        return false;
    }
    if (!PinGuardrails::isValidEsp32S3Gpio(pins.i2cSda) || !PinGuardrails::isValidEsp32S3Gpio(pins.i2cScl)) {
        return false;
    }

    BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }

    TwoWire* wire = _bus->i2c0();
    OledController guessed = OledController::SSD1306;
    uint8_t foundAddr = 0;
    if (probeI2cOledAddress(wire, 0x3C, &guessed)) {
        foundAddr = 0x3C;
    } else if (probeI2cOledAddress(wire, 0x3D, &guessed)) {
        foundAddr = 0x3D;
    } else {
        return false;
    }

    _oledAddr = foundAddr;
    _detectedOled = (_oledControllerPref == OledController::AUTO) ? guessed : _oledControllerPref;

    // BusManager already initialized Wire with (pins.i2cSda, pins.i2cScl, freq);
    // pass U8X8_PIN_NONE for clock/data so U8g2 does not call pinMode() and detach periman.
    if (_detectedOled == OledController::SH1106) {
        _impl->u8g2 = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(U8G2_R0);
    } else {
        _impl->u8g2 = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(U8G2_R0);
    }

    if (_impl->u8g2 == nullptr) {
        return false;
    }

    _impl->u8g2->setI2CAddress(static_cast<uint8_t>(foundAddr << 1));
    _impl->u8g2->setBusClock(_bus->i2cFreqHz());
    _impl->u8g2->initDisplay();
    _impl->u8g2->clearDisplay();
    _impl->u8g2->setPowerSave(0);

    _impl->u8g2->setFont(u8g2_font_6x10_tf);
    _impl->u8g2->setFontPosTop();
    _impl->u8g2->setDrawColor(1);
    _impl->u8g2->clearBuffer();
    wire->beginTransmission(_oledAddr);
    if (wire->endTransmission(true) == 0) {
        _impl->u8g2->sendBuffer();
    }
    return true;
#else
    (void)pins;
    return false;
#endif
}

bool DisplayDriver::initTft(const PinConfig& pins, const TftConfig& tftCfg) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || _impl == nullptr) {
        return false;
    }
    if (!PinGuardrails::isValidEsp32S3Gpio(pins.tftCs) || !PinGuardrails::isValidEsp32S3Gpio(pins.tftDc)) {
        return false;
    }
    if (!PinGuardrails::isValidEsp32S3Gpio(pins.spi2Sck) || !PinGuardrails::isValidEsp32S3Gpio(pins.spi2Mosi)) {
        return false;
    }
    if (!_bus->isInitialized(BusId::SPI2_FSPI)) {
        return false;
    }

    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }

    BusManager::preDeselectSpiDevices(pins);

    _impl->tft = new SentinelLgfxPanel();
    if (_impl->tft == nullptr || !_impl->tft->setup(pins, tftCfg)) {
        delete _impl->tft;
        _impl->tft = nullptr;
        return false;
    }

    _impl->sprite = new LGFX_Sprite(_impl->tft);
    if (_impl->sprite == nullptr) {
        delete _impl->tft;
        _impl->tft = nullptr;
        return false;
    }

    const bool usePsram = PsramAllocator::isPsramAvailable();
    _impl->sprite->setPsram(usePsram);
    _impl->sprite->setColorDepth(tftCfg.colorDepth == 8 ? 8 : 16);
    if (_impl->sprite->createSprite(_impl->tft->width(), _impl->tft->height()) == nullptr) {
        _impl->sprite->setPsram(false);
        _impl->sprite->setColorDepth(8);
        if (_impl->sprite->createSprite(_impl->tft->width(), _impl->tft->height()) == nullptr) {
            delete _impl->sprite;
            _impl->sprite = nullptr;
            delete _impl->tft;
            _impl->tft = nullptr;
            return false;
        }
    }

    _impl->sprite->setTextWrap(false);
    _impl->sprite->fillScreen(TFT_BLACK);
    _impl->sprite->pushSprite(0, 0);

    if (PinGuardrails::isValidEsp32S3Gpio(pins.tftBl)) {
        _backlightAttached = ledcAttach(static_cast<uint8_t>(pins.tftBl), 5000, 8);
    }
    return true;
#else
    (void)pins;
    (void)tftCfg;
    (void)_backlightAttached;
    return false;
#endif
}

void DisplayDriver::teardownOled() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->u8g2 != nullptr) {
        delete _impl->u8g2;
        _impl->u8g2 = nullptr;
    }
#endif
    _oledConnected = false;
    _oledAddr = 0;
}

void DisplayDriver::teardownTft() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_backlightAttached && PinGuardrails::isValidEsp32S3Gpio(_pins.tftBl)) {
        ledcDetach(static_cast<uint8_t>(_pins.tftBl));
        _backlightAttached = false;
    }
    if (_impl != nullptr) {
        if (_impl->sprite != nullptr) {
            _impl->sprite->deleteSprite();
            delete _impl->sprite;
            _impl->sprite = nullptr;
        }
        if (_impl->tft != nullptr) {
            delete _impl->tft;
            _impl->tft = nullptr;
        }
    }
#endif
    _tftConnected = false;
}

void DisplayDriver::update() {
    // Rendering is driven explicitly by UI/Mascot via draw*() + sendBuffer().
}

DriverStatus DisplayDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = isConnected();
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (_tftConnected && _oledConnected) {
        snprintf(st.summary, sizeof(st.summary), "TFT:%ux%u + OLED:0x%02X", width(), height(), _oledAddr);
    } else if (_tftConnected) {
        snprintf(st.summary, sizeof(st.summary), "ST7789 %ux%u SPI2", width(), height());
    } else if (_oledConnected) {
        const char* chip = (_detectedOled == OledController::SH1106) ? "SH1106" : "SSD1306";
        snprintf(st.summary, sizeof(st.summary), "%s 128x64 @0x%02X", chip, _oledAddr);
    } else {
        snprintf(st.summary, sizeof(st.summary), "absent (headless)");
    }
    return st;
}

uint16_t DisplayDriver::width() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_tftConnected && _impl != nullptr && _impl->tft != nullptr) {
        return static_cast<uint16_t>(_impl->tft->width());
    }
    if (_oledConnected && _impl != nullptr && _impl->u8g2 != nullptr) {
        return static_cast<uint16_t>(_impl->u8g2->getDisplayWidth());
    }
#endif
    return 128;
}

uint16_t DisplayDriver::height() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_tftConnected && _impl != nullptr && _impl->tft != nullptr) {
        return static_cast<uint16_t>(_impl->tft->height());
    }
    if (_oledConnected && _impl != nullptr && _impl->u8g2 != nullptr) {
        return static_cast<uint16_t>(_impl->u8g2->getDisplayHeight());
    }
#endif
    return 64;
}

void DisplayDriver::clearBuffer() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->clearBuffer();
    }
    if (_tftConnected && _impl->sprite != nullptr) {
        _impl->sprite->fillScreen(TFT_BLACK);
    }
#endif
}

void DisplayDriver::drawText(int16_t x, int16_t y, const char* txt, uint8_t size, bool inv) {
    if (txt == nullptr) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    const uint8_t fontScale = (size == 0) ? 1 : size;

    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setFont(fontScale >= 2 ? u8g2_font_9x15B_tf : u8g2_font_6x10_tf);
        _impl->u8g2->setFontPosTop();
        if (inv) {
            const uint16_t tw = _impl->u8g2->getStrWidth(txt);
            const uint16_t th = static_cast<uint16_t>(_impl->u8g2->getMaxCharHeight());
            _impl->u8g2->setDrawColor(1);
            _impl->u8g2->drawBox(x > 0 ? x - 1 : 0, y, tw + 2, th + 1);
            _impl->u8g2->setDrawColor(0);
            _impl->u8g2->drawStr(x, y, txt);
            _impl->u8g2->setDrawColor(1);
        } else {
            _impl->u8g2->setDrawColor(1);
            _impl->u8g2->drawStr(x, y, txt);
        }
    }

    if (_tftConnected && _impl->sprite != nullptr) {
        _impl->sprite->setTextSize(fontScale);
        if (inv) {
            _impl->sprite->setTextColor(TFT_BLACK, TFT_WHITE);
        } else {
            _impl->sprite->setTextColor(TFT_WHITE);
        }
        _impl->sprite->drawString(txt, x, y);
    }
#else
    (void)x;
    (void)y;
    (void)size;
    (void)inv;
#endif
}

void DisplayDriver::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, bool fill) {
    if (w <= 0 || h <= 0) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setDrawColor(1);
        if (fill) {
            _impl->u8g2->drawBox(x, y, static_cast<u8g2_uint_t>(w), static_cast<u8g2_uint_t>(h));
        } else {
            _impl->u8g2->drawFrame(x, y, static_cast<u8g2_uint_t>(w), static_cast<u8g2_uint_t>(h));
        }
    }
    if (_tftConnected && _impl->sprite != nullptr) {
        if (fill) {
            _impl->sprite->fillRect(x, y, w, h, TFT_WHITE);
        } else {
            _impl->sprite->drawRect(x, y, w, h, TFT_WHITE);
        }
    }
#else
    (void)x;
    (void)y;
    (void)fill;
#endif
}

void DisplayDriver::drawHLine(int16_t x, int16_t y, int16_t w) {
    if (w <= 0) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setDrawColor(1);
        _impl->u8g2->drawHLine(x, y, static_cast<u8g2_uint_t>(w));
    }
    if (_tftConnected && _impl->sprite != nullptr) {
        _impl->sprite->drawFastHLine(x, y, w, TFT_WHITE);
    }
#else
    (void)x;
    (void)y;
#endif
}

void DisplayDriver::drawXbm(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* progmemXbm, uint16_t color) {
    if (progmemXbm == nullptr || w <= 0 || h <= 0) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setDrawColor(color == 0 ? 0 : 1);
        _impl->u8g2->drawXBMP(x, y, static_cast<u8g2_uint_t>(w), static_cast<u8g2_uint_t>(h), progmemXbm);
        _impl->u8g2->setDrawColor(1);
    }
    if (_tftConnected && _impl->sprite != nullptr) {
        _impl->sprite->drawXBitmap(x, y, progmemXbm, w, h, color);
    }
#else
    (void)x;
    (void)y;
    (void)color;
#endif
}

void DisplayDriver::drawXbmScaled(int16_t dstX, int16_t dstY, int16_t dstW, int16_t dstH,
                                  int16_t srcW, int16_t srcH, const uint8_t* progmemXbm, uint16_t color) {
    if (progmemXbm == nullptr || dstW <= 0 || dstH <= 0 || srcW <= 0 || srcH <= 0) {
        return;
    }
    if (dstW == srcW && dstH == srcH) {
        drawXbm(dstX, dstY, srcW, srcH, progmemXbm, color);
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    const int32_t bpr = (static_cast<int32_t>(srcW) + 7) / 8;
    const uint8_t oledColor = (color == 0) ? 0 : 1;
    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setDrawColor(oledColor);
    }

    for (int32_t sy = 0; sy < srcH; ++sy) {
        const int32_t y0 = (sy * dstH) / srcH;
        const int32_t y1 = ((sy + 1) * dstH) / srcH;
        const int32_t boxH = (y1 > y0) ? (y1 - y0) : 1;
        const uint8_t* rowPtr = progmemXbm + sy * bpr;

        int32_t runStartX = -1;
        for (int32_t sx = 0; sx <= srcW; ++sx) {
            bool on = false;
            if (sx < srcW) {
                const uint8_t b = pgm_read_byte(&rowPtr[sx >> 3]);
                on = ((b >> (sx & 7)) & 1U) != 0U;
            }
            if (on && runStartX < 0) {
                runStartX = sx;
            } else if (!on && runStartX >= 0) {
                const int32_t x0 = (runStartX * dstW) / srcW;
                const int32_t x1 = (sx * dstW) / srcW;
                const int32_t boxW = (x1 > x0) ? (x1 - x0) : 1;
                if (_oledConnected && _impl->u8g2 != nullptr) {
                    _impl->u8g2->drawBox(static_cast<u8g2_uint_t>(dstX + x0),
                                         static_cast<u8g2_uint_t>(dstY + y0),
                                         static_cast<u8g2_uint_t>(boxW),
                                         static_cast<u8g2_uint_t>(boxH));
                }
                if (_tftConnected && _impl->sprite != nullptr) {
                    _impl->sprite->fillRect(static_cast<int32_t>(dstX) + x0,
                                            static_cast<int32_t>(dstY) + y0,
                                            boxW, boxH, color);
                }
                runStartX = -1;
            }
        }
    }

    if (_oledConnected && _impl->u8g2 != nullptr) {
        _impl->u8g2->setDrawColor(1);
    }
#else
    (void)dstX;
    (void)dstY;
    (void)color;
#endif
}

void DisplayDriver::sendBuffer() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr || _bus == nullptr) {
        return;
    }
    if (_oledConnected && _impl->u8g2 != nullptr) {
        BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (lock) {
            TwoWire* wire = _bus->i2c0();
            if (wire != nullptr && _oledAddr != 0) {
                wire->beginTransmission(_oledAddr);
                if (wire->endTransmission(true) != 0) {
                    return;
                }
            }
            _impl->u8g2->sendBuffer();
        }
    }
    if (_tftConnected && _impl->sprite != nullptr && _impl->tft != nullptr) {
        BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (lock) {
            _impl->sprite->pushSprite(0, 0);
        }
    }
#endif
}

void DisplayDriver::setBacklight(uint8_t level) {
    _backlight = level;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_oledConnected && _impl != nullptr && _impl->u8g2 != nullptr && _bus != nullptr) {
        BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (lock) {
            TwoWire* wire = _bus->i2c0();
            if (wire != nullptr && _oledAddr != 0) {
                wire->beginTransmission(_oledAddr);
                if (wire->endTransmission(true) != 0) {
                    return;
                }
            }
            _impl->u8g2->setPowerSave(level == 0 ? 1 : 0);
            if (level > 0) {
                _impl->u8g2->setContrast(level);
            }
        }
    }
    if (_tftConnected && _backlightAttached && PinGuardrails::isValidEsp32S3Gpio(_pins.tftBl)) {
        const uint8_t duty = _tftCfg.invertBacklight ? static_cast<uint8_t>(255U - level) : level;
        ledcWrite(static_cast<uint8_t>(_pins.tftBl), duty);
    }
#endif
}
