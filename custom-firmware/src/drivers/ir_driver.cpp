#include "drivers/ir_driver.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#endif

namespace {

#if !defined(UNIT_TEST) && defined(ARDUINO)
uint8_t reverseByte(uint8_t b) {
    b = static_cast<uint8_t>(((b & 0xF0U) >> 4) | ((b & 0x0FU) << 4));
    b = static_cast<uint8_t>(((b & 0xCCU) >> 2) | ((b & 0x33U) << 2));
    b = static_cast<uint8_t>(((b & 0xAAU) >> 1) | ((b & 0x55U) << 1));
    return b;
}
#endif

bool equalsIgnoreCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (tolower(static_cast<unsigned char>(*a)) != tolower(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == *b;
}

const char* trimLeft(const char* s) {
    while (s != nullptr && (*s == ' ' || *s == '\t')) {
        ++s;
    }
    return s;
}

void copyTrimmed(char* dst, size_t dstLen, const char* src) {
    if (dst == nullptr || dstLen == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    src = trimLeft(src);
    snprintf(dst, dstLen, "%s", src);
    size_t len = strlen(dst);
    while (len > 0 && (dst[len - 1] == ' ' || dst[len - 1] == '\t' || dst[len - 1] == '\r' || dst[len - 1] == '\n')) {
        dst[--len] = '\0';
    }
}

}  // namespace

void FlipperIrStreamParser::reset() {
    clearCurrent();
}

void FlipperIrStreamParser::clearCurrent() {
    _current = IrSignal{};
    _inSignal = false;
    _hasType = false;
}

bool FlipperIrStreamParser::parseHexBytes(const char* valueStr, uint8_t outBytes[4], size_t* outCount) {
    if (outCount != nullptr) {
        *outCount = 0;
    }
    if (valueStr == nullptr || outBytes == nullptr) {
        return false;
    }
    memset(outBytes, 0, 4);
    const char* p = trimLeft(valueStr);
    size_t count = 0;
    while (*p != '\0' && count < 4) {
        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        char* endPtr = nullptr;
        const unsigned long val = strtoul(p, &endPtr, 16);
        if (endPtr == p) {
            return false;
        }
        outBytes[count++] = static_cast<uint8_t>(val & 0xFFUL);
        p = endPtr;
    }
    if (outCount != nullptr) {
        *outCount = count;
    }
    return count > 0;
}

bool FlipperIrStreamParser::feedLine(const char* line, IrSignal& outCompleted) {
    if (line == nullptr) {
        return false;
    }
    const char* trimmed = trimLeft(line);
    if (*trimmed == '\0') {
        return false;
    }
    if (*trimmed == '#') {
        return flush(outCompleted);
    }

    const char* colon = strchr(trimmed, ':');
    if (colon == nullptr) {
        return false;
    }

    char key[24] = {};
    const size_t keyLen = static_cast<size_t>(colon - trimmed);
    if (keyLen == 0 || keyLen >= sizeof(key)) {
        return false;
    }
    memcpy(key, trimmed, keyLen);
    key[keyLen] = '\0';

    const char* val = trimLeft(colon + 1);

    if (equalsIgnoreCase(key, "Filetype") || equalsIgnoreCase(key, "Version")) {
        return false;
    }

    bool emitted = false;
    if (equalsIgnoreCase(key, "name")) {
        if (_inSignal && _hasType) {
            outCompleted = _current;
            emitted = true;
            clearCurrent();
        }
        _inSignal = true;
        copyTrimmed(_current.name, sizeof(_current.name), val);
        return emitted;
    }

    if (!_inSignal) {
        _inSignal = true;
    }

    if (equalsIgnoreCase(key, "type")) {
        _hasType = true;
        _current.isRaw = equalsIgnoreCase(val, "raw");
    } else if (equalsIgnoreCase(key, "protocol")) {
        copyTrimmed(_current.protocolName, sizeof(_current.protocolName), val);
    } else if (equalsIgnoreCase(key, "frequency")) {
        const unsigned long hz = strtoul(val, nullptr, 10);
        if (hz >= 10000UL && hz <= 100000UL) {
            _current.frequencyHz = static_cast<uint32_t>(hz);
        }
    } else if (equalsIgnoreCase(key, "address")) {
        uint8_t b[4] = {};
        size_t n = 0;
        if (parseHexBytes(val, b, &n)) {
            _current.address = static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) |
                               (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
        }
    } else if (equalsIgnoreCase(key, "command")) {
        uint8_t b[4] = {};
        size_t n = 0;
        if (parseHexBytes(val, b, &n)) {
            _current.command = static_cast<uint32_t>(b[0]) | (static_cast<uint32_t>(b[1]) << 8) |
                               (static_cast<uint32_t>(b[2]) << 16) | (static_cast<uint32_t>(b[3]) << 24);
        }
    } else if (equalsIgnoreCase(key, "data")) {
        _current.rawUs.clear();
        const char* p = val;
        while (*p != '\0' && _current.rawUs.size() < MAX_RAW_TIMINGS) {
            while (*p == ' ' || *p == '\t') {
                ++p;
            }
            if (*p == '\0') {
                break;
            }
            char* endPtr = nullptr;
            const unsigned long us = strtoul(p, &endPtr, 10);
            if (endPtr == p) {
                break;
            }
            const uint16_t clamped = (us > 65535UL) ? 65535U : static_cast<uint16_t>(us);
            if (clamped > 0) {
                _current.rawUs.push_back(clamped);
            }
            p = endPtr;
        }
    }

    return false;
}

bool FlipperIrStreamParser::flush(IrSignal& outCompleted) {
    if (!_inSignal || !_hasType) {
        clearCurrent();
        return false;
    }
    if (!_current.isRaw && _current.protocolName[0] != '\0') {
        IrDriver::encodeFlipperSignal(_current.protocolName, _current.address, _current.command, &_current.protocolId,
                                      &_current.value, &_current.bits);
    }
    outCompleted = _current;
    clearCurrent();
    return true;
}

struct IrDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    IRrecv* recv = nullptr;
    IRsend* send = nullptr;
    decode_results results;
#else
    uint8_t unused = 0;
#endif
};

IrDriver::IrDriver() = default;

IrDriver::~IrDriver() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr) {
        if (_impl->recv != nullptr) {
            _impl->recv->disableIRIn();
            delete _impl->recv;
            _impl->recv = nullptr;
        }
        delete _impl->send;
        _impl->send = nullptr;
    }
