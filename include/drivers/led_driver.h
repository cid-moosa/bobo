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

enum class LedMode : uint8_t {
    OFF = 0,
    SOLID,
    PULSE,
    BREATHE,
    BLINK,
    RAINBOW
};

class LedDriver {
  public:
    using Status = DriverStatus;

    LedDriver();
    ~LedDriver();

    LedDriver(const LedDriver&) = delete;
    LedDriver& operator=(const LedDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    void update();
    DriverStatus status() const;
    bool isConnected() const { return _connected; }

    void setMode(LedMode mode, uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs = 1500);
    void setSolid(uint8_t r, uint8_t g, uint8_t b);
    void setPulse(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs = 1200);
    void setBreathe(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs = 2200);
    void setBlink(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs = 500);
    void setRainbow(uint16_t periodMs = 3000);
    void off();

    void setBrightness(uint8_t brightness);
    uint8_t brightness() const { return _brightness; }
    LedMode mode() const { return _mode; }

  private:
    void pushColor(uint8_t r, uint8_t g, uint8_t b);

    int8_t _pin = -1;
    bool _initialized = false;
    bool _connected = false;
    LedMode _mode = LedMode::OFF;
    uint8_t _r = 0;
    uint8_t _g = 0;
    uint8_t _b = 0;
    uint8_t _brightness = 48;
    uint16_t _periodMs = 1500;
    uint32_t _modeStartMs = 0;
    uint32_t _lastRenderMs = 0;
    bool _dirty = false;

    struct Impl;
    Impl* _impl = nullptr;
};
