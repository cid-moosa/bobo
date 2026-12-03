#include "modules/nrf24_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#endif

#if ENABLE_MODULE_NRF24

namespace {

uint32_t currentMillis() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return millis();
#else
    return 0;
#endif
}

}  // namespace

Nrf24Module::Nrf24Module(Rf24Driver& drv) : _drv(drv) {}

bool Nrf24Module::init() {
    _initialized = true;
    if (!_drv.isConnected()) {
        _drv.probeConnection();
    }
    if (!_drv.isConnected()) {
        _lastError = -1;
        return false;
    }
    _lastError = 0;
    return true;
}

void Nrf24Module::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopRadio();
    }
}

bool Nrf24Module::isConnected() const {
    return _drv.isConnected();
}

bool Nrf24Module::isBusy() const {
    return _mode != Mode::IDLE;
}

bool Nrf24Module::startSpectrumSweep() {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    if (!_drv.powerUp()) {
        _lastError = -2;
        return false;
    }
    _drv.configureCommon(0, Rf24Driver::MAX_PAYLOAD, false, Rf24DataRate::RATE_2MBPS, Rf24PaLevel::PA_MAX);
    memset(_spectrum, 0, sizeof(_spectrum));
    _sweepChannel = 0;
    _peakChannel = 0;
    _peakEnergy = 0;
    _mode = Mode::SWEEP;
    _lastStepMs = currentMillis();
    return true;
}

bool Nrf24Module::startEsbSniffer(uint8_t channel) {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    if (channel > Rf24Driver::MAX_CHANNEL) {
        channel = Rf24Driver::MAX_CHANNEL;
    }
    _sniffChannel = channel;
    if (!_drv.powerUp()) {
        _lastError = -2;
        return false;
    }
    if (!_drv.configureCommon(_sniffChannel, Rf24Driver::MAX_PAYLOAD, false, Rf24DataRate::RATE_2MBPS,
                              Rf24PaLevel::PA_MAX)) {
        _lastError = -3;
        return false;
    }
    const uint8_t syncAddr[2] = {0xAA, 0x00};
    _drv.setAddressWidth(2);
    _drv.setCrcLength(0);
    _drv.openReadingPipe(1, syncAddr, sizeof(syncAddr));
    if (!_drv.startListening()) {
        _lastError = -4;
        return false;
    }
    _mode = Mode::SNIFF;
    _lastStepMs = currentMillis();
    return true;
}

bool Nrf24Module::startHidProbeTx(uint8_t channel) {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    if (channel > Rf24Driver::MAX_CHANNEL) {
        channel = Rf24Driver::MAX_CHANNEL;
    }
    _sniffChannel = channel;
    if (!_drv.powerUp()) {
        _lastError = -2;
        return false;
    }
    _drv.stopListening();
    _drv.configureCommon(_sniffChannel, 10, false, Rf24DataRate::RATE_2MBPS, Rf24PaLevel::PA_MAX);
    _drv.setAddressWidth(5);
    _drv.setCrcLength(2);
    const uint8_t targetAddr[5] = {0xBB, 0x0A, 0xDC, 0xA5, 0x75};
    _drv.openWritingPipe(targetAddr, sizeof(targetAddr));
    _mode = Mode::HID_TEST;
    _lastStepMs = currentMillis() - 100u;
    return true;
}

void Nrf24Module::stopRadio() {
    if (_drv.isConnected()) {
        _drv.stopListening();
        _drv.stopConstCarrier();
        _drv.powerDown();
    }
    _mode = Mode::IDLE;
}

void Nrf24Module::update() {
    if (!_enabled || !_initialized || !_drv.isConnected() || _mode == Mode::IDLE) {
        return;
    }

    const uint32_t now = currentMillis();
    if (_mode == Mode::SWEEP) {
        for (uint8_t step = 0; step < 4u; ++step) {
            const uint8_t ch = _sweepChannel;
            _drv.setChannel(ch);
            _drv.startListening();
            uint8_t hits = 0;
            for (uint8_t s = 0; s < 3u; ++s) {
                if (_drv.testRpd() || _drv.testCarrier()) {
                    hits++;
                }
            }
            _drv.stopListening();
            const uint8_t sampleEnergy = static_cast<uint8_t>(hits * 33u);
            _spectrum[ch] = static_cast<uint8_t>((_spectrum[ch] * 3u + sampleEnergy) / 4u);
            if (_spectrum[ch] >= _peakEnergy) {
                _peakEnergy = _spectrum[ch];
                _peakChannel = ch;
            }
            _sweepChannel = static_cast<uint8_t>((_sweepChannel + 1u) % SPECTRUM_CHANNELS);
        }
        _lastStepMs = now;
        return;
    }

    if (_mode == Mode::SNIFF) {
        uint8_t budget = 4;
        while (budget > 0 && _drv.available(nullptr)) {
            Nrf24PacketRecord rec{};
            rec.channel = _sniffChannel;
            rec.len = Rf24Driver::MAX_PAYLOAD;
            if (_drv.readPayload(rec.payload, rec.len)) {
                _packets[_packetHead] = rec;
                _packetHead = (_packetHead + 1u) % MAX_PACKETS;
                if (_packetCount < MAX_PACKETS) {
                    _packetCount++;
                }
                _rxTotalCount++;
            }
            --budget;
        }
        return;
    }

    if (_mode == Mode::HID_TEST) {
        if ((now - _lastStepMs) >= 100u) {
            _lastStepMs = now;
            const uint8_t probe[10] = {0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3C};
            _drv.writePayload(probe, sizeof(probe), true);
            _txProbeCount++;
        }
    }
}

