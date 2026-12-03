#include "drivers/rf24_driver.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <RF24.h>
#endif

struct Rf24Driver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    RF24 radio;
#else
    uint8_t unused = 0;
#endif
};

Rf24Driver::Rf24Driver() = default;

Rf24Driver::~Rf24Driver() {
    powerDown();
    delete _impl;
    _impl = nullptr;
}

bool Rf24Driver::init() {
    BusManager& bus = BusManager::instance();
    return init(bus, bus.activePins());
}

bool Rf24Driver::init(const PinConfig& pins) {
    return init(BusManager::instance(), pins);
}

bool Rf24Driver::init(BusManager& bus, const PinConfig& pins) {
    _bus = &bus;
    _cePin = pins.nrf24Ce;
    _csnPin = pins.nrf24Csn;

    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    _connected = false;
    if (!PinGuardrails::isValidEsp32S3Gpio(_cePin) || !PinGuardrails::isValidEsp32S3Gpio(_csnPin)) {
        _initialized = true;
        return false;
    }
    if (!_bus->isInitialized(BusId::SPI3_HSPI) || _bus->spi3() == nullptr) {
        _initialized = true;
        return false;
    }

    pinMode(static_cast<uint8_t>(_cePin), OUTPUT);
    digitalWrite(static_cast<uint8_t>(_cePin), LOW);
    pinMode(static_cast<uint8_t>(_csnPin), OUTPUT);
    digitalWrite(static_cast<uint8_t>(_csnPin), HIGH);

    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        _initialized = true;
        return false;
    }

    BusManager::preDeselectSpiDevices(_bus->activePins());
    const bool begun = _impl->radio.begin(
        _bus->spi3(), static_cast<rf24_gpio_pin_t>(_cePin), static_cast<rf24_gpio_pin_t>(_csnPin));
    const bool chipOk = begun && _impl->radio.isChipConnected();
    if (!chipOk) {
        _initialized = true;
        _connected = false;
        return false;
    }

    _impl->radio.setChannel(_channel);
    _impl->radio.setAutoAck(false);
    _impl->radio.setPALevel(RF24_PA_MAX);
    _impl->radio.setDataRate(RF24_2MBPS);
    _impl->radio.setPayloadSize(MAX_PAYLOAD);

    _initialized = true;
    _connected = true;
    return true;
#else
    _initialized = true;
    _connected = false;
    (void)_cePin;
    (void)_csnPin;
    (void)_listening;
    return false;
#endif
}

void Rf24Driver::update() {
    // Non-blocking driver; packet polling or spectrum scanning runs on demand via RF24 methods.
}

DriverStatus Rf24Driver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _connected;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (_connected) {
        snprintf(st.summary, sizeof(st.summary), "nRF24L01+ SPI3 ch%u", static_cast<unsigned>(_channel));
    } else if (!PinGuardrails::isValidEsp32S3Gpio(_cePin) || !PinGuardrails::isValidEsp32S3Gpio(_csnPin)) {
        snprintf(st.summary, sizeof(st.summary), "pins unassigned");
    } else {
        snprintf(st.summary, sizeof(st.summary), "absent on SPI3 CS%d", static_cast<int>(_csnPin));
    }
    return st;
}

bool Rf24Driver::probeConnection() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_initialized || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _connected = _impl->radio.isChipConnected();
    return _connected;
#else
    return false;
#endif
}

bool Rf24Driver::configureCommon(uint8_t channel, uint8_t payloadSize, bool autoAck, Rf24DataRate rate,
                                 Rf24PaLevel paLevel) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _channel = (channel > MAX_CHANNEL) ? MAX_CHANNEL : channel;
    _impl->radio.setChannel(_channel);
    _impl->radio.setPayloadSize((payloadSize == 0 || payloadSize > MAX_PAYLOAD) ? MAX_PAYLOAD : payloadSize);
    _impl->radio.setAutoAck(autoAck);

    rf24_datarate_e dr = RF24_2MBPS;
    if (rate == Rf24DataRate::RATE_1MBPS) {
        dr = RF24_1MBPS;
    } else if (rate == Rf24DataRate::RATE_250KBPS) {
        dr = RF24_250KBPS;
    }
    _impl->radio.setDataRate(dr);

    rf24_pa_dbm_e pa = RF24_PA_MAX;
    switch (paLevel) {
        case Rf24PaLevel::PA_MIN: pa = RF24_PA_MIN; break;
        case Rf24PaLevel::PA_LOW: pa = RF24_PA_LOW; break;
        case Rf24PaLevel::PA_HIGH: pa = RF24_PA_HIGH; break;
        case Rf24PaLevel::PA_MAX:
        default: pa = RF24_PA_MAX; break;
    }
    _impl->radio.setPALevel(pa);
    return true;
#else
    (void)channel;
    (void)payloadSize;
    (void)autoAck;
    (void)rate;
    (void)paLevel;
    return false;
#endif
}

bool Rf24Driver::setChannel(uint8_t channel) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _channel = (channel > MAX_CHANNEL) ? MAX_CHANNEL : channel;
    _impl->radio.setChannel(_channel);
    return true;
