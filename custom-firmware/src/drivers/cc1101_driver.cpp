#include "drivers/cc1101_driver.h"

#include <math.h>
#include <stdio.h>

#include "config.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <RadioLib.h>
#endif

struct Cc1101Driver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    Module* mod = nullptr;
    CC1101* radio = nullptr;
#else
    uint8_t unused = 0;
#endif
};

Cc1101Driver::Cc1101Driver() = default;

Cc1101Driver::~Cc1101Driver() {
    sleep();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr) {
        delete _impl->radio;
        _impl->radio = nullptr;
        delete _impl->mod;
        _impl->mod = nullptr;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

bool Cc1101Driver::init() {
    BusManager& bus = BusManager::instance();
    return init(bus, bus.activePins());
}

bool Cc1101Driver::init(const PinConfig& pins) {
    return init(BusManager::instance(), pins);
}

bool Cc1101Driver::init(BusManager& bus, const PinConfig& pins) {
    _bus = &bus;
    _csPin = pins.cc1101Cs;
    _gdo0Pin = pins.cc1101Gdo0;
    _gdo2Pin = pins.cc1101Gdo2;

    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    delete _impl->radio;
    _impl->radio = nullptr;
    delete _impl->mod;
    _impl->mod = nullptr;
    _connected = false;
    _chipVersion = -1;

    if (!PinGuardrails::isValidEsp32S3Gpio(_csPin)) {
        _initialized = true;
        return false;
    }
    if (!_bus->isInitialized(BusId::SPI3_HSPI) || _bus->spi3() == nullptr) {
        _initialized = true;
        return false;
    }

    pinMode(static_cast<uint8_t>(_csPin), OUTPUT);
    digitalWrite(static_cast<uint8_t>(_csPin), HIGH);

    const uint32_t irqPin = PinGuardrails::isValidEsp32S3Gpio(_gdo0Pin) ? static_cast<uint32_t>(_gdo0Pin) : RADIOLIB_NC;
    const uint32_t gpioPin = PinGuardrails::isValidEsp32S3Gpio(_gdo2Pin) ? static_cast<uint32_t>(_gdo2Pin) : RADIOLIB_NC;

    _impl->mod = new Module(static_cast<uint32_t>(_csPin), irqPin, RADIOLIB_NC, gpioPin, *_bus->spi3(),
                            SPISettings(4000000, MSBFIRST, SPI_MODE0));
    _impl->radio = new CC1101(_impl->mod);
    if (_impl->mod == nullptr || _impl->radio == nullptr) {
        _initialized = true;
        return false;
    }

    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        _initialized = true;
        return false;
    }

    BusManager::preDeselectSpiDevices(_bus->activePins());

    ConfigFSK_t cfg;
    cfg.frequency = _frequencyHz;
    cfg.bitRate = 4800;
    cfg.frequencyDeviation = RADIOLIB_UNIT_KILO(5);
    cfg.receiverBandwidth = RADIOLIB_UNIT_KILO(125);
    cfg.power = 10;
    cfg.preambleLength = 16;

    _lastStatus = _impl->radio->begin(cfg);
    if (_lastStatus != RADIOLIB_ERR_NONE) {
        _initialized = true;
        _connected = false;
        return false;
    }

    _chipVersion = _impl->radio->getChipVersion();
    _initialized = true;
    _connected = true;
    return true;
#else
    _initialized = true;
    _connected = false;
    (void)_csPin;
    (void)_gdo0Pin;
    (void)_gdo2Pin;
    return false;
#endif
}

void Cc1101Driver::update() {
    // Non-blocking driver; Sub-GHz modules poll packets or RSSI explicitly under BusLock.
}

DriverStatus Cc1101Driver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _connected;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (_connected) {
        const float mhz = static_cast<float>(_frequencyHz) / 1000000.0f;
        snprintf(st.summary, sizeof(st.summary), "CC1101 v0x%02X %.2fMHz %s",
                 static_cast<unsigned>(_chipVersion & 0xFF), mhz, _ookEnabled ? "OOK" : "FSK");
    } else if (!PinGuardrails::isValidEsp32S3Gpio(_csPin)) {
        snprintf(st.summary, sizeof(st.summary), "pins unassigned");
    } else {
        snprintf(st.summary, sizeof(st.summary), "absent on SPI3 err=%d", static_cast<int>(_lastStatus));
    }
    return st;
}