#endif
    delete _impl;
    _impl = nullptr;
}

bool IrDriver::init() {
    return init(BusManager::instance().activePins());
}

bool IrDriver::init(const PinConfig& pins) {
    _rxPin = pins.irRx;
    _txPin = pins.irTx;
    clearReceivedSignals();

    if (_impl == nullptr) {
        _impl = new Impl();
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl->recv != nullptr) {
        _impl->recv->disableIRIn();
        delete _impl->recv;
        _impl->recv = nullptr;
    }
    delete _impl->send;
    _impl->send = nullptr;

    _rxEnabled = false;
    _txEnabled = false;

    if (PinGuardrails::isValidEsp32S3Gpio(_rxPin)) {
        _impl->recv = new IRrecv(static_cast<uint16_t>(_rxPin), 512, 40, true);
        if (_impl->recv != nullptr) {
            _impl->recv->enableIRIn(true);
            _rxEnabled = true;
        }
    }

    if (PinGuardrails::isValidEsp32S3Gpio(_txPin)) {
        _impl->send = new IRsend(static_cast<uint16_t>(_txPin));
        if (_impl->send != nullptr) {
            _impl->send->begin();
            _txEnabled = true;
        }
    }

    _initialized = true;
    return isConnected();
#else
    _initialized = true;
    _rxEnabled = false;
    _txEnabled = false;
    (void)_rxPin;
    (void)_txPin;
    return false;
#endif
}

void IrDriver::pushRxSignal(const IrSignal& sig) {
    if (_rxCount == RX_QUEUE_SIZE) {
        _rxHead = (_rxHead + 1) % RX_QUEUE_SIZE;
        --_rxCount;
    }
    _rxQueue[_rxTail] = sig;
    _rxTail = (_rxTail + 1) % RX_QUEUE_SIZE;
    ++_rxCount;
}

bool IrDriver::popReceivedSignal(IrSignal& outSignal) {
    if (_rxCount == 0) {
        return false;
    }
    outSignal = _rxQueue[_rxHead];
    _rxHead = (_rxHead + 1) % RX_QUEUE_SIZE;
    --_rxCount;
    return true;
}

void IrDriver::clearReceivedSignals() {
    _rxHead = 0;
    _rxTail = 0;
    _rxCount = 0;
}

