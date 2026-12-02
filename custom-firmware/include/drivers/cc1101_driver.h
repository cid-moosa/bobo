#pragma once

#include <stddef.h>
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

class Cc1101Driver {
  public:
    using Status = DriverStatus;

    static constexpr size_t MAX_PACKET_LEN = 64;

    Cc1101Driver();
    ~Cc1101Driver();

    Cc1101Driver(const Cc1101Driver&) = delete;
    Cc1101Driver& operator=(const Cc1101Driver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    bool init(BusManager& bus, const PinConfig& pins);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _connected; }
    int16_t chipVersion() const { return _chipVersion; }
    int16_t lastRadioLibStatus() const { return _lastStatus; }
    uint32_t frequencyHz() const { return _frequencyHz; }
    int8_t gdo0Pin() const { return _gdo0Pin; }
    int8_t gdo2Pin() const { return _gdo2Pin; }

    bool setFrequencyHz(uint32_t freqHz);
    bool setFrequencyMhz(float freqMhz);
    bool setBitRateBps(uint32_t bitRateBps);
    bool setRxBandwidthHz(uint32_t bwHz);
    bool setFrequencyDeviationHz(uint32_t devHz);
    bool setOutputPowerDbm(int8_t dBm);
    bool setOokMode(bool enableOok);

    bool startReceive();
    size_t availablePacketLength();
    bool readPacket(uint8_t* outBuf, size_t maxLen, size_t* outLen, float* outRssiDbm = nullptr,
                    uint8_t* outLqi = nullptr);
    bool transmitPacket(const uint8_t* data, size_t len);

    bool startDirectTx();
    bool standby();
    bool sleep();

    float getRssiDbm();

  private:
    BusManager* _bus = nullptr;
    int8_t _csPin = -1;
    int8_t _gdo0Pin = -1;
    int8_t _gdo2Pin = -1;
    uint32_t _frequencyHz = 433920000UL;
    int16_t _chipVersion = -1;
    int16_t _lastStatus = 0;
    bool _initialized = false;
    bool _connected = false;
    bool _ookEnabled = false;

    struct Impl;
    Impl* _impl = nullptr;
};
