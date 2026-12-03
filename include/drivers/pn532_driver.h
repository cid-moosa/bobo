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

enum class Pn532Transport : uint8_t {
    AUTO = 0,
    I2C,
    SPI2,
    SPI3
};

struct Pn532FirmwareInfo {
    uint8_t ic = 0;
    uint8_t version = 0;
    uint8_t revision = 0;
    uint8_t support = 0;
};

struct NfcTagInfo {
    uint8_t uid[10] = {};
    uint8_t uidLen = 0;
    uint16_t atqa = 0;
    uint8_t sak = 0;
    char typeName[24] = {};
    bool valid = false;
};

struct NfcNdefData {
    bool valid = false;
    char recordType[16] = {};
    char text[128] = {};
    uint16_t rawLen = 0;
    uint8_t raw[128] = {};
};

class Pn532Driver {
  public:
    using Status = DriverStatus;

    static constexpr uint8_t I2C_ADDRESS = 0x24;

    Pn532Driver() = default;
    ~Pn532Driver() = default;

    Pn532Driver(const Pn532Driver&) = delete;
    Pn532Driver& operator=(const Pn532Driver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    bool init(BusManager& bus, const PinConfig& pins, Pn532Transport preferred = Pn532Transport::AUTO);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _connected; }
    Pn532Transport activeTransport() const { return _activeTransport; }
    Pn532FirmwareInfo firmwareInfo() const { return _fwInfo; }

    bool getFirmwareVersion(Pn532FirmwareInfo& outInfo);
    bool samConfig();
    bool readPassiveTarget(NfcTagInfo& outTag, uint16_t timeoutMs = 60);
    bool readUltralightPage(uint8_t page, uint8_t outData[4]);
    bool readNdefMessage(NfcNdefData& outNdef);

    void setPollingEnabled(bool enable, uint32_t intervalMs = 300);
    bool hasCachedTag() const { return _hasCachedTag; }
    NfcTagInfo lastTag() const { return _cachedTag; }

  private:
    bool initI2c();
    bool initSpi(BusId spiBus);
    bool transceiveCommand(const uint8_t* cmd, size_t cmdLen, uint8_t* resp, size_t maxResp, size_t* outRespLen,
                           uint16_t timeoutMs);
    bool sendCommandI2c(const uint8_t* cmd, size_t cmdLen, uint16_t timeoutMs);
    bool readResponseI2c(uint8_t expectedCmd, uint8_t* resp, size_t maxResp, size_t* outRespLen, uint16_t timeoutMs);
    bool sendCommandSpi(BusId spiBus, const uint8_t* cmd, size_t cmdLen, uint16_t timeoutMs);
    bool readResponseSpi(BusId spiBus, uint8_t expectedCmd, uint8_t* resp, size_t maxResp, size_t* outRespLen,
                         uint16_t timeoutMs);

    static uint8_t reverseBits(uint8_t b);
    static void classifyTag(NfcTagInfo& tag);

    BusManager* _bus = nullptr;
    PinConfig _pins = {};
    Pn532Transport _activeTransport = Pn532Transport::AUTO;
    Pn532FirmwareInfo _fwInfo = {};
    bool _initialized = false;
    bool _connected = false;
    bool _pollingEnabled = false;
    uint32_t _pollIntervalMs = 300;
    uint32_t _lastPollMs = 0;
    bool _hasCachedTag = false;
    NfcTagInfo _cachedTag = {};
};
