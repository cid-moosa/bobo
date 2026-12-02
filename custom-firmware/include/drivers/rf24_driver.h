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

enum class Rf24DataRate : uint8_t {
    RATE_1MBPS = 0,
    RATE_2MBPS = 1,
    RATE_250KBPS = 2
};

enum class Rf24PaLevel : uint8_t {
    PA_MIN = 0,
    PA_LOW = 1,
    PA_HIGH = 2,
    PA_MAX = 3
};

class Rf24Driver {
  public:
    using Status = DriverStatus;

    static constexpr uint8_t MAX_CHANNEL = 125;
    static constexpr uint8_t MAX_PAYLOAD = 32;

    Rf24Driver();
    ~Rf24Driver();

    Rf24Driver(const Rf24Driver&) = delete;
    Rf24Driver& operator=(const Rf24Driver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    bool init(BusManager& bus, const PinConfig& pins);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _connected; }
    bool probeConnection();

    bool configureCommon(uint8_t channel, uint8_t payloadSize = 32, bool autoAck = false,
                         Rf24DataRate rate = Rf24DataRate::RATE_2MBPS,
                         Rf24PaLevel paLevel = Rf24PaLevel::PA_MAX);
    bool setChannel(uint8_t channel);
    uint8_t channel() const { return _channel; }
    bool setDataRate(Rf24DataRate rate);
    bool setPaLevel(Rf24PaLevel level);
    bool setAutoAck(bool enable);
    bool setCrcLength(uint8_t bytes);
    bool setAddressWidth(uint8_t width);
    bool setPayloadSize(uint8_t size);

    bool openReadingPipe(uint8_t pipe, const uint8_t* addr, size_t addrLen);
    bool openWritingPipe(const uint8_t* addr, size_t addrLen);

    bool startListening();
    bool stopListening();
    bool powerUp();
    bool powerDown();

    bool startConstCarrier(Rf24PaLevel paLevel, uint8_t channel);
    bool stopConstCarrier();

    bool testCarrier();
    bool testRpd();

    bool available(uint8_t* pipeOut = nullptr);
    bool readPayload(void* buf, uint8_t len);
    bool writePayload(const void* buf, uint8_t len, bool multicast = false);

  private:
    BusManager* _bus = nullptr;
    int8_t _cePin = -1;
    int8_t _csnPin = -1;
    uint8_t _channel = 76;
    bool _initialized = false;
    bool _connected = false;
    bool _listening = false;

    struct Impl;
    Impl* _impl = nullptr;
};