void IrDriver::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_rxEnabled || _impl == nullptr || _impl->recv == nullptr) {
        return;
    }
    if (_impl->recv->decode(&_impl->results)) {
        IrSignal sig;
        sig.protocolId = static_cast<int16_t>(_impl->results.decode_type);
        const String protoStr = typeToString(_impl->results.decode_type, _impl->results.repeat);
        snprintf(sig.protocolName, sizeof(sig.protocolName), "%s", protoStr.c_str());
        sig.value = _impl->results.value;
        sig.address = _impl->results.address;
        sig.command = _impl->results.command;
        sig.bits = _impl->results.bits;
        sig.repeat = _impl->results.repeat;
        sig.frequencyHz = 38000;
        sig.isRaw = (_impl->results.decode_type == UNKNOWN);

        if (_impl->results.rawbuf != nullptr && _impl->results.rawlen > 1) {
            const uint16_t count = (_impl->results.rawlen - 1 > 512) ? 512 : (_impl->results.rawlen - 1);
            sig.rawUs.reserve(count);
            for (uint16_t i = 1; i <= count; ++i) {
                const uint32_t us = static_cast<uint32_t>(_impl->results.rawbuf[i]) * kRawTick;
                sig.rawUs.push_back(us > 65535UL ? 65535U : static_cast<uint16_t>(us));
            }
        }

        snprintf(sig.name, sizeof(sig.name), "rx_%lu", static_cast<unsigned long>(++_rxTotalCount));
        pushRxSignal(sig);
        _impl->recv->resume();
    }
#endif
}

bool IrDriver::encodeFlipperSignal(const char* protocolName, uint32_t addressLe, uint32_t commandLe, int16_t* outProtoId,
                                   uint64_t* outCode, uint16_t* outBits) {
    if (protocolName == nullptr || outProtoId == nullptr || outCode == nullptr || outBits == nullptr) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const uint8_t a0 = static_cast<uint8_t>(addressLe & 0xFFU);
    const uint8_t a1 = static_cast<uint8_t>((addressLe >> 8) & 0xFFU);
    const uint8_t c0 = static_cast<uint8_t>(commandLe & 0xFFU);
    const uint8_t c1 = static_cast<uint8_t>((commandLe >> 8) & 0xFFU);

    if (equalsIgnoreCase(protocolName, "NEC") || equalsIgnoreCase(protocolName, "NECext")) {
        *outProtoId = static_cast<int16_t>(NEC);
        *outBits = 32;
        const uint8_t addrHi = reverseByte(a0);
        const uint8_t addrLo = equalsIgnoreCase(protocolName, "NEC") ? static_cast<uint8_t>(~addrHi) : reverseByte(a1);
        const uint8_t cmdHi = reverseByte(c0);
        const uint8_t cmdLo = equalsIgnoreCase(protocolName, "NEC") ? static_cast<uint8_t>(~cmdHi) : reverseByte(c1);
        *outCode = (static_cast<uint64_t>(addrHi) << 24) | (static_cast<uint64_t>(addrLo) << 16) |
                   (static_cast<uint64_t>(cmdHi) << 8) | static_cast<uint64_t>(cmdLo);
        return true;
    }

    if (equalsIgnoreCase(protocolName, "Samsung32")) {
        *outProtoId = static_cast<int16_t>(SAMSUNG);
        *outBits = 32;
        const uint8_t sa = reverseByte(a0);
        const uint8_t sc = reverseByte(c0);
        *outCode = (static_cast<uint64_t>(sa) << 24) | (static_cast<uint64_t>(sa) << 16) |
                   (static_cast<uint64_t>(sc) << 8) | static_cast<uint64_t>(~sc);
        return true;
    }

    if (equalsIgnoreCase(protocolName, "SIRC")) {
        *outProtoId = static_cast<int16_t>(SONY);
        *outBits = 12;
        *outCode = (static_cast<uint64_t>(reverseByte(c0) >> 1) << 5) |
                   static_cast<uint64_t>(reverseByte(a0) >> 3);
        return true;
    }
    if (equalsIgnoreCase(protocolName, "SIRC15")) {
        *outProtoId = static_cast<int16_t>(SONY);
        *outBits = 15;
        *outCode = (static_cast<uint64_t>(reverseByte(c0) >> 1) << 8) |
                   static_cast<uint64_t>(reverseByte(a0));
        return true;
    }
    if (equalsIgnoreCase(protocolName, "SIRC20")) {
        *outProtoId = static_cast<int16_t>(SONY);
        *outBits = 20;
        const uint32_t extAddr = static_cast<uint32_t>(a0) | (static_cast<uint32_t>(a1) << 8);
        *outCode = (static_cast<uint64_t>(reverseByte(c0) >> 1) << 13) |
                   (static_cast<uint64_t>(reverseByte(static_cast<uint8_t>(extAddr & 0xFFU))) << 5) |
                   static_cast<uint64_t>(reverseByte(static_cast<uint8_t>((extAddr >> 8) & 0xFFU)) >> 3);
        return true;
    }
    if (equalsIgnoreCase(protocolName, "RC5") || equalsIgnoreCase(protocolName, "RC5X")) {
        *outProtoId = static_cast<int16_t>(RC5);
        *outBits = equalsIgnoreCase(protocolName, "RC5X") ? 14 : 13;
        *outCode = ((static_cast<uint64_t>(a0 & 0x1FU)) << 6) | static_cast<uint64_t>(c0 & 0x3FU);
        return true;
    }
    if (equalsIgnoreCase(protocolName, "RC6")) {
        *outProtoId = static_cast<int16_t>(RC6);
        *outBits = 20;
        *outCode = (static_cast<uint64_t>(a0) << 8) | static_cast<uint64_t>(c0);
        return true;
    }

    const decode_type_t parsed = strToDecodeType(protocolName);
    if (parsed != UNKNOWN) {
        *outProtoId = static_cast<int16_t>(parsed);
        *outBits = IRsend::defaultBits(parsed);
        *outCode = (static_cast<uint64_t>(addressLe) << 16) | static_cast<uint64_t>(commandLe & 0xFFFFU);
        return true;
    }
#else
    (void)addressLe;
    (void)commandLe;
#endif
    *outProtoId = -1;
    *outCode = 0;
    *outBits = 0;
    return false;
}

