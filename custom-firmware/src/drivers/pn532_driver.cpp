#include "drivers/pn532_driver.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#endif

namespace {
#if !defined(UNIT_TEST) && defined(ARDUINO)
constexpr uint8_t PN532_PREAMBLE = 0x00;
constexpr uint8_t PN532_STARTCODE1 = 0x00;
constexpr uint8_t PN532_STARTCODE2 = 0xFF;
constexpr uint8_t PN532_POSTAMBLE = 0x00;
constexpr uint8_t PN532_HOSTTOPN532 = 0xD4;
constexpr uint8_t PN532_PN532TOHOST = 0xD5;

constexpr uint8_t PN532_SPI_STATREAD = 0x02;
constexpr uint8_t PN532_SPI_DATAWRITE = 0x01;
constexpr uint8_t PN532_SPI_DATAREAD = 0x03;
constexpr uint8_t PN532_SPI_READY = 0x01;
constexpr uint8_t PN532_I2C_READY = 0x01;

constexpr uint32_t PN532_SPI_HZ = 1000000UL;
constexpr uint8_t PN532_ACK_FRAME[6] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};
#endif

constexpr uint8_t PN532_CMD_GETFIRMWAREVERSION = 0x02;
constexpr uint8_t PN532_CMD_SAMCONFIGURATION = 0x14;
constexpr uint8_t PN532_CMD_INDATAEXCHANGE = 0x40;
constexpr uint8_t PN532_CMD_INLISTPASSIVETARGET = 0x4A;

const char* uriPrefixForCode(uint8_t code) {
    static const char* const PREFIXES[] = {
        "",
        "http://www.",
        "https://www.",
        "http://",
        "https://",
        "tel:",
        "mailto:",
    };
    if (code < (sizeof(PREFIXES) / sizeof(PREFIXES[0]))) {
        return PREFIXES[code];
    }
    return "";
}
}  // namespace

uint8_t Pn532Driver::reverseBits(uint8_t b) {
    b = static_cast<uint8_t>(((b & 0xF0U) >> 4) | ((b & 0x0FU) << 4));
    b = static_cast<uint8_t>(((b & 0xCCU) >> 2) | ((b & 0x33U) << 2));
    b = static_cast<uint8_t>(((b & 0xAAU) >> 1) | ((b & 0x55U) << 1));
    return b;
}

void Pn532Driver::classifyTag(NfcTagInfo& tag) {
    if ((tag.sak & 0x20U) != 0) {
        snprintf(tag.typeName, sizeof(tag.typeName), "ISO14443-4/DESFire");
    } else if (tag.sak == 0x08) {
        snprintf(tag.typeName, sizeof(tag.typeName), "MIFARE Classic 1K");
    } else if (tag.sak == 0x18) {
        snprintf(tag.typeName, sizeof(tag.typeName), "MIFARE Classic 4K");
    } else if (tag.sak == 0x00 && tag.uidLen == 7) {
        snprintf(tag.typeName, sizeof(tag.typeName), "NTAG/Ultralight");
    } else {
        snprintf(tag.typeName, sizeof(tag.typeName), "ISO14443A SAK=%02X", tag.sak);
    }
}

bool Pn532Driver::init() {
    BusManager& bus = BusManager::instance();
    return init(bus, bus.activePins(), Pn532Transport::AUTO);
}

bool Pn532Driver::init(const PinConfig& pins) {
    return init(BusManager::instance(), pins, Pn532Transport::AUTO);
}

bool Pn532Driver::init(BusManager& bus, const PinConfig& pins, Pn532Transport preferred) {
    _bus = &bus;
    _pins = pins;
    _connected = false;
    _fwInfo = {};
    _hasCachedTag = false;

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (PinGuardrails::isValidEsp32S3Gpio(_pins.nfcRst)) {
        pinMode(static_cast<uint8_t>(_pins.nfcRst), OUTPUT);
        digitalWrite(static_cast<uint8_t>(_pins.nfcRst), LOW);
        delayMicroseconds(500);
        digitalWrite(static_cast<uint8_t>(_pins.nfcRst), HIGH);
        delayMicroseconds(1000);
    }

    if (preferred == Pn532Transport::I2C) {
        _connected = initI2c();
    } else if (preferred == Pn532Transport::SPI2) {
        _connected = initSpi(BusId::SPI2_FSPI);
    } else if (preferred == Pn532Transport::SPI3) {
        _connected = initSpi(BusId::SPI3_HSPI);
    } else {
        if (initI2c()) {
            _connected = true;
        } else if (PinGuardrails::isValidEsp32S3Gpio(_pins.nfcSpiCs)) {
            _connected = initSpi(BusId::SPI2_FSPI) || initSpi(BusId::SPI3_HSPI);
        }
    }

    _initialized = true;
    return _connected;
#else
    (void)preferred;
    _initialized = true;
    return false;
#endif
}

