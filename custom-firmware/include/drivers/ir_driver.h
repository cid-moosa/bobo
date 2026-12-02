#pragma once

#include <stddef.h>
#include <stdint.h>
#include <vector>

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

struct IrSignal {
    char name[48] = {};
    char protocolName[24] = {};
    int16_t protocolId = -1;
    uint64_t value = 0;
    uint32_t address = 0;
    uint32_t command = 0;
    uint16_t bits = 0;
    uint32_t frequencyHz = 38000;
    bool isRaw = false;
    bool repeat = false;
    std::vector<uint16_t> rawUs;
};

class FlipperIrStreamParser {
  public:
    static constexpr size_t MAX_RAW_TIMINGS = 512;

    void reset();
    bool feedLine(const char* line, IrSignal& outCompleted);
    bool flush(IrSignal& outCompleted);

  private:
    static bool parseHexBytes(const char* valueStr, uint8_t outBytes[4], size_t* outCount);
    void clearCurrent();

    IrSignal _current = {};
    bool _inSignal = false;
    bool _hasType = false;
};

class IrDriver {
  public:
    using Status = DriverStatus;

    static constexpr size_t RX_QUEUE_SIZE = 8;

    IrDriver();
    ~IrDriver();

    IrDriver(const IrDriver&) = delete;
    IrDriver& operator=(const IrDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _rxEnabled || _txEnabled; }
    bool hasRx() const { return _rxEnabled; }
    bool hasTx() const { return _txEnabled; }

    bool hasReceivedSignal() const { return _rxCount > 0; }
    bool popReceivedSignal(IrSignal& outSignal);
    void clearReceivedSignals();

    bool transmitSignal(const IrSignal& signal, uint16_t repeats = 0);
    bool transmitRaw(const uint16_t* timingsUs, size_t count, uint32_t freqHz = 38000);
    bool transmitProtocol(const char* protocolName, uint32_t address, uint32_t command, uint16_t repeats = 0);

    static bool encodeFlipperSignal(const char* protocolName, uint32_t addressLe, uint32_t commandLe,
                                    int16_t* outProtoId, uint64_t* outCode, uint16_t* outBits);

  private:
    void pushRxSignal(const IrSignal& sig);

    int8_t _rxPin = -1;
    int8_t _txPin = -1;
    bool _initialized = false;
    bool _rxEnabled = false;
    bool _txEnabled = false;
    uint32_t _rxTotalCount = 0;

    IrSignal _rxQueue[RX_QUEUE_SIZE] = {};
    size_t _rxHead = 0;
    size_t _rxTail = 0;
    size_t _rxCount = 0;

    struct Impl;
    Impl* _impl = nullptr;
};
