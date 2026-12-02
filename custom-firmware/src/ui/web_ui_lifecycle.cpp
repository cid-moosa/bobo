#include "ui/web_ui_lifecycle.h"

void WebUiLifecycle::init(bool displayConnected, uint32_t idleTimeoutMs) {
    _displayConnected = displayConnected;
    _idleTimeoutMs = idleTimeoutMs;
    _active = false;
    _hasTick = false;
    _zeroClientsTimerArmed = false;
    _activeClients = 0;
    _lastNowMs = 0;
    _zeroClientsSinceMs = 0;
}

bool WebUiLifecycle::requestEnable(WebUiTriggerSource source) {
    if (_displayConnected) {
        if (source != WebUiTriggerSource::FROM_DISPLAY_MENU) {
            return false;
        }
    } else {
        if (source != WebUiTriggerSource::FROM_SERIAL_CLI) {
            return false;
        }
    }

    _active = true;
    if (_activeClients == 0U) {
        _zeroClientsSinceMs = _lastNowMs;
        _zeroClientsTimerArmed = true;
    } else {
        _zeroClientsTimerArmed = false;
    }
    return true;
}

void WebUiLifecycle::requestDisable() {
    _active = false;
    _zeroClientsTimerArmed = false;
}

void WebUiLifecycle::onClientCountChanged(uint32_t activeClients) {
    _activeClients = activeClients;
    if (!_active) {
        _zeroClientsTimerArmed = false;
        return;
    }

    if (_activeClients > 0U) {
        _zeroClientsTimerArmed = false;
    } else if (!_zeroClientsTimerArmed) {
        _zeroClientsSinceMs = _lastNowMs;
        _zeroClientsTimerArmed = true;
    }
}

void WebUiLifecycle::tick(uint32_t nowMs) {
    const bool firstTick = !_hasTick;
    _hasTick = true;
    _lastNowMs = nowMs;

    if (!_active) {
        _zeroClientsTimerArmed = false;
        return;
    }

    if (_activeClients > 0U) {
        _zeroClientsTimerArmed = false;
        return;
    }

    if (firstTick || !_zeroClientsTimerArmed) {
        _zeroClientsSinceMs = nowMs;
        _zeroClientsTimerArmed = true;
        return;
    }

    const uint32_t elapsed = static_cast<uint32_t>(nowMs - _zeroClientsSinceMs);
    if (elapsed >= _idleTimeoutMs) {
        _active = false;
        _zeroClientsTimerArmed = false;
    }
}

bool WebUiLifecycle::isActive() const {
    return _active;
}

bool WebUiLifecycle::isDisplayConnected() const {
    return _displayConnected;
}

uint32_t WebUiLifecycle::activeClients() const {
    return _activeClients;
}

uint32_t WebUiLifecycle::idleTimeoutMs() const {
    return _idleTimeoutMs;
}

void WebUiLifecycle::setIdleTimeoutMs(uint32_t timeoutMs) {
    _idleTimeoutMs = timeoutMs;
}
