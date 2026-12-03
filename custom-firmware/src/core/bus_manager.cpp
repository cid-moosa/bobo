#include "bus_manager.h"

#if !defined(UNIT_TEST)
#include <Arduino.h>
#include <driver/gpio.h>
#else
#include <chrono>
#include <condition_variable>
#include <mutex>
#endif

namespace {

constexpr size_t busIndex(BusId bus) {
    return static_cast<size_t>(bus);
}

#if defined(UNIT_TEST)
struct HostMutex {
    std::mutex mtx;
    std::condition_variable cv;
    bool taken = false;
};

SemaphoreHandle_t hostCreateMutex() {
    return new HostMutex();
}

void hostDeleteMutex(SemaphoreHandle_t handle) {
    delete static_cast<HostMutex*>(handle);
}

bool hostTakeMutex(SemaphoreHandle_t handle, uint32_t timeoutMs) {
    auto* hm = static_cast<HostMutex*>(handle);
    if (hm == nullptr) {
        return false;
    }
    std::unique_lock<std::mutex> lk(hm->mtx);
    if (!hm->taken) {
        hm->taken = true;
        return true;
    }
    if (timeoutMs == 0U) {
        return false;
    }
    const bool acquired = hm->cv.wait_for(
        lk, std::chrono::milliseconds(timeoutMs), [hm]() { return !hm->taken; });
    if (acquired) {
        hm->taken = true;
    }
    return acquired;
}

void hostGiveMutex(SemaphoreHandle_t handle) {
    auto* hm = static_cast<HostMutex*>(handle);
    if (hm == nullptr) {
        return;
    }
    {
        std::lock_guard<std::mutex> lk(hm->mtx);
        hm->taken = false;
    }
    hm->cv.notify_one();
}
#endif

}  // namespace

BusManager& BusManager::instance() {
    static BusManager inst;
    return inst;
}

BusManager::~BusManager() {
    deinit();
}

void BusManager::preDeselectSpiDevices(const PinConfig& pins) {
#if !defined(UNIT_TEST)
    const int8_t csPins[] = {
        pins.tftCs,
        pins.sdCs,
        pins.touchCs,
        pins.cc1101Cs,
        pins.nrf24Csn,
        pins.nfcSpiCs,
    };
    for (int8_t pin : csPins) {
        if (pin >= 0) {
            pinMode(static_cast<uint8_t>(pin), OUTPUT);
            digitalWrite(static_cast<uint8_t>(pin), HIGH);
        }
    }
    if (pins.nrf24Ce >= 0) {
        pinMode(static_cast<uint8_t>(pins.nrf24Ce), OUTPUT);
        digitalWrite(static_cast<uint8_t>(pins.nrf24Ce), LOW);
    }
#else
    (void)pins;
#endif
}

