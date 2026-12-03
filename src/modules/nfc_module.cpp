#include "modules/nfc_module.h"

#include <stdio.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#endif

#if ENABLE_MODULE_NFC

namespace {

uint32_t currentMillis() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return millis();
#else
    return 0;
#endif
}

constexpr uint32_t NFC_POLL_INTERVAL_MS = 300;

}  // namespace

NfcModule::NfcModule(Pn532Driver& drv) : _drv(drv) {}

bool NfcModule::init() {
    _initialized = true;
    if (!_drv.isConnected()) {
        _lastError = -1;
        return false;
    }
    _lastError = 0;
    return true;
}

void NfcModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopScanning();
    }
}

bool NfcModule::isConnected() const {
    return _drv.isConnected();
}

bool NfcModule::isBusy() const {
    return _scanning;
}

void NfcModule::formatUid(const NfcTagInfo& tag) {
    size_t pos = 0;
    _uidStr[0] = '\0';
    for (uint8_t i = 0; i < tag.uidLen && i < sizeof(tag.uid); ++i) {
        const int n = snprintf(_uidStr + pos, sizeof(_uidStr) - pos, "%s%02X", (i > 0) ? ":" : "", tag.uid[i]);
        if (n <= 0 || static_cast<size_t>(n) >= sizeof(_uidStr) - pos) {
            break;
        }
        pos += static_cast<size_t>(n);
    }
}

bool NfcModule::isSameUid(const NfcTagInfo& a, const NfcTagInfo& b) const {
    if (!a.valid || !b.valid || a.uidLen != b.uidLen) {
        return false;
    }
    return memcmp(a.uid, b.uid, a.uidLen) == 0;
}

bool NfcModule::startScanning() {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    _scanning = true;
    _lastPollMs = currentMillis() - NFC_POLL_INTERVAL_MS;
    return true;
}

void NfcModule::stopScanning() {
    _scanning = false;
    if (_drv.isConnected()) {
        _drv.setPollingEnabled(false);
    }
}

bool NfcModule::pollOnce() {
    if (!_enabled || !_drv.isConnected()) {
        return false;
    }
    NfcTagInfo tag{};
    if (!_drv.readPassiveTarget(tag, 50) || !tag.valid) {
        return false;
    }
    const bool newTag = !isSameUid(tag, _lastTag);
    _lastTag = tag;
    _hasTag = true;
    formatUid(tag);
    _tagReadCount++;

    if (newTag || !_lastNdef.valid) {
        NfcNdefData ndef{};
        if (_drv.readNdefMessage(ndef) && ndef.valid) {
            _lastNdef = ndef;
        } else if (newTag) {
            _lastNdef = NfcNdefData{};
        }
    }
    return true;
}

void NfcModule::clearCache() {
    _hasTag = false;
    _lastTag = NfcTagInfo{};
    _lastNdef = NfcNdefData{};
    _uidStr[0] = '\0';
}

void NfcModule::update() {
    if (!_enabled || !_initialized || !_drv.isConnected() || !_scanning) {
        return;
    }
    const uint32_t now = currentMillis();
    if ((now - _lastPollMs) < NFC_POLL_INTERVAL_MS) {
        return;
    }
    _lastPollMs = now;
    pollOnce();
}

ModuleStatus NfcModule::status() const {
    ModuleStatus st;
    st.connected = _drv.isConnected();
    st.enabled = _enabled;
    st.active = _scanning;
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!st.connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "PN532 not detected");
    } else if (_scanning) {
        st.state = ModuleState::ACTIVE;
        if (_hasTag) {
            snprintf(st.summary, sizeof(st.summary), "TAG %.24s %.16s", _uidStr, _lastTag.typeName);
        } else {
            snprintf(st.summary, sizeof(st.summary), "Polling ISO14443A...");
        }
    } else {
        st.state = ModuleState::READY;
        if (_hasTag) {
            snprintf(st.summary, sizeof(st.summary), "Last %.24s (%lu)", _uidStr,
                     static_cast<unsigned long>(_tagReadCount));
        } else {
            const Pn532FirmwareInfo fw = _drv.firmwareInfo();
            snprintf(st.summary, sizeof(st.summary), "PN532 v%u.%u ready", static_cast<unsigned>(fw.version),
                     static_cast<unsigned>(fw.revision));
        }
    }
    return st;
}

size_t NfcModule::actionCount() const {
    return 4;
}

const char* NfcModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return _scanning ? "Stop Scan" : "Read Tag/NDEF";
        case 1:
            return "Probe Once";
        case 2:
            return "Read NDEF";
        case 3:
            return "Clear Cache";
        default:
            return "";
    }
}

bool NfcModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    switch (idx) {
        case 0:
            if (_scanning) {
                stopScanning();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "NFC scan stopped");
                }
                return true;
            }
            if (startScanning()) {
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "NFC polling started");
                }
                return true;
            }
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "PN532 not connected");
            }
            return false;
        case 1: {
            const bool found = pollOnce();
            if (outMsg != nullptr && outLen > 0) {
                if (found) {
                    snprintf(outMsg, outLen, "UID %.24s (%.18s)", _uidStr, _lastTag.typeName);
                } else {
                    snprintf(outMsg, outLen, "%s", _drv.isConnected() ? "No tag in field" : "PN532 not connected");
                }
            }
            return found;
        }
        case 2: {
            if (!_drv.isConnected()) {
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "PN532 not connected");
                }
                return false;
            }
            NfcNdefData ndef{};
            if (_drv.readNdefMessage(ndef) && ndef.valid) {
                _lastNdef = ndef;
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "NDEF[%.8s]: %.40s", ndef.recordType, ndef.text);
                }
                return true;
            }
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "No NDEF record found");
            }
            return false;
        }
        case 3:
            clearCache();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "NFC cache cleared");
            }
            return true;
        default:
            return false;
    }
}

bool NfcModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "scan") == 0) {
        const bool ok = startScanning();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "NFC polling active" : "PN532 not connected");
        }
        return ok;
    }
    if (strcmp(cmd, "stop") == 0) {
        stopScanning();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "NFC polling stopped");
        }
        return true;
    }
    if (strcmp(cmd, "read") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strcmp(cmd, "ndef") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "info") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            if (_hasTag) {
                snprintf(outMsg, outLen, "UID:%.24s ATQA:%04X SAK:%02X %.16s", _uidStr,
                         static_cast<unsigned>(_lastTag.atqa), static_cast<unsigned>(_lastTag.sak),
                         _lastTag.typeName);
            } else {
                const Pn532FirmwareInfo fw = _drv.firmwareInfo();
                snprintf(outMsg, outLen, "PN532 IC:%02X v%u.%u", static_cast<unsigned>(fw.ic),
                         static_cast<unsigned>(fw.version), static_cast<unsigned>(fw.revision));
            }
        }
        return true;
    }
    if (strcmp(cmd, "clear") == 0) {
        return triggerAction(3, outMsg, outLen);
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: scan|stop|read|ndef|info|clear");
    }
    return false;
}

#else

NfcModule::NfcModule(Pn532Driver& drv) { (void)drv; }
bool NfcModule::init() {
    _initialized = true;
    _enabled = false;
    return false;
}
void NfcModule::update() {}
ModuleStatus NfcModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void NfcModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool NfcModule::isConnected() const { return false; }
bool NfcModule::isBusy() const { return false; }
size_t NfcModule::actionCount() const { return 0; }
const char* NfcModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool NfcModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "NFC disabled");
    }
    return false;
}
bool NfcModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "NFC disabled");
    }
    return false;
}

#endif
