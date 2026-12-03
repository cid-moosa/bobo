#include "drivers/led_driver.h"

#include <stdio.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <FastLED.h>

namespace {
constexpr uint32_t LED_FRAME_INTERVAL_MS = 20;
constexpr uint8_t LED_MIN_BREATHE_FLOOR = 16;
}  // namespace
#endif

struct LedDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    CRGB leds[1] = {CRGB::Black};
    fl::ChannelPtr channel;
#else
    uint8_t unused = 0;
#endif
};

LedDriver::LedDriver() = default;

LedDriver::~LedDriver() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr && _impl->channel != nullptr) {
        _impl->leds[0] = CRGB::Black;
        FastLED.show();
        FastLED.remove(_impl->channel);
        _impl->channel = nullptr;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

bool LedDriver::init() {
    return init(BusManager::instance().activePins());
}

bool LedDriver::init(const PinConfig& pins) {
    _pin = pins.rgbLed;
    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!PinGuardrails::isValidEsp32S3Gpio(_pin)) {
        _initialized = true;
        _connected = false;
        return false;
    }

    if (_impl->channel != nullptr) {
        FastLED.remove(_impl->channel);
        _impl->channel = nullptr;
    }

    auto timing = fl::makeTimingConfig<fl::TIMING_WS2812_800KHZ>();
    fl::ChannelOptions opts;
    opts.mBus = fl::Bus::RMT;
    fl::ChannelConfig cfg(_pin, timing, fl::span<CRGB>(_impl->leds, 1), GRB, opts);
    _impl->channel = FastLED.add<fl::Bus::RMT>(cfg);
    if (_impl->channel == nullptr) {
        _initialized = true;
        _connected = false;
        return false;
    }

    FastLED.setBrightness(_brightness);
    _impl->leds[0] = CRGB::Black;
    FastLED.show();

    _initialized = true;
    _connected = true;
    _modeStartMs = millis();
    _lastRenderMs = _modeStartMs;
    _dirty = false;
    return true;
#else
    _initialized = true;
    _connected = false;
    (void)_pin;
    (void)_modeStartMs;
    (void)_lastRenderMs;
    return false;
#endif
}

void LedDriver::setMode(LedMode mode, uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs) {
    _mode = mode;
    _r = r;
    _g = g;
    _b = b;
    _periodMs = (periodMs < 100) ? 100 : periodMs;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _modeStartMs = millis();
#endif
    _dirty = true;
}

void LedDriver::setSolid(uint8_t r, uint8_t g, uint8_t b) {
    setMode(LedMode::SOLID, r, g, b, 1000);
}

void LedDriver::setPulse(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs) {
    setMode(LedMode::PULSE, r, g, b, periodMs);
}

void LedDriver::setBreathe(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs) {
    setMode(LedMode::BREATHE, r, g, b, periodMs);
}

void LedDriver::setBlink(uint8_t r, uint8_t g, uint8_t b, uint16_t periodMs) {
    setMode(LedMode::BLINK, r, g, b, periodMs);
}

void LedDriver::setRainbow(uint16_t periodMs) {
    setMode(LedMode::RAINBOW, 0, 0, 0, periodMs);
}

void LedDriver::off() {
    setMode(LedMode::OFF, 0, 0, 0, 1000);
}

void LedDriver::setBrightness(uint8_t brightness) {
    _brightness = brightness;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    FastLED.setBrightness(_brightness);
#endif
    _dirty = true;
}

void LedDriver::pushColor(uint8_t r, uint8_t g, uint8_t b) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr || !_connected) {
        return;
    }
    _impl->leds[0].setRGB(r, g, b);
    FastLED.show();
#else
    (void)r;
    (void)g;
    (void)b;
#endif
}

void LedDriver::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || _impl == nullptr) {
        return;
    }

    const uint32_t now = millis();
    if (!_dirty && (now - _lastRenderMs) < LED_FRAME_INTERVAL_MS) {
        return;
    }
    _lastRenderMs = now;

    if (_mode == LedMode::OFF) {
        if (_dirty) {
            pushColor(0, 0, 0);
            _dirty = false;
        }
        return;
    }

    if (_mode == LedMode::SOLID) {
        if (_dirty) {
            pushColor(_r, _g, _b);
            _dirty = false;
        }
        return;
    }

    const uint32_t elapsed = now - _modeStartMs;
    const uint32_t phaseMs = elapsed % _periodMs;
    const uint8_t phase8 = static_cast<uint8_t>((phaseMs * 256UL) / _periodMs);

    if (_mode == LedMode::BLINK) {
        const bool on = phaseMs < (_periodMs / 2U);
        pushColor(on ? _r : 0, on ? _g : 0, on ? _b : 0);
        _dirty = false;
        return;
    }

    if (_mode == LedMode::PULSE) {
        const uint8_t wave = sin8(phase8);
        const uint8_t scale = static_cast<uint8_t>((static_cast<uint16_t>(wave) * 220U) / 255U);
        CRGB color(_r, _g, _b);
        color.nscale8_video(scale);
        _impl->leds[0] = color;
        FastLED.show();
        _dirty = false;
        return;
    }

    if (_mode == LedMode::BREATHE) {
        const uint8_t wave = cos8(phase8);
        const uint8_t scale = static_cast<uint8_t>(
            LED_MIN_BREATHE_FLOOR + ((static_cast<uint16_t>(255U - wave) * (255U - LED_MIN_BREATHE_FLOOR)) / 255U));
        CRGB color(_r, _g, _b);
        color.nscale8_video(scale);
        _impl->leds[0] = color;
        FastLED.show();
        _dirty = false;
        return;
    }

    if (_mode == LedMode::RAINBOW) {
        _impl->leds[0] = CHSV(phase8, 255, 255);
        FastLED.show();
        _dirty = false;
    }
#endif
}

DriverStatus LedDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _connected;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (!_connected) {
        snprintf(st.summary, sizeof(st.summary), "disabled (no pin)");
    } else {
        const char* modeName = "OFF";
        switch (_mode) {
            case LedMode::SOLID: modeName = "SOLID"; break;
            case LedMode::PULSE: modeName = "PULSE"; break;
            case LedMode::BREATHE: modeName = "BREATHE"; break;
            case LedMode::BLINK: modeName = "BLINK"; break;
            case LedMode::RAINBOW: modeName = "RAINBOW"; break;
            case LedMode::OFF: default: break;
        }
        snprintf(st.summary, sizeof(st.summary), "WS2812 GPIO%d [%s]", static_cast<int>(_pin), modeName);
    }
    return st;
}
