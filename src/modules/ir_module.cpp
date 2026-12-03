#include "modules/ir_module.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#endif

#if ENABLE_MODULE_IR

namespace {

uint32_t currentMillis() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return millis();
#else
    return 0;
#endif
}

bool endsWithIgnoreCase(const char* str, const char* suffix) {
    if (str == nullptr || suffix == nullptr) {
        return false;
    }
    const size_t sl = strlen(str);
    const size_t xl = strlen(suffix);
    if (sl < xl) {
        return false;
    }
    for (size_t i = 0; i < xl; ++i) {
        if (tolower(static_cast<unsigned char>(str[sl - xl + i])) !=
            tolower(static_cast<unsigned char>(suffix[i]))) {
            return false;
        }
    }
    return true;
}

struct UniversalIrPreset {
    const char* protocol;
    uint32_t address;
    uint32_t command;
};

const UniversalIrPreset kTvPowerPresets[] = {
    {"Samsung32", 0x07, 0x02},
    {"NEC", 0x04, 0x08},
    {"NECext", 0x20DF, 0x10EF},
    {"Sony", 0x01, 0x15},
    {"RC5", 0x00, 0x0C},
    {"RC6", 0x00, 0x0C},
};

constexpr size_t kTvPresetCount = sizeof(kTvPowerPresets) / sizeof(kTvPowerPresets[0]);
constexpr uint32_t IR_BLAST_STEP_MS = 140;

}  // namespace

IrModule::IrModule(IrDriver& drv, StorageDriver& storage) : _drv(drv), _storage(storage) {}

bool IrModule::init() {
    _initialized = true;
    scanIrFiles();
    if (!_drv.isConnected()) {
        _lastError = -1;
        return false;
    }
    _lastError = 0;
    return true;
}

void IrModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopRxCapture();
        _blastActive = false;
    }
}

bool IrModule::isConnected() const {
    return _drv.isConnected();
}

bool IrModule::isBusy() const {
    return _rxActive || _blastActive;
}

size_t IrModule::scanIrFiles() {
    _fileCount = 0;
    const StorageTarget targets[2] = {StorageTarget::SD, StorageTarget::LITTLEFS};
    for (size_t t = 0; t < 2; ++t) {
        const StorageTarget target = targets[t];
        if ((target == StorageTarget::SD && !_storage.isSdMounted()) ||
            (target == StorageTarget::LITTLEFS && !_storage.isLittleFsMounted())) {
            continue;
        }
        std::vector<StorageEntry> entries;
        if (!_storage.listDir(target, "/ir", entries, MAX_IR_FILES)) {
            continue;
        }
        for (size_t i = 0; i < entries.size() && _fileCount < MAX_IR_FILES; ++i) {
            if (!entries[i].isDir && endsWithIgnoreCase(entries[i].name, ".ir")) {
                snprintf(_files[_fileCount], sizeof(_files[_fileCount]), "/ir/%.90s", entries[i].name);
                _fileTargets[_fileCount] = target;
                _fileCount++;
            } else if (entries[i].isDir && strcmp(entries[i].name, ".") != 0 && strcmp(entries[i].name, "..") != 0) {
                char subDir[96] = {};
                snprintf(subDir, sizeof(subDir), "/ir/%.88s", entries[i].name);
                std::vector<StorageEntry> subEntries;
                if (_storage.listDir(target, subDir, subEntries, 8)) {
                    for (size_t j = 0; j < subEntries.size() && _fileCount < MAX_IR_FILES; ++j) {
                        if (!subEntries[j].isDir && endsWithIgnoreCase(subEntries[j].name, ".ir")) {
                            snprintf(_files[_fileCount], sizeof(_files[_fileCount]), "%.48s/%.44s", subDir,
                                     subEntries[j].name);
                            _fileTargets[_fileCount] = target;
                            _fileCount++;
                        }
                    }
                }
            }
        }
    }
    if (_selectedFile >= _fileCount) {
        _selectedFile = 0;
    }
    return _fileCount;
}

