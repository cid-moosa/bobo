#include "drivers/usb_hid_driver.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#if defined(SOC_USB_OTG_SUPPORTED) && SOC_USB_OTG_SUPPORTED && defined(CONFIG_TINYUSB_ENABLED) && \
    CONFIG_TINYUSB_ENABLED && defined(CONFIG_TINYUSB_HID_ENABLED) && CONFIG_TINYUSB_HID_ENABLED
#define SENTINEL_USB_HID_AVAILABLE 1
#include <USB.h>
#include <USBHIDKeyboard.h>
#else
#define SENTINEL_USB_HID_AVAILABLE 0
#endif
#else
#define SENTINEL_USB_HID_AVAILABLE 0
#endif

#if SENTINEL_USB_HID_AVAILABLE
namespace {

bool eqUpper(const char* tok, const char* upperLiteral) {
    if (tok == nullptr || upperLiteral == nullptr) {
        return false;
    }
    while (*tok != '\0' && *upperLiteral != '\0') {
        if (toupper(static_cast<unsigned char>(*tok)) != *upperLiteral) {
            return false;
        }
        ++tok;
        ++upperLiteral;
    }
    return *tok == *upperLiteral;
}

bool startsWithWordUpper(const char* line, const char* upperCmd, const char** restOut) {
    if (line == nullptr || upperCmd == nullptr) {
        return false;
    }
    const size_t n = strlen(upperCmd);
    for (size_t i = 0; i < n; ++i) {
        if (line[i] == '\0' || toupper(static_cast<unsigned char>(line[i])) != upperCmd[i]) {
            return false;
        }
    }
    if (line[n] != '\0' && line[n] != ' ' && line[n] != '\t') {
        return false;
    }
    const char* p = line + n;
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (restOut != nullptr) {
        *restOut = p;
    }
    return true;
}

constexpr size_t DUCKY_CHARS_PER_TICK = 8;

}  // namespace
#endif

struct UsbHidDriver::Impl {
#if SENTINEL_USB_HID_AVAILABLE
    USBHIDKeyboard keyboard;
#else
    uint8_t unused = 0;
#endif
};

UsbHidDriver::UsbHidDriver() = default;

UsbHidDriver::~UsbHidDriver() {
    releaseAll();
    delete _impl;
    _impl = nullptr;
}

bool UsbHidDriver::init() {
    return init(BusManager::instance().activePins(), false);
}

bool UsbHidDriver::init(const PinConfig& pins, bool startUsbImmediately) {
    (void)pins;
    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if SENTINEL_USB_HID_AVAILABLE
    _supported = (_impl != nullptr);
    _initialized = true;
    if (startUsbImmediately) {
        return startUsb();
    }
    return true;
#else
    (void)startUsbImmediately;
    _supported = false;
    _usbStarted = false;
    _initialized = true;
    return false;
#endif
}

bool UsbHidDriver::startUsb() {
#if SENTINEL_USB_HID_AVAILABLE
    if (!_supported || _impl == nullptr) {
        return false;
    }
    if (_usbStarted) {
        return true;
    }
    _impl->keyboard.begin();
    if (!USB.begin()) {
        return false;
    }
    _usbStarted = true;
    return true;
#else
    return false;
#endif
}

uint8_t UsbHidDriver::resolveNamedKey(const char* token) {
    if (token == nullptr || *token == '\0') {
        return 0;
    }
#if SENTINEL_USB_HID_AVAILABLE
    if (eqUpper(token, "ENTER") || eqUpper(token, "RETURN")) return KEY_RETURN;
    if (eqUpper(token, "ESC") || eqUpper(token, "ESCAPE")) return KEY_ESC;
    if (eqUpper(token, "BACKSPACE")) return KEY_BACKSPACE;
    if (eqUpper(token, "TAB")) return KEY_TAB;
    if (eqUpper(token, "SPACE")) return ' ';
    if (eqUpper(token, "CAPSLOCK")) return KEY_CAPS_LOCK;
    if (eqUpper(token, "NUMLOCK")) return KEY_NUM_LOCK;
    if (eqUpper(token, "PRINTSCREEN")) return KEY_PRINT_SCREEN;
    if (eqUpper(token, "SCROLLLOCK")) return KEY_SCROLL_LOCK;
    if (eqUpper(token, "PAUSE") || eqUpper(token, "BREAK")) return KEY_PAUSE;
    if (eqUpper(token, "INSERT")) return KEY_INSERT;
    if (eqUpper(token, "HOME")) return KEY_HOME;
    if (eqUpper(token, "PAGEUP")) return KEY_PAGE_UP;
    if (eqUpper(token, "DELETE") || eqUpper(token, "DEL")) return KEY_DELETE;
    if (eqUpper(token, "END")) return KEY_END;
    if (eqUpper(token, "PAGEDOWN")) return KEY_PAGE_DOWN;
    if (eqUpper(token, "UP") || eqUpper(token, "UPARROW")) return KEY_UP_ARROW;
    if (eqUpper(token, "DOWN") || eqUpper(token, "DOWNARROW")) return KEY_DOWN_ARROW;
    if (eqUpper(token, "LEFT") || eqUpper(token, "LEFTARROW")) return KEY_LEFT_ARROW;
    if (eqUpper(token, "RIGHT") || eqUpper(token, "RIGHTARROW")) return KEY_RIGHT_ARROW;
    if (eqUpper(token, "APP") || eqUpper(token, "MENU")) return KEY_MENU;
    if (eqUpper(token, "GUI") || eqUpper(token, "WINDOWS") || eqUpper(token, "COMMAND")) return KEY_LEFT_GUI;
    if (eqUpper(token, "CTRL") || eqUpper(token, "CONTROL")) return KEY_LEFT_CTRL;
    if (eqUpper(token, "ALT")) return KEY_LEFT_ALT;
    if (eqUpper(token, "SHIFT")) return KEY_LEFT_SHIFT;
    if (eqUpper(token, "F1")) return KEY_F1;
    if (eqUpper(token, "F2")) return KEY_F2;
    if (eqUpper(token, "F3")) return KEY_F3;
    if (eqUpper(token, "F4")) return KEY_F4;
    if (eqUpper(token, "F5")) return KEY_F5;
    if (eqUpper(token, "F6")) return KEY_F6;
    if (eqUpper(token, "F7")) return KEY_F7;
    if (eqUpper(token, "F8")) return KEY_F8;
    if (eqUpper(token, "F9")) return KEY_F9;
    if (eqUpper(token, "F10")) return KEY_F10;
    if (eqUpper(token, "F11")) return KEY_F11;
    if (eqUpper(token, "F12")) return KEY_F12;
#endif
    if (token[1] == '\0') {
        return static_cast<uint8_t>(token[0]);
    }
    return 0;
}

