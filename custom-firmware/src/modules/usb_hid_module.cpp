#include "modules/usb_hid_module.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#if ENABLE_MODULE_USBHID

namespace {

bool isDuckyFile(const char* name) {
    if (name == nullptr) {
        return false;
    }
    const size_t len = strlen(name);
    if (len >= 4) {
        const char* ext = name + len - 4;
        if (tolower(static_cast<unsigned char>(ext[0])) == '.' && tolower(static_cast<unsigned char>(ext[1])) == 't' &&
            tolower(static_cast<unsigned char>(ext[2])) == 'x' && tolower(static_cast<unsigned char>(ext[3])) == 't') {
            return true;
        }
    }
    if (len >= 3) {
        const char* ext = name + len - 3;
        if (tolower(static_cast<unsigned char>(ext[0])) == '.' && tolower(static_cast<unsigned char>(ext[1])) == 'd' &&
            tolower(static_cast<unsigned char>(ext[2])) == 's') {
            return true;
        }
    }
    return false;
}

const char kBuiltInSampleDucky[] =
    "REM BOBO-S3 DuckyScript Sample\n"
    "DEFAULT_DELAY 25\n"
    "DELAY 150\n"
    "STRING BOBO-S3 USB HID Active\n"
    "ENTER\n";

}  // namespace

UsbHidModule::UsbHidModule(UsbHidDriver& drv, StorageDriver& storage) : _drv(drv), _storage(storage) {}

bool UsbHidModule::init() {
    _initialized = true;
    scanScripts();
    if (!_drv.isHidSupported() && !_drv.isConnected()) {
        _lastError = -1;
        return false;
    }
    _lastError = 0;
    return true;
}

void UsbHidModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        abort();
    }
}

bool UsbHidModule::isConnected() const {
    return _drv.isHidSupported() || _drv.isConnected();
}

bool UsbHidModule::isBusy() const {
    return _drv.isRunning();
}

size_t UsbHidModule::scanScripts() {
    _scriptCount = 0;
    const StorageTarget targets[2] = {StorageTarget::SD, StorageTarget::LITTLEFS};
    for (size_t t = 0; t < 2; ++t) {
        const StorageTarget target = targets[t];
        if ((target == StorageTarget::SD && !_storage.isSdMounted()) ||
            (target == StorageTarget::LITTLEFS && !_storage.isLittleFsMounted())) {
            continue;
        }
        std::vector<StorageEntry> entries;
        if (!_storage.listDir(target, "/ducky", entries, MAX_SCRIPTS)) {
            continue;
        }
        for (size_t i = 0; i < entries.size() && _scriptCount < MAX_SCRIPTS; ++i) {
            if (!entries[i].isDir && isDuckyFile(entries[i].name)) {
                snprintf(_scripts[_scriptCount], sizeof(_scripts[_scriptCount]), "/ducky/%.84s", entries[i].name);
                _scriptTargets[_scriptCount] = target;
                _scriptCount++;
            }
        }
    }
    if (_selectedScript >= _scriptCount) {
        _selectedScript = 0;
    }
    return _scriptCount;
}

bool UsbHidModule::runSampleScript() {
    snprintf(_lastScriptName, sizeof(_lastScriptName), "built-in-sample");
    return runScriptText(kBuiltInSampleDucky);
}

bool UsbHidModule::runScriptFile(const char* path) {
    if (!_enabled || !isConnected() || path == nullptr || path[0] == '\0' || !_storage.isConnected()) {
        return false;
    }
    std::string scriptText;
    bool loaded = false;
    if (_storage.isSdMounted() && _storage.exists(StorageTarget::SD, path)) {
        loaded = _storage.readTextFile(StorageTarget::SD, path, scriptText, 32768);
    } else if (_storage.isLittleFsMounted() && _storage.exists(StorageTarget::LITTLEFS, path)) {
        loaded = _storage.readTextFile(StorageTarget::LITTLEFS, path, scriptText, 32768);
    }
    if (!loaded || scriptText.empty()) {
        return false;
    }
    const char* base = strrchr(path, '/');
    snprintf(_lastScriptName, sizeof(_lastScriptName), "%s", (base != nullptr) ? (base + 1) : path);
    return runScriptText(scriptText.c_str());
}

bool UsbHidModule::runScriptText(const char* scriptText) {
    if (!_enabled || !isConnected() || scriptText == nullptr || scriptText[0] == '\0') {
        return false;
    }
    if (!_drv.isConnected() && !_drv.startUsb()) {
        _lastError = -2;
        return false;
    }
    if (!_drv.startScript(scriptText)) {
        _lastError = -3;
        return false;
    }
    _wasRunning = true;
    _lastError = 0;
    return true;
}