#else
    (void)channel;
    return false;
#endif
}

bool Rf24Driver::setDataRate(Rf24DataRate rate) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    rf24_datarate_e dr = RF24_2MBPS;
    if (rate == Rf24DataRate::RATE_1MBPS) {
        dr = RF24_1MBPS;
    } else if (rate == Rf24DataRate::RATE_250KBPS) {
        dr = RF24_250KBPS;
    }
    return _impl->radio.setDataRate(dr);
#else
    (void)rate;
    return false;
#endif
}

bool Rf24Driver::setPaLevel(Rf24PaLevel level) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    uint8_t pa = RF24_PA_MAX;
    switch (level) {
        case Rf24PaLevel::PA_MIN: pa = RF24_PA_MIN; break;
        case Rf24PaLevel::PA_LOW: pa = RF24_PA_LOW; break;
        case Rf24PaLevel::PA_HIGH: pa = RF24_PA_HIGH; break;
        case Rf24PaLevel::PA_MAX:
        default: pa = RF24_PA_MAX; break;
    }
    _impl->radio.setPALevel(pa);
    return true;
#else
    (void)level;
    return false;
#endif
}

bool Rf24Driver::setAutoAck(bool enable) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.setAutoAck(enable);
    return true;
#else
    (void)enable;
    return false;
#endif
}

bool Rf24Driver::setCrcLength(uint8_t bytes) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    if (bytes == 0) {
        _impl->radio.disableCRC();
    } else if (bytes == 1) {
        _impl->radio.setCRCLength(RF24_CRC_8);
    } else {
        _impl->radio.setCRCLength(RF24_CRC_16);
    }
    return true;
#else
    (void)bytes;
    return false;
#endif
}

bool Rf24Driver::setAddressWidth(uint8_t width) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    const uint8_t clamped = (width < 3) ? 3 : ((width > 5) ? 5 : width);
    _impl->radio.setAddressWidth(clamped);
    return true;
#else
    (void)width;
    return false;
#endif
}

bool Rf24Driver::setPayloadSize(uint8_t size) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    const uint8_t clamped = (size == 0 || size > MAX_PAYLOAD) ? MAX_PAYLOAD : size;
    _impl->radio.setPayloadSize(clamped);
    return true;
#else
    (void)size;
    return false;
#endif
}

bool Rf24Driver::openReadingPipe(uint8_t pipe, const uint8_t* addr, size_t addrLen) {
    if (addr == nullptr || addrLen == 0 || pipe > 5) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    uint8_t padded[5] = {};
    const size_t copyLen = (addrLen > 5) ? 5 : addrLen;
    memcpy(padded, addr, copyLen);
    _impl->radio.openReadingPipe(pipe, padded);
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::openWritingPipe(const uint8_t* addr, size_t addrLen) {
    if (addr == nullptr || addrLen == 0) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    uint8_t padded[5] = {};
    const size_t copyLen = (addrLen > 5) ? 5 : addrLen;
    memcpy(padded, addr, copyLen);
    _impl->radio.openWritingPipe(padded);
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::startListening() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.startListening();
    _listening = true;
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::stopListening() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.stopListening();
    _listening = false;
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::powerUp() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.powerUp();
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::powerDown() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.powerDown();
    _listening = false;
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::startConstCarrier(Rf24PaLevel paLevel, uint8_t channel) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    rf24_pa_dbm_e pa = RF24_PA_MAX;
    switch (paLevel) {
        case Rf24PaLevel::PA_MIN: pa = RF24_PA_MIN; break;
        case Rf24PaLevel::PA_LOW: pa = RF24_PA_LOW; break;
        case Rf24PaLevel::PA_HIGH: pa = RF24_PA_HIGH; break;
        case Rf24PaLevel::PA_MAX:
        default: pa = RF24_PA_MAX; break;
    }
    _channel = (channel > MAX_CHANNEL) ? MAX_CHANNEL : channel;
    _impl->radio.startConstCarrier(pa, _channel);
    return true;
#else
    (void)paLevel;
    (void)channel;
    return false;
#endif
}

bool Rf24Driver::stopConstCarrier() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.stopConstCarrier();
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::testCarrier() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->radio.testCarrier();
#else
    return false;
#endif
}

bool Rf24Driver::testRpd() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->radio.testRPD();
#else
    return false;
#endif
}

bool Rf24Driver::available(uint8_t* pipeOut) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    if (pipeOut != nullptr) {
        return _impl->radio.available(pipeOut);
    }
    return _impl->radio.available();
#else
    (void)pipeOut;
    return false;
#endif
}

bool Rf24Driver::readPayload(void* buf, uint8_t len) {
    if (buf == nullptr || len == 0 || len > MAX_PAYLOAD) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    _impl->radio.read(buf, len);
    return true;
#else
    return false;
#endif
}

bool Rf24Driver::writePayload(const void* buf, uint8_t len, bool multicast) {
    if (buf == nullptr || len == 0 || len > MAX_PAYLOAD) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI3_HSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->radio.write(buf, len, multicast);
#else
    (void)multicast;
    return false;
#endif
}