bool UsbHidDriver::sendText(const char* text) {
    if (text == nullptr) {
        return false;
    }
#if SENTINEL_USB_HID_AVAILABLE
    if (!_usbStarted && !startUsb()) {
        return false;
    }
    _impl->keyboard.print(text);
    return true;
#else
    return false;
#endif
}

bool UsbHidDriver::pressKeyCode(uint8_t key) {
    if (key == 0) {
        return false;
    }
#if SENTINEL_USB_HID_AVAILABLE
    if (!_usbStarted && !startUsb()) {
        return false;
    }
    _impl->keyboard.write(key);
    return true;
#else
    return false;
#endif
}

void UsbHidDriver::releaseAll() {
#if SENTINEL_USB_HID_AVAILABLE
    if (_usbStarted && _impl != nullptr) {
        _impl->keyboard.releaseAll();
    }
#endif
}

bool UsbHidDriver::startScript(const char* scriptText) {
    if (scriptText == nullptr || *scriptText == '\0') {
        return false;
    }
#if SENTINEL_USB_HID_AVAILABLE
    if (!_usbStarted && !startUsb()) {
        return false;
    }
    _script = scriptText;
    _cursor = 0;
    _prevExecLine.clear();
    _repeatRemaining = 0;
    _typingBuffer.clear();
    _typingPos = 0;
    _typingAppendEnter = false;
    _defaultDelayMs = 20;
    _waitStartMs = millis();
    _waitDurationMs = 0;
    _lineNumber = 0;
    _phase = ExecPhase::NEXT_LINE;
    _runState = DuckyRunState::RUNNING;
    return true;
#else
    return false;
#endif
}

void UsbHidDriver::abortScript() {
    releaseAll();
    _runState = DuckyRunState::ABORTED;
    _repeatRemaining = 0;
    _typingBuffer.clear();
    _typingPos = 0;
}

bool UsbHidDriver::executeKeySequence(const char* line) {
#if SENTINEL_USB_HID_AVAILABLE
    if (!_usbStarted || _impl == nullptr || line == nullptr) {
        return false;
    }
    char copy[128] = {};
    snprintf(copy, sizeof(copy), "%s", line);

    uint8_t keys[6] = {};
    size_t count = 0;
    char* savePtr = nullptr;
    char* tok = strtok_r(copy, " \t", &savePtr);
    while (tok != nullptr && count < 6) {
        if (eqUpper(tok, "CTRL-ALT")) {
            keys[count++] = KEY_LEFT_CTRL;
            if (count < 6) keys[count++] = KEY_LEFT_ALT;
        } else if (eqUpper(tok, "CTRL-SHIFT")) {
            keys[count++] = KEY_LEFT_CTRL;
            if (count < 6) keys[count++] = KEY_LEFT_SHIFT;
        } else if (eqUpper(tok, "ALT-SHIFT")) {
            keys[count++] = KEY_LEFT_ALT;
            if (count < 6) keys[count++] = KEY_LEFT_SHIFT;
        } else {
            const uint8_t code = resolveNamedKey(tok);
            if (code == 0) {
                return false;
            }
            keys[count++] = code;
        }
        tok = strtok_r(nullptr, " \t", &savePtr);
    }

    if (count == 0) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        _impl->keyboard.press(keys[i]);
    }
    _impl->keyboard.releaseAll();
    return true;