void UsbHidModule::abort() {
    _drv.abortScript();
    _wasRunning = false;
}

void UsbHidModule::update() {
    if (!_enabled || !_initialized) {
        return;
    }
    const bool running = _drv.isRunning();
    if (_wasRunning && !running) {
        if (_drv.runState() == DuckyRunState::DONE) {
            _runsCompleted++;
        }
        _wasRunning = false;
    }
}

ModuleStatus UsbHidModule::status() const {
    ModuleStatus st;
    st.connected = isConnected();
    st.enabled = _enabled;
    st.active = isBusy();
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!st.connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "USB OTG HID unsupported");
    } else if (_drv.isRunning()) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "Running %.24s L%lu",
                 _lastScriptName[0] ? _lastScriptName : "script",
                 static_cast<unsigned long>(_drv.currentLine()));
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "%s scripts:%lu runs:%lu",
                 _drv.isConnected() ? "USB:UP" : "USB:ARMED", static_cast<unsigned long>(_scriptCount),
                 static_cast<unsigned long>(_runsCompleted));
    }
    return st;
}

size_t UsbHidModule::actionCount() const {
    return 4;
}

const char* UsbHidModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return "Run Sample";
        case 1:
            return "Run Selected";
        case 2:
            return "Scan /ducky";
        case 3:
            return "Abort Script";
        default:
            return "";
    }
}

bool UsbHidModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            ok = runSampleScript();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Running built-in Ducky sample" : "USB HID unavailable");
            }
            return ok;
        case 1:
            if (_scriptCount > 0) {
                ok = runScriptFile(_scripts[_selectedScript]);
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, ok ? "Running %.36s" : "Failed %.36s", _scripts[_selectedScript]);
                }
                return ok;
            }
            return triggerAction(0, outMsg, outLen);
        case 2: {
            const size_t n = scanScripts();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Found %lu scripts in /ducky", static_cast<unsigned long>(n));
            }
            return true;
        }
        case 3:
            abort();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "DuckyScript aborted");
            }
            return true;
        default:
            return false;
    }
}

bool UsbHidModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "run") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strncmp(cmd, "run ", 4) == 0) {
        const bool ok = runScriptFile(cmd + 4);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "DuckyScript started" : "Script load/start failed");
        }
        return ok;
    }
    if (strncmp(cmd, "exec ", 5) == 0) {
        snprintf(_lastScriptName, sizeof(_lastScriptName), "inline");
        const bool ok = runScriptText(cmd + 5);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Executing inline DuckyScript" : "Exec failed");
        }
        return ok;
    }
    if (strcmp(cmd, "scan") == 0 || strcmp(cmd, "list") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "scripts_json") == 0) {
        if (outMsg != nullptr && outLen > 2) {
            size_t pos = 0;
            pos += static_cast<size_t>(snprintf(outMsg + pos, outLen - pos, "["));
            for (size_t i = 0; i < _scriptCount && pos + 48 < outLen; ++i) {
                pos += static_cast<size_t>(snprintf(
                    outMsg + pos, outLen - pos, "%s{\"idx\":%u,\"path\":\"%.80s\",\"sd\":%s}",
                    (i > 0) ? "," : "", static_cast<unsigned>(i), _scripts[i],
                    (_scriptTargets[i] == StorageTarget::SD) ? "true" : "false"));
            }
            if (pos + 2 <= outLen) {
                snprintf(outMsg + pos, outLen - pos, "]");
            }
        }
        return true;
    }
    if (strcmp(cmd, "abort") == 0 || strcmp(cmd, "stop") == 0) {
        return triggerAction(3, outMsg, outLen);
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: run [path]|exec <script>|scan|list|abort");
    }
    return false;
}

#else

UsbHidModule::UsbHidModule(UsbHidDriver& drv, StorageDriver& storage) {
    (void)drv;
    (void)storage;
}
bool UsbHidModule::init() {
    _initialized = true;
    _enabled = false;
    return false;
}
void UsbHidModule::update() {}
ModuleStatus UsbHidModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void UsbHidModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool UsbHidModule::isConnected() const { return false; }
bool UsbHidModule::isBusy() const { return false; }
size_t UsbHidModule::actionCount() const { return 0; }
const char* UsbHidModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool UsbHidModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "USB BadUSB disabled");
    }
    return false;
}
bool UsbHidModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "USB BadUSB disabled");
    }
    return false;
}

#endif