bool Pn532Driver::initI2c() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || !_bus->isInitialized(BusId::I2C0_WIRE) || _bus->i2c0() == nullptr) {
        return false;
    }
    TwoWire* wire = _bus->i2c0();
    {
        BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (!lock) {
            return false;
        }
        wire->beginTransmission(I2C_ADDRESS);
        if (wire->endTransmission(true) != 0) {
            return false;
        }
    }

    _activeTransport = Pn532Transport::I2C;
    Pn532FirmwareInfo fw;
    if (!getFirmwareVersion(fw) || !samConfig()) {
        _activeTransport = Pn532Transport::AUTO;
        return false;
    }
    _fwInfo = fw;
    return true;
#else
    return false;
#endif
}

bool Pn532Driver::initSpi(BusId spiBus) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || !PinGuardrails::isValidEsp32S3Gpio(_pins.nfcSpiCs)) {
        return false;
    }
    if (!_bus->isInitialized(spiBus)) {
        return false;
    }
    pinMode(static_cast<uint8_t>(_pins.nfcSpiCs), OUTPUT);
    digitalWrite(static_cast<uint8_t>(_pins.nfcSpiCs), HIGH);

    _activeTransport = (spiBus == BusId::SPI3_HSPI) ? Pn532Transport::SPI3 : Pn532Transport::SPI2;
    Pn532FirmwareInfo fw;
    if (!getFirmwareVersion(fw) || !samConfig()) {
        _activeTransport = Pn532Transport::AUTO;
        return false;
    }
    _fwInfo = fw;
    return true;
#else
    (void)spiBus;
    return false;
#endif
}

bool Pn532Driver::sendCommandI2c(const uint8_t* cmd, size_t cmdLen, uint16_t timeoutMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || _bus->i2c0() == nullptr || cmdLen == 0 || cmdLen > 48) {
        return false;
    }
    TwoWire* wire = _bus->i2c0();
    uint8_t frame[64] = {};
    const uint8_t len = static_cast<uint8_t>(cmdLen + 1);
    const uint8_t lcs = static_cast<uint8_t>((~len) + 1);

    size_t idx = 0;
    frame[idx++] = PN532_PREAMBLE;
    frame[idx++] = PN532_STARTCODE1;
    frame[idx++] = PN532_STARTCODE2;
    frame[idx++] = len;
    frame[idx++] = lcs;
    frame[idx++] = PN532_HOSTTOPN532;
    uint8_t sum = PN532_HOSTTOPN532;
    for (size_t i = 0; i < cmdLen; ++i) {
        frame[idx++] = cmd[i];
        sum = static_cast<uint8_t>(sum + cmd[i]);
    }
    frame[idx++] = static_cast<uint8_t>((~sum) + 1);
    frame[idx++] = PN532_POSTAMBLE;

    BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }

    wire->beginTransmission(I2C_ADDRESS);
    wire->write(frame, idx);
    if (wire->endTransmission(true) != 0) {
        return false;
    }

    const uint32_t startMs = millis();
    bool ready = false;
    while ((millis() - startMs) < timeoutMs) {
        if (wire->requestFrom(I2C_ADDRESS, static_cast<uint8_t>(1)) >= 1) {
            const uint8_t rdy = static_cast<uint8_t>(wire->read());
            if (rdy == PN532_I2C_READY) {
                ready = true;
                break;
            }
        }
        delayMicroseconds(500);
    }
    if (!ready) {
        return false;
    }

    if (wire->requestFrom(I2C_ADDRESS, static_cast<uint8_t>(7)) < 7) {
        return false;
    }
    (void)wire->read();
    uint8_t ack[6] = {};
    for (size_t i = 0; i < 6; ++i) {
        ack[i] = static_cast<uint8_t>(wire->read());
    }
    return memcmp(ack, PN532_ACK_FRAME, sizeof(ack)) == 0;
#else
    (void)cmd;
    (void)cmdLen;
    (void)timeoutMs;
    return false;
#endif
}

