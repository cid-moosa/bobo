#include "modules/subghz_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#endif

#if ENABLE_MODULE_SUBGHZ

namespace {

uint32_t currentMillis() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return millis();
#else
    return 0;
#endif
}

const uint32_t kSweepFreqsHz[SubGhzModule::SWEEP_POINTS] = {
    300000000UL, 315000000UL, 318000000UL, 390000000UL,
    418000000UL, 433420000UL, 433920000UL, 434420000UL,
    434775000UL, 868000000UL, 868350000UL, 868950000UL,
    902500000UL, 915000000UL, 920000000UL, 928000000UL,
};

constexpr uint32_t SUBGHZ_SWEEP_STEP_MS = 30;
constexpr uint32_t SUBGHZ_TX_DONE_MS = 80;

}  // namespace

SubGhzModule::SubGhzModule(Cc1101Driver& drv, StorageDriver& storage) : _drv(drv), _storage(storage) {}

bool SubGhzModule::init() {
    _initialized = true;
    if (!_drv.isConnected()) {
        _lastError = -1;
        return false;
    }
    _freqHz = _drv.frequencyHz();
    _lastError = 0;
    return true;
}

void SubGhzModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopRadio();
    }
}

bool SubGhzModule::isConnected() const {
    return _drv.isConnected();
}

bool SubGhzModule::isBusy() const {
    return _mode != Mode::IDLE;
}

bool SubGhzModule::startRssiSweep() {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    _drv.standby();
    _drv.setOokMode(true);
    _drv.setRxBandwidthHz(270000);
    _sweepIdx = 0;
    _peakRssiDbm = -120.0f;
    _peakFreqHz = kSweepFreqsHz[0];
    for (size_t i = 0; i < SWEEP_POINTS; ++i) {
        _sweepRssi[i] = -120.0f;
    }
    _drv.setFrequencyHz(kSweepFreqsHz[0]);
    _drv.startReceive();
    _mode = Mode::SWEEP;
    _lastStepMs = currentMillis();
    return true;
}

bool SubGhzModule::startOokRx(uint32_t freqHz) {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    if (freqHz != 0) {
        _freqHz = freqHz;
    }
    _drv.standby();
    if (!_drv.setFrequencyHz(_freqHz)) {
        _lastError = -2;
        return false;
    }
    _drv.setOokMode(true);
    _drv.setBitRateBps(4800);
    _drv.setRxBandwidthHz(270000);
    if (!_drv.startReceive()) {
        _lastError = -3;
        return false;
    }
    _mode = Mode::RX_OOK;
    _lastStepMs = currentMillis();
    return true;
}

bool SubGhzModule::replayLastCapture() {
    if (!_enabled || !_drv.isConnected() || !_hasCapture || _lastCapture.len == 0) {
        return false;
    }
    _drv.standby();
    _drv.setFrequencyHz(_lastCapture.frequencyHz);
    _drv.setOokMode(true);
    _drv.setOutputPowerDbm(10);
    if (!_drv.transmitPacket(_lastCapture.data, _lastCapture.len)) {
        _lastError = -4;
        return false;
    }
    _txCount++;
    _mode = Mode::TX_REPLAY;
    _lastStepMs = currentMillis();
    return true;
}

void SubGhzModule::stopRadio() {
    if (_drv.isConnected()) {
        _drv.standby();
    }
    _mode = Mode::IDLE;
}

bool SubGhzModule::saveLastCapture(char* outPath, size_t outPathLen) {
    if (!_hasCapture || _lastCapture.len == 0 || !_storage.isConnected()) {
        return false;
    }
    const StorageTarget target = _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
    _storage.mkdir(target, "/subghz");

    char pathBuf[64] = {};
    snprintf(pathBuf, sizeof(pathBuf), "/subghz/ook_%lu.sub", static_cast<unsigned long>(currentMillis()));

    char text[512] = {};
    int pos = snprintf(text, sizeof(text),
                       "Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\nPreset: FuriHalSubGhzPresetOok650Async\n"
                       "Protocol: SentinelPacket\nRSSI: %.1f\nDataHex:",
                       static_cast<unsigned long>(_lastCapture.frequencyHz),
                       static_cast<double>(_lastCapture.rssiDbm));
    if (pos < 0) {
        return false;
    }
    for (uint8_t i = 0; i < _lastCapture.len && static_cast<size_t>(pos + 4) < sizeof(text); ++i) {
        const int n = snprintf(text + pos, sizeof(text) - static_cast<size_t>(pos), " %02X", _lastCapture.data[i]);
        if (n <= 0) {
            break;
        }
        pos += n;
    }
    if (static_cast<size_t>(pos + 2) < sizeof(text)) {
        text[pos++] = '\n';
        text[pos] = '\0';
    }

    if (!_storage.writeTextFile(target, pathBuf, text, false)) {
        return false;
    }
    if (outPath != nullptr && outPathLen > 0) {
        snprintf(outPath, outPathLen, "%s", pathBuf);
    }
    return true;
}