bool IrDriver::transmitRaw(const uint16_t* timingsUs, size_t count, uint32_t freqHz) {
    if (timingsUs == nullptr || count == 0 || count > 65535U) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_txEnabled || _impl == nullptr || _impl->send == nullptr) {
        return false;
    }
    if (_rxEnabled && _impl->recv != nullptr) {
        _impl->recv->pause();
    }
    const uint16_t khz = static_cast<uint16_t>((freqHz > 1000UL) ? (freqHz / 1000UL) : 38U);
    _impl->send->sendRaw(timingsUs, static_cast<uint16_t>(count), khz);
    if (_rxEnabled && _impl->recv != nullptr) {
        _impl->recv->resume();
    }
    return true;
#else
    (void)freqHz;
    return false;
#endif
}

bool IrDriver::transmitProtocol(const char* protocolName, uint32_t address, uint32_t command, uint16_t repeats) {
    int16_t protoId = -1;
    uint64_t code = 0;
    uint16_t bits = 0;
    if (!encodeFlipperSignal(protocolName, address, command, &protoId, &code, &bits)) {
        return false;
    }
    IrSignal sig;
    sig.protocolId = protoId;
    sig.value = code;
    sig.bits = bits;
    sig.address = address;
    sig.command = command;
    snprintf(sig.protocolName, sizeof(sig.protocolName), "%s", protocolName ? protocolName : "");
    return transmitSignal(sig, repeats);
}

bool IrDriver::transmitSignal(const IrSignal& signal, uint16_t repeats) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_txEnabled || _impl == nullptr || _impl->send == nullptr) {
        return false;
    }
    if (signal.isRaw || (!signal.rawUs.empty() && signal.protocolId <= 0)) {
        return transmitRaw(signal.rawUs.data(), signal.rawUs.size(), signal.frequencyHz);
    }

    int16_t protoId = signal.protocolId;
    uint64_t code = signal.value;
    uint16_t bits = signal.bits;
    if (protoId <= 0 && signal.protocolName[0] != '\0') {
        if (!encodeFlipperSignal(signal.protocolName, signal.address, signal.command, &protoId, &code, &bits)) {
            return false;
        }
    }
    if (protoId <= 0) {
        return false;
    }

    if (_rxEnabled && _impl->recv != nullptr) {
        _impl->recv->pause();
    }
    const decode_type_t dt = static_cast<decode_type_t>(protoId);
    const uint16_t useBits = (bits == 0) ? IRsend::defaultBits(dt) : bits;
    const uint16_t useRepeats = (repeats == 0) ? IRsend::minRepeats(dt) : repeats;
    const bool ok = _impl->send->send(dt, code, useBits, useRepeats);
    if (_rxEnabled && _impl->recv != nullptr) {
        _impl->recv->resume();
    }
    return ok;
#else
    (void)signal;
    (void)repeats;
    return false;
#endif
}

DriverStatus IrDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = isConnected();
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (!st.connected) {
        snprintf(st.summary, sizeof(st.summary), "pins unassigned");
    } else {
        snprintf(st.summary, sizeof(st.summary), "IR RX:%d TX:%d pkts:%lu",
                 static_cast<int>(_rxPin), static_cast<int>(_txPin), static_cast<unsigned long>(_rxTotalCount));
    }
    return st;
}
