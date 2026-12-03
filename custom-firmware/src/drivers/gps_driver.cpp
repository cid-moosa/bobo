#include "drivers/gps_driver.h"

#include <stdio.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <TinyGPS++.h>
#include "driver/gpio.h"

namespace {
constexpr size_t GPS_UART_READ_BUDGET = 128;
constexpr uint32_t GPS_NMEA_STALE_MS = 5000;
}  // namespace
#endif

struct GpsDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    TinyGPSPlus gps;
#else
    uint8_t unused = 0;
#endif
};

GpsDriver::GpsDriver() = default;

GpsDriver::~GpsDriver() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_uartBegun) {
        Serial1.end();
        _uartBegun = false;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

bool GpsDriver::init() {
    return init(BusManager::instance().activePins(), 9600);
}

bool GpsDriver::init(const PinConfig& pins, uint32_t baudRate) {
    _rxPin = pins.gpsRx;
    _txPin = pins.gpsTx;
    _baudRate = (baudRate > 0) ? baudRate : 9600;
    _fix = GpsFixData{};
    _nmeaSeen = false;
    _lastNmeaMs = 0;

    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_uartBegun) {
        Serial1.end();
        _uartBegun = false;
    }

    if (!PinGuardrails::isValidEsp32S3Gpio(_rxPin)) {
        _initialized = true;
        return false;
    }

    const int8_t txArg = PinGuardrails::isValidEsp32S3Gpio(_txPin) ? _txPin : -1;
    pinMode(static_cast<uint8_t>(_rxPin), INPUT_PULLUP);
    Serial1.begin(_baudRate, SERIAL_8N1, _rxPin, txArg);
    gpio_pullup_en(static_cast<gpio_num_t>(_rxPin));
    _uartBegun = true;
    _initialized = true;
    return true;
#else
    _initialized = true;
    (void)_rxPin;
    (void)_txPin;
    return false;
#endif
}

void GpsDriver::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_uartBegun || _impl == nullptr) {
        return;
    }

    size_t budget = GPS_UART_READ_BUDGET;
    while (Serial1.available() > 0 && budget > 0) {
        const int ch = Serial1.read();
        if (ch < 0) {
            break;
        }
        --budget;
        _impl->gps.encode(static_cast<char>(ch));
    }

    // Require actual checksum-validated NMEA sentences so floating UART RX noise
    // does not trigger false "NMEA OK" readings when no GPS receiver is wired.
    const uint32_t nowPassed = _impl->gps.passedChecksum();
    const bool newSentence = (nowPassed > _fix.passedChecksums);
    const uint32_t now = millis();
    if (newSentence) {
        _lastNmeaMs = now;
        _nmeaSeen = true;
    } else if (_nmeaSeen && static_cast<uint32_t>(now - _lastNmeaMs) > GPS_NMEA_STALE_MS) {
        _nmeaSeen = false;
    }

    _fix.nmeaSeen = _nmeaSeen;
    _fix.charsProcessed = _impl->gps.charsProcessed();
    _fix.passedChecksums = nowPassed;
    _fix.failedChecksums = _impl->gps.failedChecksum();

    _fix.locationValid = _impl->gps.location.isValid();
    if (_fix.locationValid) {
        _fix.latitude = _impl->gps.location.lat();
        _fix.longitude = _impl->gps.location.lng();
        _fix.locationAgeMs = _impl->gps.location.age();
    }

    _fix.altitudeValid = _impl->gps.altitude.isValid();
    if (_fix.altitudeValid) {
        _fix.altitudeMeters = _impl->gps.altitude.meters();
    }

    _fix.speedValid = _impl->gps.speed.isValid();
    if (_fix.speedValid) {
        _fix.speedKmph = _impl->gps.speed.kmph();
    }

    _fix.courseValid = _impl->gps.course.isValid();
    if (_fix.courseValid) {
        _fix.courseDeg = _impl->gps.course.deg();
    }

    if (_impl->gps.satellites.isValid()) {
        _fix.satellites = _impl->gps.satellites.value();
    }
    if (_impl->gps.hdop.isValid()) {
        _fix.hdop = _impl->gps.hdop.hdop();
    }

    _fix.dateValid = _impl->gps.date.isValid();
    if (_fix.dateValid) {
        _fix.year = _impl->gps.date.year();
        _fix.month = _impl->gps.date.month();
        _fix.day = _impl->gps.date.day();
    }

    _fix.timeValid = _impl->gps.time.isValid();
    if (_fix.timeValid) {
        _fix.hour = _impl->gps.time.hour();
        _fix.minute = _impl->gps.time.minute();
        _fix.second = _impl->gps.time.second();
    }
#endif
}

DriverStatus GpsDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _nmeaSeen;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (!_uartBegun) {
        snprintf(st.summary, sizeof(st.summary), "pins unassigned");
    } else if (!_nmeaSeen) {
        snprintf(st.summary, sizeof(st.summary), "UART1 RX%d no NMEA", static_cast<int>(_rxPin));
    } else if (_fix.locationValid) {
        snprintf(st.summary, sizeof(st.summary), "FIX %.4f,%.4f (%lusat)", _fix.latitude, _fix.longitude,
                 static_cast<unsigned long>(_fix.satellites));
    } else {
        snprintf(st.summary, sizeof(st.summary), "NMEA OK NO-FIX (%lusat)",
                 static_cast<unsigned long>(_fix.satellites));
    }
    return st;
}
