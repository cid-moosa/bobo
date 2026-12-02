#pragma once

#include <cstdint>

#include "config.h"
#include "pin_guardrails.h"

#if !defined(UNIT_TEST)
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <SPI.h>
#include <Wire.h>
#else
using SemaphoreHandle_t = void*;
#endif

enum class BusId : uint8_t {
    SPI2_FSPI = 0,
    SPI3_HSPI = 1,
    I2C0_WIRE = 2
};

struct BusStatus {
    bool initialized = false;
    uint32_t recoveryCount = 0;
    uint32_t lockTimeoutCount = 0;
    bool activeLock = false;
};

class BusManager {
  public:
    static BusManager& instance();

    BusManager() = default;
    ~BusManager();

    BusManager(const BusManager&) = delete;
    BusManager& operator=(const BusManager&) = delete;

    bool init(const PinConfig& pins,
              uint32_t i2cFreqHz = SentinelConfig::I2C0_DEFAULT_FREQ_HZ);
    void deinit();

    bool lock(BusId bus, uint32_t timeoutMs = SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    void unlock(BusId bus);

    bool recoverI2c0();
    bool pollI2c0Recovery(uint32_t nowMs);

    bool isInitialized(BusId bus) const;
    BusStatus busStatus(BusId bus) const;
    const PinConfig& activePins() const;
    uint32_t i2cFreqHz() const;
    static void preDeselectSpiDevices(const PinConfig& pins);

#if !defined(UNIT_TEST)
    SPIClass* spi2();
    SPIClass* spi3();
    TwoWire* i2c0();
#endif

  private:
    static constexpr size_t kBusCount = 3;

    SemaphoreHandle_t _mutexes[kBusCount] = {nullptr, nullptr, nullptr};
    BusStatus _status[kBusCount] = {};
    PinConfig _pins = PinConfig::defaults();
    uint32_t _i2cFreqHz = SentinelConfig::I2C0_DEFAULT_FREQ_HZ;
    uint32_t _lastI2cPollMs = 0;
    uint32_t _i2cStuckStartMs = 0;
    bool _i2cStuckActive = false;

#if !defined(UNIT_TEST)
    SPIClass _spi3{HSPI};
#endif
};

class BusLock {
  public:
    BusLock(BusManager& mgr, BusId bus,
            uint32_t timeoutMs = SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    ~BusLock();

    BusLock(const BusLock&) = delete;
    BusLock& operator=(const BusLock&) = delete;

    bool locked() const;
    explicit operator bool() const;

  private:
    BusManager& _mgr;
    BusId _bus;
    bool _locked;
};