bool IrModule::loadIrFile(const char* path) {
    if (path == nullptr || path[0] == '\0' || !_storage.isConnected()) {
        return false;
    }

    struct ParseCtx {
        FlipperIrStreamParser parser;
        IrSignal* signals;
        size_t* count;
        size_t maxSignals;
    };

    _signalCount = 0;
    _selectedSignal = 0;
    ParseCtx ctx{};
    ctx.parser.reset();
    ctx.signals = _signals;
    ctx.count = &_signalCount;
    ctx.maxSignals = MAX_SIGNALS;

    auto lineCb = [](const char* line, void* rawCtx) -> bool {
        ParseCtx* c = static_cast<ParseCtx*>(rawCtx);
        IrSignal completed{};
        if (c->parser.feedLine(line, completed)) {
            if (*c->count < c->maxSignals) {
                c->signals[(*c->count)++] = completed;
            }
            if (*c->count >= c->maxSignals) {
                return false;
            }
        }
        return true;
    };

    StorageTarget target = _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
    if (_storage.isSdMounted() && _storage.exists(StorageTarget::SD, path)) {
        target = StorageTarget::SD;
    } else if (_storage.isLittleFsMounted() && _storage.exists(StorageTarget::LITTLEFS, path)) {
        target = StorageTarget::LITTLEFS;
    } else {
        return false;
    }

    if (!_storage.streamLines(target, path, lineCb, &ctx)) {
        return false;
    }

    IrSignal tail{};
    if (_signalCount < MAX_SIGNALS && ctx.parser.flush(tail)) {
        _signals[_signalCount++] = tail;
    }
    return _signalCount > 0;
}

bool IrModule::startRxCapture() {
    if (!_enabled || !_drv.hasRx()) {
        return false;
    }
    _blastActive = false;
    _drv.clearReceivedSignals();
    _rxActive = true;
    return true;
}

void IrModule::stopRxCapture() {
    _rxActive = false;
}

bool IrModule::replaySignal(size_t index) {
    if (!_enabled || !_drv.hasTx()) {
        return false;
    }
    if (_signalCount > 0 && index < _signalCount) {
        const bool ok = _drv.transmitSignal(_signals[index], 0);
        if (ok) {
            _txCount++;
        }
        return ok;
    }
    if (_capturedCount > 0 && index < _capturedCount) {
        const bool ok = _drv.transmitSignal(_captured[index], 0);
        if (ok) {
            _txCount++;
        }
        return ok;
    }
    // Fallback to built-in Samsung TV Power toggle when no file/capture loaded
    const bool ok = _drv.transmitProtocol("NEC", 0x04, 0x08, 0);
    if (ok) {
        _txCount++;
    }
    return ok;
}

bool IrModule::startUniversalPowerBlast() {
    if (!_enabled || !_drv.hasTx()) {
        return false;
    }
    _rxActive = false;
    _blastStep = 0;
    _blastActive = true;
    _lastBlastMs = currentMillis() - IR_BLAST_STEP_MS;
    return true;
}

bool IrModule::saveCapturedSignals(char* outPath, size_t outPathLen) {
    if (_capturedCount == 0 || !_storage.isConnected()) {
        return false;
    }
    const StorageTarget target = _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
    _storage.mkdir(target, "/ir");

    char pathBuf[64] = {};
    snprintf(pathBuf, sizeof(pathBuf), "/ir/cap_%lu.ir", static_cast<unsigned long>(currentMillis()));

    std::string out = "Filetype: IR signals file\nVersion: 1\n";
    char line[160] = {};
    for (size_t i = 0; i < _capturedCount; ++i) {
        const IrSignal& sig = _captured[i];
        out += "#\n";
        snprintf(line, sizeof(line), "name: %s\n", sig.name[0] ? sig.name : "Captured");
        out += line;
        if (sig.isRaw) {
            snprintf(line, sizeof(line), "type: raw\nfrequency: %lu\nduty_cycle: 0.330000\ndata:",
                     static_cast<unsigned long>(sig.frequencyHz));
            out += line;
            for (size_t j = 0; j < sig.rawUs.size(); ++j) {
                snprintf(line, sizeof(line), " %u", static_cast<unsigned>(sig.rawUs[j]));
                out += line;
            }
            out += "\n";
        } else {
            snprintf(line, sizeof(line),
                     "type: parsed\nprotocol: %s\naddress: %02lX %02lX 00 00\ncommand: %02lX %02lX 00 00\n",
                     sig.protocolName[0] ? sig.protocolName : "NEC",
                     static_cast<unsigned long>(sig.address & 0xFFu),
                     static_cast<unsigned long>((sig.address >> 8u) & 0xFFu),
                     static_cast<unsigned long>(sig.command & 0xFFu),
                     static_cast<unsigned long>((sig.command >> 8u) & 0xFFu));
            out += line;
        }
    }

    if (!_storage.writeTextFile(target, pathBuf, out.c_str(), false)) {
        return false;
    }
    if (outPath != nullptr && outPathLen > 0) {
        snprintf(outPath, outPathLen, "%s", pathBuf);
    }
    scanIrFiles();
    return true;
}

