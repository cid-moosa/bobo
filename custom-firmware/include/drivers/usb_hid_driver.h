#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>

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

enum class DuckyRunState : uint8_t {
    IDLE = 0,
    RUNNING,
    DONE,
    ABORTED
};

class UsbHidDriver {
  public:
    using Status = DriverStatus;

    UsbHidDriver();
    ~UsbHidDriver();

    UsbHidDriver(const UsbHidDriver&) = delete;
    UsbHidDriver& operator=(const UsbHidDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins, bool startUsbImmediately = false);
    void update();
    DriverStatus status() const;

    bool isConnected() const { return _usbStarted; }
    bool isHidSupported() const { return _supported; }
    bool startUsb();

    bool startScript(const char* scriptText);
    void abortScript();
    DuckyRunState runState() const { return _runState; }
    bool isRunning() const { return _runState == DuckyRunState::RUNNING; }
    uint32_t currentLine() const { return _lineNumber; }

    bool sendText(const char* text);
    bool pressKeyCode(uint8_t key);
    void releaseAll();

  private:
    enum class ExecPhase : uint8_t {
        NEXT_LINE = 0,
        TYPING_STRING,
        WAIT_DELAY
    };

    bool executeLine(const char* line);
    bool executeKeySequence(const char* line);
    static uint8_t resolveNamedKey(const char* token);

    bool _initialized = false;
    bool _supported = false;
    bool _usbStarted = false;

    DuckyRunState _runState = DuckyRunState::IDLE;
    ExecPhase _phase = ExecPhase::NEXT_LINE;
    std::string _script;
    size_t _cursor = 0;
    std::string _prevExecLine;
    uint32_t _repeatRemaining = 0;
    std::string _typingBuffer;
    size_t _typingPos = 0;
    bool _typingAppendEnter = false;
    uint32_t _defaultDelayMs = 20;
    uint32_t _waitStartMs = 0;
    uint32_t _waitDurationMs = 0;
    uint32_t _lineNumber = 0;

    struct Impl;
    Impl* _impl = nullptr;
};