#else
    (void)line;
    return false;
#endif
}

bool UsbHidDriver::executeLine(const char* line) {
#if SENTINEL_USB_HID_AVAILABLE
    if (line == nullptr || *line == '\0') {
        return true;
    }
    const char* arg = nullptr;
    if (startsWithWordUpper(line, "REM", &arg)) {
        return true;
    }
    if (startsWithWordUpper(line, "DEFAULT_DELAY", &arg) || startsWithWordUpper(line, "DEFAULTDELAY", &arg)) {
        _defaultDelayMs = static_cast<uint32_t>(strtoul(arg, nullptr, 10));
        return true;
    }
    if (startsWithWordUpper(line, "DELAY", &arg)) {
        _waitStartMs = millis();
        _waitDurationMs = static_cast<uint32_t>(strtoul(arg, nullptr, 10));
        _phase = ExecPhase::WAIT_DELAY;
        return true;
    }
    if (startsWithWordUpper(line, "STRINGLN", &arg)) {
        _typingBuffer = arg;
        _typingPos = 0;
        _typingAppendEnter = true;
        _phase = ExecPhase::TYPING_STRING;
        _prevExecLine = line;
        return true;
    }
    if (startsWithWordUpper(line, "STRING", &arg)) {
        _typingBuffer = arg;
        _typingPos = 0;
        _typingAppendEnter = false;
        _phase = ExecPhase::TYPING_STRING;
        _prevExecLine = line;
        return true;
    }
    if (startsWithWordUpper(line, "REPEAT", &arg)) {
        const unsigned long rep = strtoul(arg, nullptr, 10);
        if (rep > 0 && !_prevExecLine.empty()) {
            _repeatRemaining = static_cast<uint32_t>(rep);
        }
        return true;
    }

    _prevExecLine = line;
    executeKeySequence(line);
    if (_defaultDelayMs > 0) {
        _waitStartMs = millis();
        _waitDurationMs = _defaultDelayMs;
        _phase = ExecPhase::WAIT_DELAY;
    }
    return true;
#else
    (void)line;
    return false;
#endif
}

void UsbHidDriver::update() {
#if SENTINEL_USB_HID_AVAILABLE
    if (_runState != DuckyRunState::RUNNING || !_usbStarted || _impl == nullptr) {
        return;
    }

    const uint32_t now = millis();
    if (_phase == ExecPhase::WAIT_DELAY) {
        if ((now - _waitStartMs) < _waitDurationMs) {
            return;
        }
        _phase = ExecPhase::NEXT_LINE;
    }

    if (_phase == ExecPhase::TYPING_STRING) {
        size_t sent = 0;
        while (_typingPos < _typingBuffer.size() && sent < DUCKY_CHARS_PER_TICK) {
            _impl->keyboard.write(static_cast<uint8_t>(_typingBuffer[_typingPos++]));
            ++sent;
        }
        if (_typingPos >= _typingBuffer.size()) {
            if (_typingAppendEnter) {
                _impl->keyboard.write(KEY_RETURN);
            }
            _typingBuffer.clear();
            _typingPos = 0;
            _typingAppendEnter = false;
            if (_defaultDelayMs > 0) {
                _waitStartMs = now;
                _waitDurationMs = _defaultDelayMs;
                _phase = ExecPhase::WAIT_DELAY;
            } else {
                _phase = ExecPhase::NEXT_LINE;
            }
        }
        return;
    }

    if (_repeatRemaining > 0) {
        --_repeatRemaining;
        const std::string lineCopy = _prevExecLine;
        executeLine(lineCopy.c_str());
        return;
    }

    while (_cursor < _script.size()) {
        size_t eol = _script.find('\n', _cursor);
        if (eol == std::string::npos) {
            eol = _script.size();
        }
        std::string line = _script.substr(_cursor, eol - _cursor);
        _cursor = (eol < _script.size()) ? (eol + 1) : _script.size();
        ++_lineNumber;

        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
            ++start;
        }
        if (start > 0) {
            line.erase(0, start);
        }
        if (line.empty()) {
            continue;
        }
        executeLine(line.c_str());
        return;
    }

    _runState = DuckyRunState::DONE;
    _script.clear();
#else
    (void)_phase;
    (void)_cursor;
    (void)_typingAppendEnter;
    (void)_defaultDelayMs;
    (void)_waitStartMs;
    (void)_waitDurationMs;
#endif
}

DriverStatus UsbHidDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _usbStarted;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (!_supported) {
        snprintf(st.summary, sizeof(st.summary), "USB HID unsupported");
    } else if (!_usbStarted) {
        snprintf(st.summary, sizeof(st.summary), "USB-OTG HID ready (lazy)");
    } else if (_runState == DuckyRunState::RUNNING) {
        snprintf(st.summary, sizeof(st.summary), "HID active [Ducky L%lu]",
                 static_cast<unsigned long>(_lineNumber));
    } else {
        snprintf(st.summary, sizeof(st.summary), "USB-HID Keyboard active");
    }
    return st;
}