void SubGhzModule::update() {
    if (!_enabled || !_initialized || !_drv.isConnected() || _mode == Mode::IDLE) {
        return;
    }

    const uint32_t now = currentMillis();
    if (_mode == Mode::SWEEP) {
        if ((now - _lastStepMs) < SUBGHZ_SWEEP_STEP_MS) {
            return;
        }
        _lastStepMs = now;
        const float rssi = _drv.getRssiDbm();
        _sweepRssi[_sweepIdx] = rssi;
        if (rssi >= _peakRssiDbm) {
            _peakRssiDbm = rssi;
            _peakFreqHz = kSweepFreqsHz[_sweepIdx];
        }
        _sweepIdx = (_sweepIdx + 1u) % SWEEP_POINTS;
        _drv.standby();
        _drv.setFrequencyHz(kSweepFreqsHz[_sweepIdx]);
        _drv.startReceive();
        return;
    }

    if (_mode == Mode::RX_OOK) {
        if (_drv.availablePacketLength() > 0) {
            SubGhzPacketRecord rec{};
            size_t got = 0;
            if (_drv.readPacket(rec.data, sizeof(rec.data), &got, &rec.rssiDbm, &rec.lqi) && got > 0) {
                rec.frequencyHz = _freqHz;
                rec.len = static_cast<uint8_t>(got);
                _lastCapture = rec;
                _hasCapture = true;
                _rxCount++;
            }
            _drv.startReceive();
        }
        return;
    }

    if (_mode == Mode::TX_REPLAY && (now - _lastStepMs) >= SUBGHZ_TX_DONE_MS) {
        stopRadio();
    }
}

ModuleStatus SubGhzModule::status() const {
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
        snprintf(st.summary, sizeof(st.summary), "CC1101 not detected");
    } else if (_mode == Mode::SWEEP) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "Sweep peak:%.2fM %.0fdBm",
                 static_cast<double>(_peakFreqHz) / 1000000.0, static_cast<double>(_peakRssiDbm));
    } else if (_mode == Mode::RX_OOK) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "OOK RX %.2fM pkt:%lu",
                 static_cast<double>(_freqHz) / 1000000.0, static_cast<unsigned long>(_rxCount));
    } else if (_mode == Mode::TX_REPLAY) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "OOK TX Replay %.2fM",
                 static_cast<double>(_lastCapture.frequencyHz) / 1000000.0);
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready %.2fM rx:%lu",
                 static_cast<double>(_freqHz) / 1000000.0, static_cast<unsigned long>(_rxCount));
    }
    return st;
}

size_t SubGhzModule::actionCount() const {
    return 4;
}

const char* SubGhzModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return "Freq Sweep";
        case 1:
            return "OOK RX";
        case 2:
            return "Replay Last";
        case 3:
            return "Stop RF";
        default:
            return "";
    }
}

bool SubGhzModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            ok = startRssiSweep();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Sub-GHz RSSI sweep started" : "CC1101 not connected");
            }
            return ok;
        case 1:
            ok = startOokRx(_freqHz);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, ok ? "OOK RX at %.2f MHz" : "OOK RX failed",
                         static_cast<double>(_freqHz) / 1000000.0);
            }
            return ok;
        case 2:
            ok = replayLastCapture();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Replayed last OOK frame" : "No OOK capture to replay");
            }
            return ok;
        case 3:
            stopRadio();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "CC1101 standby");
            }
            return true;
        default:
            return false;
    }
}

bool SubGhzModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "sweep") == 0) {
        return triggerAction(0, outMsg, outLen);
    }
    if (strcmp(cmd, "rx") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strcmp(cmd, "replay") == 0 || strcmp(cmd, "tx") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "stop") == 0) {
        return triggerAction(3, outMsg, outLen);
    }
    if (strncmp(cmd, "freq ", 5) == 0) {
        const double mhz = atof(cmd + 5);
        if (mhz < 300.0 || mhz > 928.0) {
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Freq out of ISM range (300-928 MHz)");
            }
            return false;
        }
        _freqHz = static_cast<uint32_t>(mhz * 1000000.0);
        const bool ok = _drv.setFrequencyHz(_freqHz);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "CC1101 freq %.2f MHz" : "Freq set failed", mhz);
        }
        return ok;
    }
    if (strcmp(cmd, "save") == 0) {
        char path[64] = {};
        const bool ok = saveLastCapture(path, sizeof(path));
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Saved %.48s" : "Save failed (no capture/storage)", path);
        }
        return ok;
    }
    if (strcmp(cmd, "list") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Freq:%.2fM Peak:%.2fM (%.0fdBm) Cap:%s",
                     static_cast<double>(_freqHz) / 1000000.0, static_cast<double>(_peakFreqHz) / 1000000.0,
                     static_cast<double>(_peakRssiDbm), _hasCapture ? "YES" : "NO");
        }
        return true;
    }
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: sweep|rx|replay|freq <mhz>|save|list|stop");
    }
    return false;
}

#else

SubGhzModule::SubGhzModule(Cc1101Driver& drv, StorageDriver& storage) {
    (void)drv;
    (void)storage;
}
bool SubGhzModule::init() {
    _enabled = false;
    return false;
}
void SubGhzModule::update() {}
ModuleStatus SubGhzModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void SubGhzModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool SubGhzModule::isConnected() const { return false; }
bool SubGhzModule::isBusy() const { return false; }
size_t SubGhzModule::actionCount() const { return 0; }
const char* SubGhzModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool SubGhzModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Sub-GHz disabled");
    }
    return false;
}
bool SubGhzModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Sub-GHz disabled");
    }
    return false;
}

#endif
