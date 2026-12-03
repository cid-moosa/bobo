#include "drivers/input_driver.h"

#include <stdio.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <Button2.h>
#include <ESP32Encoder.h>

namespace {
constexpr uint16_t kBtnDebounceMs = 25;
constexpr uint16_t kBtnLongPressMs = 650;
constexpr uint16_t kBtnDoubleClickMs = 240;
constexpr uint16_t kEncPcntFilterTicks = 1023;  // Max ESP32-S3 PCNT glitch filter (~12.7 us)
constexpr uint32_t DIR_REPEAT_INITIAL_MS = 450;
constexpr uint32_t DIR_REPEAT_INTERVAL_MS = 130;

int64_t floorDiv64(int64_t value, int32_t divisor) {
    if (divisor <= 0) {
        return value;
    }
    if (value >= 0) {
        return value / divisor;
    }
    return -((-value + divisor - 1) / divisor);
}
}  // namespace
#endif

const char* navEventName(NavEvent ev) {
    switch (ev) {
        case NavEvent::UP: return "UP";
        case NavEvent::DOWN: return "DOWN";
        case NavEvent::SELECT: return "SELECT";
        case NavEvent::BACK: return "BACK";
        case NavEvent::LONG_SELECT: return "LONG_SELECT";
        case NavEvent::NONE:
        default: return "NONE";
    }
}

struct InputDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    Button2 btnSel;
    Button2 btnUp;
    Button2 btnDown;
    ESP32Encoder encoder;
#else
    uint8_t unused = 0;
#endif
};

InputDriver::InputDriver() = default;

InputDriver::~InputDriver() {
    delete _impl;
    _impl = nullptr;
}

bool InputDriver::init() {
    return init(BusManager::instance().activePins());
}

bool InputDriver::init(const PinConfig& pins) {
    _pins = pins;
    clearEvents();

    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    _selAttached = false;
    _upAttached = false;
    _downAttached = false;
    _encAttached = false;

    if (PinGuardrails::isValidEsp32S3Gpio(pins.btnSel)) {
        _impl->btnSel.begin(static_cast<uint8_t>(pins.btnSel), INPUT_PULLUP, true);
        _impl->btnSel.setDebounceTime(kBtnDebounceMs);
        _impl->btnSel.setLongClickTime(kBtnLongPressMs);
        _impl->btnSel.setDoubleClickTime(kBtnDoubleClickMs);
        _impl->btnSel.setClickHandler([this](Button2&) { pushEvent(NavEvent::SELECT); });
        _impl->btnSel.setDoubleClickHandler([this](Button2&) { pushEvent(NavEvent::BACK); });
        _impl->btnSel.setLongClickDetectedHandler([this](Button2&) { pushEvent(NavEvent::LONG_SELECT); });
        _selAttached = true;
    }

    if (PinGuardrails::isValidEsp32S3Gpio(pins.btnUp)) {
        _impl->btnUp.begin(static_cast<uint8_t>(pins.btnUp), INPUT_PULLUP, true);
        _impl->btnUp.setDebounceTime(kBtnDebounceMs);
        _impl->btnUp.setClickHandler([this](Button2&) { pushEvent(NavEvent::UP); });
        _upAttached = true;
    }

    if (PinGuardrails::isValidEsp32S3Gpio(pins.btnDown)) {
        _impl->btnDown.begin(static_cast<uint8_t>(pins.btnDown), INPUT_PULLUP, true);
        _impl->btnDown.setDebounceTime(kBtnDebounceMs);
        _impl->btnDown.setClickHandler([this](Button2&) { pushEvent(NavEvent::DOWN); });
        _downAttached = true;
    }

    if (PinGuardrails::isValidEsp32S3Gpio(pins.encA) && PinGuardrails::isValidEsp32S3Gpio(pins.encB)) {
        ESP32Encoder::useInternalWeakPullResistors = puType::up;
        _impl->encoder.attachHalfQuad(pins.encA, pins.encB);
        _impl->encoder.setFilter(kEncPcntFilterTicks);
        _impl->encoder.clearCount();
        _lastEncDetent = 0;
        _encAttached = true;
    }

    _initialized = true;
    return isConnected();
#else
    _initialized = true;
    (void)_lastEncDetent;
    (void)_upHoldStartMs;
    (void)_upLastRepeatMs;
    (void)_downHoldStartMs;
    (void)_downLastRepeatMs;
    return false;
#endif
}