void IrModule::update() {
    if (!_enabled || !_initialized || !_drv.isConnected()) {
        return;
    }

    if (_rxActive) {
        IrSignal sig{};
        while (_drv.hasReceivedSignal() && _drv.popReceivedSignal(sig)) {
            if (_capturedCount < MAX_SIGNALS) {
                _captured[_capturedCount++] = sig;
            } else {
                for (size_t i = 1; i < MAX_SIGNALS; ++i) {
                    _captured[i - 1u] = _captured[i];
                }
                _captured[MAX_SIGNALS - 1u] = sig;
            }
        }
    }

    if (_blastActive) {
        const uint32_t now = currentMillis();
        if ((now - _lastBlastMs) >= IR_BLAST_STEP_MS) {
            _lastBlastMs = now;
            if (_blastStep >= kTvPresetCount) {
                _blastActive = false;
            } else {
                const UniversalIrPreset& p = kTvPowerPresets[_blastStep++];
                if (_drv.transmitProtocol(p.protocol, p.address, p.command, 0)) {
                    _txCount++;
                }
                if (_blastStep >= kTvPresetCount) {
                    _blastActive = false;
                }
            }
        }
    }
}

ModuleStatus IrModule::status() const {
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
        snprintf(st.summary, sizeof(st.summary), "IR RX/TX pins unassigned");
    } else if (_rxActive) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "IR RX cap:%lu", static_cast<unsigned long>(_capturedCount));
    } else if (_blastActive) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "TV Power Blast %u/%u", static_cast<unsigned>(_blastStep),
                 static_cast<unsigned>(kTvPresetCount));
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready files:%lu cap:%lu tx:%lu",
                 static_cast<unsigned long>(_fileCount), static_cast<unsigned long>(_capturedCount),
                 static_cast<unsigned long>(_txCount));
    }
    return st;
}

size_t IrModule::actionCount() const {
    return 4;
}

const char* IrModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return _rxActive ? "Stop Capture" : "IR Capture";
        case 1:
            return "Replay Signal";
        case 2:
            return "TV Power Blast";
        case 3:
            return "Scan .ir Files";
        default:
            return "";
    }
}

bool IrModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            if (_rxActive) {
                stopRxCapture();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "IR capture stopped (%lu saved)",
                             static_cast<unsigned long>(_capturedCount));
                }
                return true;
            }
            ok = startRxCapture();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "IR RX listening" : "IR RX unavailable");
            }
            return ok;
        case 1:
            ok = replaySignal(_selectedSignal);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "IR signal transmitted" : "IR TX failed");
            }
            return ok;
        case 2:
            ok = startUniversalPowerBlast();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Universal TV power blast running" : "IR TX unavailable");
            }
            return ok;
        case 3: {
            const size_t n = scanIrFiles();
            if (n > 0) {
                loadIrFile(_files[0]);
            }
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Found %lu .ir files, %lu signals", static_cast<unsigned long>(n),
                         static_cast<unsigned long>(_signalCount));
            }
            return true;
        }
        default:
            return false;
    }
}

bool IrModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "rx") == 0) {
        const bool ok = startRxCapture();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "IR RX capture started" : "IR RX failed");
        }
        return ok;
    }
    if (strcmp(cmd, "rx stop") == 0 || strcmp(cmd, "stop") == 0) {
        stopRxCapture();
        _blastActive = false;
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "IR stopped");
        }
        return true;
    }
    if (strcmp(cmd, "tx") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strncmp(cmd, "tx ", 3) == 0) {
        const int idx = atoi(cmd + 3);
        const bool ok = (idx >= 0) && replaySignal(static_cast<size_t>(idx));
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Transmitted IR #%d" : "IR TX failed", idx);
        }
        return ok;
    }
    if (strcmp(cmd, "blast") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "scan") == 0 || strcmp(cmd, "list") == 0) {
        return triggerAction(3, outMsg, outLen);
    }
    if (strncmp(cmd, "load ", 5) == 0) {
        const bool ok = loadIrFile(cmd + 5);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Loaded %lu IR signals" : "Failed loading .ir file",
                     static_cast<unsigned long>(_signalCount));
        }
        return ok;
    }
    if (strcmp(cmd, "save") == 0) {
        char path[64] = {};
        const bool ok = saveCapturedSignals(path, sizeof(path));
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Saved %.48s" : "Nothing captured or no storage", path);
        }
        return ok;
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: rx|stop|tx [idx]|blast|scan|load <path>|save");
    }
    return false;
}

#else

IrModule::IrModule(IrDriver& drv, StorageDriver& storage) {
    (void)drv;
    (void)storage;
}
bool IrModule::init() {
    _initialized = true;
    _enabled = false;
    return false;
}
void IrModule::update() {}
ModuleStatus IrModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void IrModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool IrModule::isConnected() const { return false; }
bool IrModule::isBusy() const { return false; }
size_t IrModule::actionCount() const { return 0; }
const char* IrModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool IrModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Infrared disabled");
    }
    return false;
}
bool IrModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Infrared disabled");
    }
    return false;
}

#endif
