#pragma once

#include <cstdint>

#include "config.h"

enum class WebUiTriggerSource : uint8_t {
    FROM_DISPLAY_MENU = 0,
    FROM_SERIAL_CLI,
    FROM_SYSTEM
};

class WebUiLifecycle {
  public:
    WebUiLifecycle() = default;

    void init(bool displayConnected,
              uint32_t idleTimeoutMs = SentinelConfig::WEBUI_IDLE_OFF_MS);

    bool requestEnable(WebUiTriggerSource source);
    void requestDisable();

    void onClientCountChanged(uint32_t activeClients);
    void tick(uint32_t nowMs);

    bool isActive() const;
    bool isDisplayConnected() const;
    uint32_t activeClients() const;
    uint32_t idleTimeoutMs() const;
    void setIdleTimeoutMs(uint32_t timeoutMs);

  private:
    bool _displayConnected = false;
    bool _active = false;
    bool _hasTick = false;
    bool _zeroClientsTimerArmed = false;
    uint32_t _activeClients = 0;
    uint32_t _lastNowMs = 0;
    uint32_t _zeroClientsSinceMs = 0;
    uint32_t _idleTimeoutMs = SentinelConfig::WEBUI_IDLE_OFF_MS;
};