bool Cc1101Driver::setFrequencyHz(uint32_t freqHz) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setFrequency(freqHz);
    if (_lastStatus == RADIOLIB_ERR_NONE) {
        _frequencyHz = freqHz;
        return true;
    }
    return false;
#else
    (void)freqHz;
    return false;
#endif
}

bool Cc1101Driver::setFrequencyMhz(float freqMhz) {
    if (freqMhz <= 0.0f) {
        return false;
    }
    const uint32_t freqHz = static_cast<uint32_t>(lroundf(freqMhz * 1000000.0f));
    return setFrequencyHz(freqHz);
}

bool Cc1101Driver::setBitRateBps(uint32_t bitRateBps) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setBitRate(bitRateBps);
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    (void)bitRateBps;
    return false;
#endif
}

bool Cc1101Driver::setRxBandwidthHz(uint32_t bwHz) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setRxBandwidth(bwHz);
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    (void)bwHz;
    return false;
#endif
}

bool Cc1101Driver::setFrequencyDeviationHz(uint32_t devHz) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setFrequencyDeviation(devHz);
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    (void)devHz;
    return false;
#endif
}

bool Cc1101Driver::setOutputPowerDbm(int8_t dBm) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setOutputPower(dBm);
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    (void)dBm;
    return false;
#endif
}

bool Cc1101Driver::setOokMode(bool enableOok) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->setOOK(enableOok);
    if (_lastStatus == RADIOLIB_ERR_NONE) {
        _ookEnabled = enableOok;
        return true;
    }
    return false;
#else
    (void)enableOok;
    return false;
#endif
}

bool Cc1101Driver::startReceive() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->startReceive();
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    return false;
#endif
}

size_t Cc1101Driver::availablePacketLength() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return 0;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return 0;
    }
    return _impl->radio->getPacketLength(true);
#else
    return 0;
#endif
}

bool Cc1101Driver::readPacket(uint8_t* outBuf, size_t maxLen, size_t* outLen, float* outRssiDbm, uint8_t* outLqi) {
    if (outLen != nullptr) {
        *outLen = 0;
    }
    if (outBuf == nullptr || maxLen == 0) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    size_t pktLen = _impl->radio->getPacketLength(true);
    if (pktLen == 0) {
        return false;
    }
    if (pktLen > maxLen) {
        pktLen = maxLen;
    }
    _lastStatus = _impl->radio->readData(outBuf, pktLen);
    if (_lastStatus != RADIOLIB_ERR_NONE) {
        return false;
    }
    if (outLen != nullptr) {
        *outLen = pktLen;
    }
    if (outRssiDbm != nullptr) {
        *outRssiDbm = _impl->radio->getRSSI();
    }
    if (outLqi != nullptr) {
        *outLqi = _impl->radio->getLQI();
    }
    return true;
#else
    (void)outRssiDbm;
    (void)outLqi;
    return false;
#endif
}

bool Cc1101Driver::transmitPacket(const uint8_t* data, size_t len) {
    if (data == nullptr || len == 0 || len > MAX_PACKET_LEN) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->transmit(data, len);
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    return false;
#endif
}

bool Cc1101Driver::startDirectTx() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->transmitDirect();
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    return false;
#endif
}

bool Cc1101Driver::standby() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->standby();
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    return false;
#endif
}

bool Cc1101Driver::sleep() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _lastStatus = _impl->radio->sleep();
    return _lastStatus == RADIOLIB_ERR_NONE;
#else
    return false;
#endif
}

float Cc1101Driver::getRssiDbm() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _impl->radio == nullptr || _bus == nullptr) {
        return -128.0f;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return -128.0f;
    }
    return _impl->radio->getRSSI();
#else
    return -128.0f;
#endif
}