ModuleStatus Nrf24Module::status() const {
    ModuleStatus st;
    st.connected = _drv.isConnected();
    st.enabled = _enabled;
    st.active = isBusy();
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!st.connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "nRF24 not detected");
    } else if (_mode == Mode::SWEEP) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "2.4G Sweep peak:ch%u (%u%%)", static_cast<unsigned>(_peakChannel),
                 static_cast<unsigned>(_peakEnergy));
    } else if (_mode == Mode::SNIFF) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "ESB Sniff ch%u rx:%lu", static_cast<unsigned>(_sniffChannel),
                 static_cast<unsigned long>(_rxTotalCount));
    } else if (_mode == Mode::HID_TEST) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "HID Probe ch%u tx:%lu", static_cast<unsigned>(_sniffChannel),
                 static_cast<unsigned long>(_txProbeCount));
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready ch%u peak:%u", static_cast<unsigned>(_drv.channel()),
                 static_cast<unsigned>(_peakChannel));
    }
    return st;
}

size_t Nrf24Module::actionCount() const {
    return 4;
}

const char* Nrf24Module::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return "2.4G Sweep";
        case 1:
            return "ESB Sniff";
        case 2:
            return "HID Probe TX";
        case 3:
            return "Stop Radio";
        default:
            return "";
    }
}

bool Nrf24Module::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            ok = startSpectrumSweep();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "nRF24 2.4GHz sweep started" : "nRF24 not connected");
            }
            return ok;
        case 1:
            ok = startEsbSniffer(_sniffChannel);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, ok ? "ESB sniffer on ch %u" : "ESB sniffer failed",
                         static_cast<unsigned>(_sniffChannel));
            }
            return ok;
        case 2:
            ok = startHidProbeTx(_sniffChannel);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, ok ? "HID probe TX on ch %u" : "HID probe failed",
                         static_cast<unsigned>(_sniffChannel));
            }
            return ok;
        case 3:
            stopRadio();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "nRF24 powered down");
            }
            return true;
        default:
            return false;
    }
}

bool Nrf24Module::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "sweep") == 0) {
        return triggerAction(0, outMsg, outLen);
    }
    if (strcmp(cmd, "sniff") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strcmp(cmd, "txtest") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "stop") == 0) {
        return triggerAction(3, outMsg, outLen);
    }
    if (strncmp(cmd, "ch ", 3) == 0) {
        const int ch = atoi(cmd + 3);
        if (ch < 0 || ch > static_cast<int>(Rf24Driver::MAX_CHANNEL)) {
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Channel out of range (0-125)");
            }
            return false;
        }
        _sniffChannel = static_cast<uint8_t>(ch);
        const bool ok = _drv.setChannel(_sniffChannel);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "nRF24 ch %d" : "nRF24 ch set failed", ch);
        }
        return ok;
    }
    if (strcmp(cmd, "peak") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Peak ch%u (%u MHz) energy:%u%%", static_cast<unsigned>(_peakChannel),
                     static_cast<unsigned>(2400u + _peakChannel), static_cast<unsigned>(_peakEnergy));
        }
        return true;
    }
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: sweep|sniff|txtest|ch <0-125>|peak|stop");
    }
    return false;
}

#else

Nrf24Module::Nrf24Module(Rf24Driver& drv) {
    (void)drv;
}
bool Nrf24Module::init() {
    _enabled = false;
    return false;
}
void Nrf24Module::update() {}
ModuleStatus Nrf24Module::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void Nrf24Module::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool Nrf24Module::isConnected() const { return false; }
bool Nrf24Module::isBusy() const { return false; }
size_t Nrf24Module::actionCount() const { return 0; }
const char* Nrf24Module::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool Nrf24Module::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "nRF24 disabled");
    }
    return false;
}
bool Nrf24Module::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "nRF24 disabled");
    }
    return false;
}

#endif
