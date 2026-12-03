#pragma once

#include <stdint.h>

#include "bus_manager.h"
#include "pin_guardrails.h"

#ifndef SENTINEL_DRIVER_STATUS_DEFINED
#define SENTINEL_DRIVER_STATUS_DEFINED
struct DriverStatus {
    bool initialized = false;
    bool connected = false;
    char summary[64] = {};
};
#endif

enum class OledController : uint8_t {
    AUTO = 0,
    SSD1306,
    SH1106
};

struct TftConfig {
    uint16_t width = 240;
    uint16_t height = 320;
    uint8_t rotation = 0;
    uint8_t offsetX = 0;
    uint8_t offsetY = 0;
    bool invertColors = true;
    bool rgbOrder = false;
    bool invertBacklight = false;
    bool enableWithOled = false;
    uint8_t colorDepth = 16;
    uint32_t spiWriteHz = 40000000;
};

class DisplayDriver {
  public:
    using Status = DriverStatus;

    DisplayDriver();
    ~DisplayDriver();

    DisplayDriver(const DisplayDriver&) = delete;
    DisplayDriver& operator=(const DisplayDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    bool init(BusManager& bus, const PinConfig& pins, const TftConfig& tftCfg = TftConfig{},
              OledController oledCtrl = OledController::AUTO);
    bool configureTft(const PinConfig& pins, const TftConfig& tftCfg);
    void setOledController(OledController ctrl) { _oledControllerPref = ctrl; }

    void update();
    DriverStatus status() const;

    bool isConnected() const { return _oledConnected || _tftConnected; }
    bool isOled() const { return _oledConnected; }
    bool isTft() const { return _tftConnected; }
    uint8_t oledAddress() const { return _oledAddr; }

    uint16_t width() const;
    uint16_t height() const;

    void clearBuffer();
    void drawText(int16_t x, int16_t y, const char* txt, uint8_t size = 1, bool inv = false);
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, bool fill = false);
    void drawHLine(int16_t x, int16_t y, int16_t w);
    void drawXbm(int16_t x, int16_t y, int16_t w, int16_t h, const uint8_t* progmemXbm, uint16_t color = 0xFFFF);
    void drawXbmScaled(int16_t dstX, int16_t dstY, int16_t dstW, int16_t dstH,
                       int16_t srcW, int16_t srcH, const uint8_t* progmemXbm, uint16_t color = 0xFFFF);
    void sendBuffer();
    void setBacklight(uint8_t level);
    uint8_t backlight() const { return _backlight; }

  private:
    bool initOled(const PinConfig& pins);
    bool initTft(const PinConfig& pins, const TftConfig& tftCfg);
    void teardownOled();
    void teardownTft();

    BusManager* _bus = nullptr;
    PinConfig _pins = {};
    TftConfig _tftCfg = {};
    OledController _oledControllerPref = OledController::AUTO;
    OledController _detectedOled = OledController::SSD1306;
    uint8_t _oledAddr = 0;
    uint8_t _backlight = 200;
    bool _initialized = false;
    bool _oledConnected = false;
    bool _tftConnected = false;
    bool _backlightAttached = false;

    struct Impl;
    Impl* _impl = nullptr;
};