bool Pn532Driver::readResponseI2c(uint8_t expectedCmd, uint8_t* resp, size_t maxResp, size_t* outRespLen,
                                  uint16_t timeoutMs) {
    if (outRespLen != nullptr) {
        *outRespLen = 0;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || _bus->i2c0() == nullptr) {
        return false;
    }
    TwoWire* wire = _bus->i2c0();
    const uint32_t startMs = millis();
    while ((millis() - startMs) < timeoutMs) {
        BusLock lock(*_bus, BusId::I2C0_WIRE, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (!lock) {
            return false;
        }
        const uint8_t want = static_cast<uint8_t>((maxResp + 10 > 64) ? 64 : (maxResp + 10));
        if (wire->requestFrom(I2C_ADDRESS, want) >= 9) {
            const uint8_t rdy = static_cast<uint8_t>(wire->read());
            if (rdy == PN532_I2C_READY) {
                uint8_t buf[64] = {};
                size_t got = 0;
                while (wire->available() && got < sizeof(buf)) {
                    buf[got++] = static_cast<uint8_t>(wire->read());
                }
                if (got >= 8 && buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0xFF) {
                    const uint8_t len = buf[3];
                    const uint8_t lcs = buf[4];
                    if (static_cast<uint8_t>(len + lcs) == 0 && len >= 2 && (5U + len + 1U) <= got) {
                        const uint8_t tfi = buf[5];
                        const uint8_t cmdResp = buf[6];
                        if (tfi == PN532_PN532TOHOST && cmdResp == static_cast<uint8_t>(expectedCmd + 1)) {
                            uint8_t sum = 0;
                            for (size_t i = 0; i < static_cast<size_t>(len + 1); ++i) {
                                sum = static_cast<uint8_t>(sum + buf[5U + i]);
                            }
                            if (sum == 0) {
                                const size_t payloadLen = static_cast<size_t>(len - 2);
                                const size_t copyLen = (payloadLen > maxResp) ? maxResp : payloadLen;
                                if (resp != nullptr && copyLen > 0) {
                                    memcpy(resp, &buf[7], copyLen);
                                }
                                if (outRespLen != nullptr) {
                                    *outRespLen = copyLen;
                                }
                                return true;
                            }
                        }
                    }
                }
                return false;
            }
            while (wire->available()) {
                (void)wire->read();
            }
        }
        delayMicroseconds(800);
    }
    return false;
#else
    (void)expectedCmd;
    (void)resp;
    (void)maxResp;
    (void)timeoutMs;
    return false;
#endif
}

bool Pn532Driver::sendCommandSpi(BusId spiBus, const uint8_t* cmd, size_t cmdLen, uint16_t timeoutMs) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || !PinGuardrails::isValidEsp32S3Gpio(_pins.nfcSpiCs) || cmdLen == 0 || cmdLen > 48) {
        return false;
    }
    SPIClass* spi = (spiBus == BusId::SPI3_HSPI) ? _bus->spi3() : _bus->spi2();
    if (spi == nullptr) {
        return false;
    }

    uint8_t frame[64] = {};
    const uint8_t len = static_cast<uint8_t>(cmdLen + 1);
    const uint8_t lcs = static_cast<uint8_t>((~len) + 1);

    size_t idx = 0;
    frame[idx++] = PN532_PREAMBLE;
    frame[idx++] = PN532_STARTCODE1;
    frame[idx++] = PN532_STARTCODE2;
    frame[idx++] = len;
    frame[idx++] = lcs;
    frame[idx++] = PN532_HOSTTOPN532;
    uint8_t sum = PN532_HOSTTOPN532;
    for (size_t i = 0; i < cmdLen; ++i) {
        frame[idx++] = cmd[i];
        sum = static_cast<uint8_t>(sum + cmd[i]);
    }
    frame[idx++] = static_cast<uint8_t>((~sum) + 1);
    frame[idx++] = PN532_POSTAMBLE;

    BusLock lock(*_bus, spiBus, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }

    BusManager::preDeselectSpiDevices(_pins);
    const SPISettings settings(PN532_SPI_HZ, MSBFIRST, SPI_MODE0);
    const uint8_t cs = static_cast<uint8_t>(_pins.nfcSpiCs);

    spi->beginTransaction(settings);
    digitalWrite(cs, LOW);
    delayMicroseconds(500);
    spi->transfer(reverseBits(PN532_SPI_DATAWRITE));
    for (size_t i = 0; i < idx; ++i) {
        spi->transfer(reverseBits(frame[i]));
    }
    digitalWrite(cs, HIGH);
    spi->endTransaction();

    const uint32_t startMs = millis();
    bool ready = false;
    while ((millis() - startMs) < timeoutMs) {
        spi->beginTransaction(settings);
        digitalWrite(cs, LOW);
        spi->transfer(reverseBits(PN532_SPI_STATREAD));
        const uint8_t st = reverseBits(spi->transfer(0x00));
        digitalWrite(cs, HIGH);
        spi->endTransaction();
        if ((st & PN532_SPI_READY) != 0) {
            ready = true;
            break;
        }
        delayMicroseconds(500);
    }
    if (!ready) {
        return false;
    }

    uint8_t ack[6] = {};
    spi->beginTransaction(settings);
    digitalWrite(cs, LOW);
    spi->transfer(reverseBits(PN532_SPI_DATAREAD));
    for (size_t i = 0; i < sizeof(ack); ++i) {
        ack[i] = reverseBits(spi->transfer(0x00));
    }
    digitalWrite(cs, HIGH);
    spi->endTransaction();
    return memcmp(ack, PN532_ACK_FRAME, sizeof(ack)) == 0;