bool BusManager::init(const PinConfig& pins, uint32_t i2cFreqHz) {
    if (!PinGuardrails::validateConfig(pins).valid) {
        return false;
    }

    deinit();
    _pins = pins;
    _i2cFreqHz = i2cFreqHz;

    for (size_t i = 0; i < kBusCount; ++i) {
#if !defined(UNIT_TEST)
        _mutexes[i] = xSemaphoreCreateMutex();
#else
        _mutexes[i] = hostCreateMutex();
#endif
        if (_mutexes[i] == nullptr) {
            deinit();
            return false;
        }
    }

#if !defined(UNIT_TEST)
    if (pins.spi2Sck >= 0 && pins.spi2Mosi >= 0) {
        preDeselectSpiDevices(pins);
        SPI.end();
        preDeselectSpiDevices(pins);
        _status[busIndex(BusId::SPI2_FSPI)].initialized =
            SPI.begin(pins.spi2Sck, pins.spi2Miso, pins.spi2Mosi, -1);
    }

    if (pins.spi3Sck >= 0 && pins.spi3Mosi >= 0) {
        preDeselectSpiDevices(pins);
        _spi3.end();
        preDeselectSpiDevices(pins);
        _status[busIndex(BusId::SPI3_HSPI)].initialized =
            _spi3.begin(pins.spi3Sck, pins.spi3Miso, pins.spi3Mosi, -1);
    }

    if (pins.i2cSda >= 0 && pins.i2cScl >= 0) {
        Wire.end();
        pinMode(static_cast<uint8_t>(pins.i2cSda), INPUT_PULLUP);
        if (digitalRead(static_cast<uint8_t>(pins.i2cSda)) == LOW) {
            _status[busIndex(BusId::I2C0_WIRE)].initialized = recoverI2c0();
        } else {
            _status[busIndex(BusId::I2C0_WIRE)].initialized =
                Wire.begin(pins.i2cSda, pins.i2cScl, _i2cFreqHz);
        }
    }
#else
    _status[busIndex(BusId::SPI2_FSPI)].initialized =
        (pins.spi2Sck >= 0 && pins.spi2Mosi >= 0);
    _status[busIndex(BusId::SPI3_HSPI)].initialized =
        (pins.spi3Sck >= 0 && pins.spi3Mosi >= 0);
    _status[busIndex(BusId::I2C0_WIRE)].initialized =
        (pins.i2cSda >= 0 && pins.i2cScl >= 0);
#endif

    return true;
}

void BusManager::deinit() {
#if !defined(UNIT_TEST)
    preDeselectSpiDevices(_pins);
    if (_status[busIndex(BusId::SPI2_FSPI)].initialized) {
        SPI.end();
    }
    if (_status[busIndex(BusId::SPI3_HSPI)].initialized) {
        _spi3.end();
    }
    if (_status[busIndex(BusId::I2C0_WIRE)].initialized) {
        Wire.end();
    }
    for (size_t i = 0; i < kBusCount; ++i) {
        if (_mutexes[i] != nullptr) {
            vSemaphoreDelete(_mutexes[i]);
            _mutexes[i] = nullptr;
        }
        _status[i] = BusStatus{};
    }
#else
    for (size_t i = 0; i < kBusCount; ++i) {
        if (_mutexes[i] != nullptr) {
            hostDeleteMutex(_mutexes[i]);
            _mutexes[i] = nullptr;
        }
        _status[i] = BusStatus{};
    }
#endif
    _lastI2cPollMs = 0;
    _i2cStuckStartMs = 0;
    _i2cStuckActive = false;
}

bool BusManager::lock(BusId bus, uint32_t timeoutMs) {
    const size_t idx = busIndex(bus);
    if (idx >= kBusCount || _mutexes[idx] == nullptr) {
        return false;
    }

#if !defined(UNIT_TEST)
    const TickType_t ticks =
        (timeoutMs == portMAX_DELAY) ? portMAX_DELAY : pdMS_TO_TICKS(timeoutMs);
    if (xSemaphoreTake(_mutexes[idx], ticks) == pdTRUE) {
        _status[idx].activeLock = true;
        return true;
    }
#else
    if (hostTakeMutex(_mutexes[idx], timeoutMs)) {
        _status[idx].activeLock = true;
        return true;
    }
#endif
    ++_status[idx].lockTimeoutCount;
    return false;
}

void BusManager::unlock(BusId bus) {
    const size_t idx = busIndex(bus);
    if (idx >= kBusCount || _mutexes[idx] == nullptr) {
        return;
    }

    _status[idx].activeLock = false;
#if !defined(UNIT_TEST)
    xSemaphoreGive(_mutexes[idx]);
#else
    hostGiveMutex(_mutexes[idx]);
#endif
}

