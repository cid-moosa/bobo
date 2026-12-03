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

struct GpsFixData {
    bool nmeaSeen = false;
    bool locationValid = false;
    bool altitudeValid = false;
    bool speedValid = false;
    bool courseValid = false;
    bool dateValid = false;
    bool timeValid = false;

    double latitude = 0.0;
    double longitude = 0.0;
    double altitudeMeters = 0.0;
    double speedKmph = 0.0;
    double courseDeg = 0.0;
    double hdop = 0.0;
    uint32_t satellites = 0;

    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;

    uint32_t locationAgeMs = 0;
    uint32_t charsProcessed = 0;
    uint32_t passedChecksums = 0;
    uint32_t failedChecksums = 0;
};

class GpsDriver {
  public:
    using Status = DriverStatus;

    GpsDriver();
    ~GpsDriver();

    GpsDriver(const GpsDriver&) = delete;
    GpsDriver& operator=(const GpsDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins, uint32_t baudRate = 9600);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _nmeaSeen; }
    bool isUartReady() const { return _uartBegun; }
    bool hasFix() const { return _fix.locationValid; }
    const GpsFixData& fix() const { return _fix; }
    uint32_t baudRate() const { return _baudRate; }

  private:
    int8_t _rxPin = -1;
    int8_t _txPin = -1;
    uint32_t _baudRate = 9600;
    bool _initialized = false;
    bool _uartBegun = false;
    bool _nmeaSeen = false;
    uint32_t _lastNmeaMs = 0;
    GpsFixData _fix = {};

    struct Impl;
    Impl* _impl = nullptr;
};
