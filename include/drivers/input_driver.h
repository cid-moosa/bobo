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

enum class NavEvent : uint8_t {
    NONE = 0,
    UP,
    DOWN,
    SELECT,
    BACK,
    LONG_SELECT
};

const char* navEventName(NavEvent ev);

class InputDriver {
  public:
    using Status = DriverStatus;

    static constexpr size_t EVENT_QUEUE_SIZE = 16;

    InputDriver();
    ~InputDriver();

    InputDriver(const InputDriver&) = delete;
    InputDriver& operator=(const InputDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _selAttached || _upAttached || _downAttached || _encAttached; }
    bool hasEncoder() const { return _encAttached; }
    bool hasDirectionButtons() const { return _upAttached || _downAttached; }

    NavEvent pollEvent();
    void clearEvents();
    bool isSelectPressed() const;
    int64_t encoderCount() const;
    void setCountsPerDetent(int32_t countsPerDetent);

  private:
    void pushEvent(NavEvent ev);

    PinConfig _pins = {};
    bool _initialized = false;
    bool _selAttached = false;
    bool _upAttached = false;
    bool _downAttached = false;
    bool _encAttached = false;
    int32_t _countsPerDetent = 2;
    int64_t _lastEncDetent = 0;

    NavEvent _queue[EVENT_QUEUE_SIZE] = {};
    size_t _head = 0;
    size_t _tail = 0;
    size_t _count = 0;

    uint32_t _upHoldStartMs = 0;
    uint32_t _upLastRepeatMs = 0;
    uint32_t _downHoldStartMs = 0;
    uint32_t _downLastRepeatMs = 0;

    struct Impl;
    Impl* _impl = nullptr;
};