bool BusManager::recoverI2c0() {
    if (_pins.i2cSda < 0 || _pins.i2cScl < 0) {
        return false;
    }

    const size_t idx = busIndex(BusId::I2C0_WIRE);
#if !defined(UNIT_TEST)
    const bool lockedHere = lock(BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lockedHere) {
        return false;
    }

    Wire.end();
    const uint8_t sdaPin = static_cast<uint8_t>(_pins.i2cSda);
    const uint8_t sclPin = static_cast<uint8_t>(_pins.i2cScl);

    pinMode(sdaPin, INPUT_PULLUP);
    pinMode(sclPin, OUTPUT_OPEN_DRAIN);
    digitalWrite(sclPin, HIGH);
    delayMicroseconds(5);

    for (int pulse = 0; pulse < 9; ++pulse) {
        digitalWrite(sclPin, LOW);
        delayMicroseconds(5);
        digitalWrite(sclPin, HIGH);
        delayMicroseconds(5);
        if (digitalRead(sdaPin) == HIGH) {
            break;
        }
    }

    pinMode(sdaPin, OUTPUT_OPEN_DRAIN);
    digitalWrite(sdaPin, LOW);
    delayMicroseconds(5);
    digitalWrite(sclPin, HIGH);
    delayMicroseconds(5);
    digitalWrite(sdaPin, HIGH);
    delayMicroseconds(5);

    const bool ok = Wire.begin(_pins.i2cSda, _pins.i2cScl, _i2cFreqHz);
    _status[idx].initialized = ok;
    ++_status[idx].recoveryCount;
    unlock(BusId::I2C0_WIRE);
    return ok;
#else
    ++_status[idx].recoveryCount;
    return _status[idx].initialized;
#endif
}

bool BusManager::pollI2c0Recovery(uint32_t nowMs) {
    if (static_cast<uint32_t>(nowMs - _lastI2cPollMs) < SentinelConfig::I2C_POLL_INTERVAL_MS) {
        return false;
    }
    _lastI2cPollMs = nowMs;

    const size_t idx = busIndex(BusId::I2C0_WIRE);
    if (!_status[idx].initialized || _pins.i2cSda < 0 || _pins.i2cScl < 0) {
        _i2cStuckActive = false;
        return false;
    }

#if !defined(UNIT_TEST)
    if (_status[idx].activeLock) {
        return false;
    }
    const bool sdaLow = (gpio_get_level(static_cast<gpio_num_t>(_pins.i2cSda)) == 0);
#else
    const bool sdaLow = false;
#endif

    if (!sdaLow) {
        _i2cStuckActive = false;
        return false;
    }

    if (!_i2cStuckActive) {
        _i2cStuckActive = true;
        _i2cStuckStartMs = nowMs;
        return false;
    }

    if (static_cast<uint32_t>(nowMs - _i2cStuckStartMs) >= SentinelConfig::I2C_STUCK_THRESHOLD_MS) {
        _i2cStuckActive = false;
        return recoverI2c0();
    }
    return false;
}

bool BusManager::isInitialized(BusId bus) const {
    const size_t idx = busIndex(bus);
    return (idx < kBusCount) ? _status[idx].initialized : false;
}

BusStatus BusManager::busStatus(BusId bus) const {
    const size_t idx = busIndex(bus);
    return (idx < kBusCount) ? _status[idx] : BusStatus{};
}

const PinConfig& BusManager::activePins() const {
    return _pins;
}

uint32_t BusManager::i2cFreqHz() const {
    return _i2cFreqHz;
}

#if !defined(UNIT_TEST)
SPIClass* BusManager::spi2() { return &SPI; }
SPIClass* BusManager::spi3() { return &_spi3; }
TwoWire* BusManager::i2c0() { return &Wire; }
#endif

BusLock::BusLock(BusManager& mgr, BusId bus, uint32_t timeoutMs)
    : _mgr(mgr), _bus(bus), _locked(mgr.lock(bus, timeoutMs)) {}

BusLock::~BusLock() {
    if (_locked) {
        _mgr.unlock(_bus);
    }
}

bool BusLock::locked() const {
    return _locked;
}

BusLock::operator bool() const {
    return _locked;
}