void InputDriver::pushEvent(NavEvent ev) {
    if (ev == NavEvent::NONE) {
        return;
    }
    if (_count == EVENT_QUEUE_SIZE) {
        _head = (_head + 1) % EVENT_QUEUE_SIZE;
        --_count;
    }
    _queue[_tail] = ev;
    _tail = (_tail + 1) % EVENT_QUEUE_SIZE;
    ++_count;
}

NavEvent InputDriver::pollEvent() {
    if (_count == 0) {
        return NavEvent::NONE;
    }
    const NavEvent ev = _queue[_head];
    _head = (_head + 1) % EVENT_QUEUE_SIZE;
    --_count;
    return ev;
}

void InputDriver::clearEvents() {
    _head = 0;
    _tail = 0;
    _count = 0;
}

void InputDriver::setCountsPerDetent(int32_t countsPerDetent) {
    _countsPerDetent = (countsPerDetent > 0) ? countsPerDetent : 1;
}

bool InputDriver::isSelectPressed() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return _selAttached && _impl != nullptr && _impl->btnSel.isPressed();
#else
    return false;
#endif
}

int64_t InputDriver::encoderCount() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_encAttached && _impl != nullptr) {
        return _impl->encoder.getCount();
    }
#endif
    return 0;
}

void InputDriver::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_initialized || _impl == nullptr) {
        return;
    }

    const uint32_t now = millis();

    if (_selAttached) {
        _impl->btnSel.loop();
    }

    if (_upAttached) {
        _impl->btnUp.loop();
        if (_impl->btnUp.isPressed()) {
            if (_upHoldStartMs == 0) {
                _upHoldStartMs = now;
                _upLastRepeatMs = now;
            } else if ((now - _upHoldStartMs) >= DIR_REPEAT_INITIAL_MS &&
                       (now - _upLastRepeatMs) >= DIR_REPEAT_INTERVAL_MS) {
                _upLastRepeatMs = now;
                pushEvent(NavEvent::UP);
            }
        } else {
            _upHoldStartMs = 0;
        }
    }

    if (_downAttached) {
        _impl->btnDown.loop();
        if (_impl->btnDown.isPressed()) {
            if (_downHoldStartMs == 0) {
                _downHoldStartMs = now;
                _downLastRepeatMs = now;
            } else if ((now - _downHoldStartMs) >= DIR_REPEAT_INITIAL_MS &&
                       (now - _downLastRepeatMs) >= DIR_REPEAT_INTERVAL_MS) {
                _downLastRepeatMs = now;
                pushEvent(NavEvent::DOWN);
            }
        } else {
            _downHoldStartMs = 0;
        }
    }

    if (_encAttached) {
        const int64_t detent = floorDiv64(_impl->encoder.getCount(), _countsPerDetent);
        const int64_t delta = detent - _lastEncDetent;
        if (delta > 0) {
            for (int64_t i = 0; i < delta && i < 8; ++i) {
                pushEvent(NavEvent::DOWN);
            }
            _lastEncDetent = detent;
        } else if (delta < 0) {
            for (int64_t i = 0; i < (-delta) && i < 8; ++i) {
                pushEvent(NavEvent::UP);
            }
            _lastEncDetent = detent;
        }
    }
#endif
}

DriverStatus InputDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = isConnected();
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (!st.connected) {
        snprintf(st.summary, sizeof(st.summary), "no input pins configured");
    } else {
        snprintf(st.summary, sizeof(st.summary), "SEL:%s UP/DN:%s ENC:%s",
                 _selAttached ? "OK" : "-",
                 (_upAttached || _downAttached) ? "OK" : "-",
                 _encAttached ? "OK" : "-");
    }
    return st;
}