#else
    (void)spiBus;
    (void)cmd;
    (void)cmdLen;
    (void)timeoutMs;
    return false;
#endif
}

bool Pn532Driver::readResponseSpi(BusId spiBus, uint8_t expectedCmd, uint8_t* resp, size_t maxResp, size_t* outRespLen,
                                  uint16_t timeoutMs) {
    if (outRespLen != nullptr) {
        *outRespLen = 0;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_bus == nullptr || !PinGuardrails::isValidEsp32S3Gpio(_pins.nfcSpiCs)) {
        return false;
    }
    SPIClass* spi = (spiBus == BusId::SPI3_HSPI) ? _bus->spi3() : _bus->spi2();
    if (spi == nullptr) {
        return false;
    }

    const SPISettings settings(PN532_SPI_HZ, MSBFIRST, SPI_MODE0);
    const uint8_t cs = static_cast<uint8_t>(_pins.nfcSpiCs);
    const uint32_t startMs = millis();

    while ((millis() - startMs) < timeoutMs) {
        BusLock lock(*_bus, spiBus, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
        if (!lock) {
            return false;
        }

        spi->beginTransaction(settings);
        digitalWrite(cs, LOW);
        spi->transfer(reverseBits(PN532_SPI_STATREAD));
        const uint8_t st = reverseBits(spi->transfer(0x00));
        digitalWrite(cs, HIGH);
        spi->endTransaction();

        if ((st & PN532_SPI_READY) != 0) {
            uint8_t hdr[5] = {};
            spi->beginTransaction(settings);
            digitalWrite(cs, LOW);
            spi->transfer(reverseBits(PN532_SPI_DATAREAD));
            for (size_t i = 0; i < sizeof(hdr); ++i) {
                hdr[i] = reverseBits(spi->transfer(0x00));
            }
            if (hdr[0] != 0x00 || hdr[1] != 0x00 || hdr[2] != 0xFF ||
                static_cast<uint8_t>(hdr[3] + hdr[4]) != 0 || hdr[3] < 2) {
                digitalWrite(cs, HIGH);
                spi->endTransaction();
                return false;
            }
            const uint8_t len = hdr[3];
            uint8_t body[64] = {};
            const size_t bodyLen = (static_cast<size_t>(len + 2) > sizeof(body)) ? sizeof(body) : (len + 2U);
            for (size_t i = 0; i < bodyLen; ++i) {
                body[i] = reverseBits(spi->transfer(0x00));
            }
            digitalWrite(cs, HIGH);
            spi->endTransaction();

            if (body[0] != PN532_PN532TOHOST || body[1] != static_cast<uint8_t>(expectedCmd + 1)) {
                return false;
            }
            uint8_t sum = 0;
            for (size_t i = 0; i < static_cast<size_t>(len + 1) && i < bodyLen; ++i) {
                sum = static_cast<uint8_t>(sum + body[i]);
            }
            if (sum != 0) {
                return false;
            }
            const size_t payloadLen = static_cast<size_t>(len - 2);
            const size_t copyLen = (payloadLen > maxResp) ? maxResp : payloadLen;
            if (resp != nullptr && copyLen > 0) {
                memcpy(resp, &body[2], copyLen);
            }
            if (outRespLen != nullptr) {
                *outRespLen = copyLen;
            }
            return true;
        }
        delayMicroseconds(800);
    }
    return false;
#else
    (void)spiBus;
    (void)expectedCmd;
    (void)resp;
    (void)maxResp;
    (void)timeoutMs;
    return false;
#endif
}

bool Pn532Driver::transceiveCommand(const uint8_t* cmd, size_t cmdLen, uint8_t* resp, size_t maxResp, size_t* outRespLen,
                                    uint16_t timeoutMs) {
    if (cmd == nullptr || cmdLen == 0) {
        return false;
    }
    if (_activeTransport == Pn532Transport::I2C) {
        if (!sendCommandI2c(cmd, cmdLen, timeoutMs)) {
            return false;
        }
        return readResponseI2c(cmd[0], resp, maxResp, outRespLen, timeoutMs);
    }
    if (_activeTransport == Pn532Transport::SPI2 || _activeTransport == Pn532Transport::SPI3) {
        const BusId bus = (_activeTransport == Pn532Transport::SPI3) ? BusId::SPI3_HSPI : BusId::SPI2_FSPI;
        if (!sendCommandSpi(bus, cmd, cmdLen, timeoutMs)) {
            return false;
        }
        return readResponseSpi(bus, cmd[0], resp, maxResp, outRespLen, timeoutMs);
    }
    return false;
}

bool Pn532Driver::getFirmwareVersion(Pn532FirmwareInfo& outInfo) {
    const uint8_t cmd[1] = {PN532_CMD_GETFIRMWAREVERSION};
    uint8_t resp[8] = {};
    size_t respLen = 0;
    if (!transceiveCommand(cmd, sizeof(cmd), resp, sizeof(resp), &respLen, 50) || respLen < 4) {
        return false;
    }
    outInfo.ic = resp[0];
    outInfo.version = resp[1];
    outInfo.revision = resp[2];
    outInfo.support = resp[3];
    return outInfo.ic == 0x32;
}

bool Pn532Driver::samConfig() {
    const uint8_t cmd[4] = {PN532_CMD_SAMCONFIGURATION, 0x01, 0x14, 0x01};
    uint8_t resp[4] = {};
    size_t respLen = 0;
    return transceiveCommand(cmd, sizeof(cmd), resp, sizeof(resp), &respLen, 50);
}

bool Pn532Driver::readPassiveTarget(NfcTagInfo& outTag, uint16_t timeoutMs) {
    outTag = NfcTagInfo{};
    if (!_connected) {
        return false;
    }
    const uint8_t cmd[3] = {PN532_CMD_INLISTPASSIVETARGET, 0x01, 0x00};
    uint8_t resp[32] = {};
    size_t respLen = 0;
    if (!transceiveCommand(cmd, sizeof(cmd), resp, sizeof(resp), &respLen, timeoutMs) || respLen < 6) {
        return false;
    }
    if (resp[0] < 1) {
        return false;
    }
    outTag.atqa = static_cast<uint16_t>((static_cast<uint16_t>(resp[2]) << 8) | resp[3]);
    outTag.sak = resp[4];
    uint8_t uidLen = resp[5];
    if (uidLen == 0 || uidLen > sizeof(outTag.uid) || (6U + uidLen) > respLen) {
        return false;
    }
    outTag.uidLen = uidLen;
    memcpy(outTag.uid, &resp[6], uidLen);
    classifyTag(outTag);
    outTag.valid = true;
    return true;
}

bool Pn532Driver::readUltralightPage(uint8_t page, uint8_t outData[4]) {
    if (!_connected || outData == nullptr) {
        return false;
    }
    const uint8_t cmd[4] = {PN532_CMD_INDATAEXCHANGE, 0x01, 0x30, page};
    uint8_t resp[24] = {};
    size_t respLen = 0;
    if (!transceiveCommand(cmd, sizeof(cmd), resp, sizeof(resp), &respLen, 60) || respLen < 5) {
        return false;
    }
    if ((resp[0] & 0x3FU) != 0) {
        return false;
    }
    memcpy(outData, &resp[1], 4);
    return true;
}

bool Pn532Driver::readNdefMessage(NfcNdefData& outNdef) {
    outNdef = NfcNdefData{};
    if (!_connected) {
        return false;
    }

    uint8_t mem[64] = {};
    for (uint8_t offset = 0; offset < 64; offset = static_cast<uint8_t>(offset + 16)) {
        const uint8_t cmd[4] = {PN532_CMD_INDATAEXCHANGE, 0x01, 0x30, static_cast<uint8_t>(4 + (offset / 4))};
        uint8_t resp[24] = {};
        size_t respLen = 0;
        if (!transceiveCommand(cmd, sizeof(cmd), resp, sizeof(resp), &respLen, 60) || respLen < 17 ||
            (resp[0] & 0x3FU) != 0) {
            break;
        }
        memcpy(&mem[offset], &resp[1], 16);
    }

    for (size_t i = 0; i + 2 < sizeof(mem);) {
        const uint8_t tag = mem[i];
        if (tag == 0x00) {
            ++i;
            continue;
        }
        if (tag == 0xFE) {
            break;
        }
        const uint8_t tlvLen = mem[i + 1];
        if (i + 2 + tlvLen > sizeof(mem)) {
            break;
        }
        if (tag == 0x03 && tlvLen >= 4) {
            const uint8_t* ndef = &mem[i + 2];
            outNdef.rawLen = (tlvLen > sizeof(outNdef.raw)) ? static_cast<uint16_t>(sizeof(outNdef.raw)) : tlvLen;
            memcpy(outNdef.raw, ndef, outNdef.rawLen);

            const uint8_t flags = ndef[0];
            const bool shortRec = (flags & 0x10U) != 0;
            const bool hasId = (flags & 0x08U) != 0;
            const uint8_t typeLen = ndef[1];
            if (!shortRec || typeLen == 0) {
                outNdef.valid = true;
                return true;
            }
            const uint8_t payLen = ndef[2];
            size_t pos = 3;
            if (hasId) {
                if (pos >= tlvLen) {
                    break;
                }
                const uint8_t idLen = ndef[pos++];
                pos += idLen;
            }
            if (pos + typeLen + payLen > tlvLen) {
                break;
            }
            const char recType = static_cast<char>(ndef[pos]);
            snprintf(outNdef.recordType, sizeof(outNdef.recordType), "%c", recType);
            const uint8_t* payload = &ndef[pos + typeLen];

            if (recType == 'T' && payLen >= 1) {
                const uint8_t langLen = static_cast<uint8_t>(payload[0] & 0x3FU);
                if (1U + langLen < payLen) {
                    const size_t txtLen = payLen - 1U - langLen;
                    const size_t copyLen = (txtLen >= sizeof(outNdef.text)) ? (sizeof(outNdef.text) - 1U) : txtLen;
                    memcpy(outNdef.text, &payload[1U + langLen], copyLen);
                    outNdef.text[copyLen] = '\0';
                }
            } else if (recType == 'U' && payLen >= 1) {
                const char* prefix = uriPrefixForCode(payload[0]);
                const size_t prefixLen = strlen(prefix);
                const size_t remLen = payLen - 1U;
                snprintf(outNdef.text, sizeof(outNdef.text), "%s", prefix);
                if (prefixLen + 1 < sizeof(outNdef.text)) {
                    const size_t avail = sizeof(outNdef.text) - prefixLen - 1;
                    const size_t copyLen = (remLen > avail) ? avail : remLen;
                    memcpy(&outNdef.text[prefixLen], &payload[1], copyLen);
                    outNdef.text[prefixLen + copyLen] = '\0';
                }
            } else {
                const size_t copyLen = (payLen >= sizeof(outNdef.text)) ? (sizeof(outNdef.text) - 1U) : payLen;
                memcpy(outNdef.text, payload, copyLen);
                outNdef.text[copyLen] = '\0';
            }
            outNdef.valid = true;
            return true;
        }
        i += static_cast<size_t>(2U + tlvLen);
    }
    return false;
}

void Pn532Driver::setPollingEnabled(bool enable, uint32_t intervalMs) {
    _pollingEnabled = enable;
    _pollIntervalMs = (intervalMs < 100) ? 100 : intervalMs;
}

void Pn532Driver::update() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_connected || !_pollingEnabled) {
        return;
    }
    const uint32_t now = millis();
    if ((now - _lastPollMs) < _pollIntervalMs) {
        return;
    }
    _lastPollMs = now;
    NfcTagInfo tag;
    if (readPassiveTarget(tag, 25)) {
        _cachedTag = tag;
        _hasCachedTag = true;
    }
#else
    (void)_lastPollMs;
#endif
}

DriverStatus Pn532Driver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = _connected;
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (_connected) {
        const char* busName = (_activeTransport == Pn532Transport::I2C)
                                  ? "I2C@0x24"
                                  : ((_activeTransport == Pn532Transport::SPI3) ? "SPI3" : "SPI2");
        snprintf(st.summary, sizeof(st.summary), "PN532 v%u.%u (%s)", _fwInfo.version, _fwInfo.revision, busName);
    } else {
        snprintf(st.summary, sizeof(st.summary), "absent");
    }
    return st;
}
