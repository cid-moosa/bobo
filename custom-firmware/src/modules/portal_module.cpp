#include "modules/portal_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#if ENABLE_MODULE_PORTAL

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#endif

namespace {

void copyTrunc(char* dst, size_t dstLen, const char* src) {
    if (dst == nullptr || dstLen == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dstLen, "%s", src);
}

#if !defined(UNIT_TEST) && defined(ARDUINO)
bool hasHtmlExtension(const char* name) {
    if (name == nullptr) {
        return false;
    }
    const size_t len = strlen(name);
    if (len >= 5 && strcasecmp(name + len - 5, ".html") == 0) {
        return true;
    }
    if (len >= 4 && strcasecmp(name + len - 4, ".htm") == 0) {
        return true;
    }
    return false;
}

const char kDefaultPortalHtml[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Network Sign-In</title>
<style>
body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;display:flex;align-items:center;justify-content:center;min-height:100vh}
.card{width:92%;max-width:360px;background:#1e293b;border:1px solid #334155;border-radius:12px;padding:24px;box-sizing:border-box}
h1{margin:0 0 8px;font-size:1.25rem}
p{margin:0 0 18px;font-size:.9rem;color:#94a3b8}
input{width:100%;box-sizing:border-box;padding:10px 12px;margin-bottom:12px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#f8fafc}
button{width:100%;padding:10px;border:0;border-radius:8px;background:#38bdf8;color:#0f172a;font-weight:700;cursor:pointer}
</style>
</head>
<body>
<div class="card">
<h1>Wi-Fi Access Verification</h1>
<p>Sign in to continue network access.</p>
<form method="POST" action="/login">
<label for="u" style="display:block;font-size:.8rem;color:#94a3b8;margin-bottom:4px">Email or Username</label>
<input id="u" type="text" name="username" required>
<label for="p" style="display:block;font-size:.8rem;color:#94a3b8;margin-bottom:4px">Password</label>
<input id="p" type="password" name="password" required>
<button type="submit">Continue</button>
</form>
</div>
</body>
</html>)HTML";

const char kSubmittedHtml[] PROGMEM =
    "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Verified</title></head>"
    "<body style='font-family:sans-serif;background:#0f172a;color:#e2e8f0;text-align:center;padding:40px'>"
    "<h2>Verification Submitted</h2><p>You may now close this window.</p></body></html>";
#endif

}  // namespace

struct PortalModule::Impl {
    std::string cachedHtml;
    StorageTarget templateTarget = StorageTarget::LITTLEFS;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    uint8_t channel = 6;
    DNSServer dns;
    AsyncWebServer* server = nullptr;
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    static constexpr size_t PENDING_CAP = 8;
    PortalCaptureRecord pending[PENDING_CAP] = {};
    size_t pendingHead = 0;
    size_t pendingTail = 0;
    size_t pendingCount = 0;
#endif
};

PortalModule::PortalModule(StorageDriver& storage) : _storage(storage) {
    _impl = new Impl();
}

PortalModule::~PortalModule() {
    stopPortal();
    delete _impl;
    _impl = nullptr;
}

bool PortalModule::init() {
    if (_impl == nullptr) {
        _impl = new Impl();
    }
    refreshTemplates();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _connected = true;
#else
    _connected = false;
#endif
    _initialized = true;
    return _connected;
}

void PortalModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopPortal();
    }
}

bool PortalModule::isConnected() const {
    return _connected;
}

bool PortalModule::isBusy() const {
    return _active;
}

size_t PortalModule::refreshTemplates() {
    _templateCount = 0;
    const StorageTarget targets[2] = {StorageTarget::SD, StorageTarget::LITTLEFS};
#if !defined(UNIT_TEST) && defined(ARDUINO)
    for (size_t t = 0; t < 2; ++t) {
        const StorageTarget target = targets[t];
        if ((target == StorageTarget::SD && !_storage.isSdMounted()) ||
            (target == StorageTarget::LITTLEFS && !_storage.isLittleFsMounted())) {
            continue;
        }
        std::vector<StorageEntry> entries;
        if (!_storage.listDir(target, "/portals", entries, MAX_TEMPLATES)) {
            continue;
        }
        for (size_t i = 0; i < entries.size() && _templateCount < MAX_TEMPLATES; ++i) {
            if (!entries[i].isDir && hasHtmlExtension(entries[i].name)) {
                snprintf(_templates[_templateCount], sizeof(_templates[_templateCount]), "/portals/%.54s",
                         entries[i].name);
                _templateCount++;
            }
        }
    }
#else
    (void)targets;
#endif
    if (_selectedTemplate >= _templateCount) {
        _selectedTemplate = 0;
    }
    return _templateCount;
}

bool PortalModule::selectTemplate(size_t index) {
    if (_templateCount == 0 || index >= _templateCount || _impl == nullptr) {
        return false;
    }
    _selectedTemplate = index;
    _impl->cachedHtml.clear();
    if (_storage.isSdMounted() &&
        _storage.readTextFile(StorageTarget::SD, _templates[_selectedTemplate], _impl->cachedHtml, 32768)) {
        _impl->templateTarget = StorageTarget::SD;
        return true;
    }
    if (_storage.isLittleFsMounted() &&
        _storage.readTextFile(StorageTarget::LITTLEFS, _templates[_selectedTemplate], _impl->cachedHtml, 32768)) {
        _impl->templateTarget = StorageTarget::LITTLEFS;
        return true;
    }
    _impl->cachedHtml.clear();
    return false;
}

bool PortalModule::startPortal(const char* ssid) {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    stopPortal();

    if (ssid != nullptr && ssid[0] != '\0') {
        copyTrunc(_ssid, sizeof(_ssid), ssid);
    }

    if (_templateCount > 0) {
        selectTemplate(_selectedTemplate);
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (WiFi.getMode() == WIFI_STA) {
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_AP);
    }
    const IPAddress apIp(192, 168, 4, 1);
    const IPAddress netMask(255, 255, 255, 0);
    WiFi.softAPConfig(apIp, apIp, netMask);
    if (!WiFi.softAP(_ssid, nullptr, _impl->channel)) {
        _lastError = -1;
        return false;
    }

    _impl->dns.setErrorReplyCode(DNSReplyCode::NoError);
    _impl->dns.start(53, "*", apIp);

    _impl->server = new AsyncWebServer(80);
    if (_impl->server == nullptr) {
        _impl->dns.stop();
        _lastError = -2;
        return false;
    }

    auto servePortal = [this](AsyncWebServerRequest* request) {
        _hitCount++;
        if (_impl != nullptr && !_impl->cachedHtml.empty()) {
            request->send(200, "text/html", _impl->cachedHtml.c_str());
        } else {
            request->send(200, "text/html", reinterpret_cast<const uint8_t*>(kDefaultPortalHtml),
                          sizeof(kDefaultPortalHtml) - 1u);
        }
    };

    auto handleSubmit = [this](AsyncWebServerRequest* request) {
        PortalCaptureRecord rec{};
        rec.timestampMs = millis();
        if (request->client() != nullptr) {
            const IPAddress ip = request->client()->remoteIP();
            snprintf(rec.clientIp, sizeof(rec.clientIp), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        }
        size_t pos = 0;
        const size_t nParams = request->params();
        for (size_t i = 0; i < nParams; ++i) {
            const AsyncWebParameter* p = request->getParam(i);
            if (p == nullptr) {
                continue;
            }
            const int n = snprintf(rec.fields + pos, sizeof(rec.fields) - pos, "%s%s=%s",
                                   (pos > 0) ? "&" : "", p->name().c_str(), p->value().c_str());
            if (n <= 0 || static_cast<size_t>(n) >= sizeof(rec.fields) - pos) {
                pos = sizeof(rec.fields) - 1u;
                break;
            }
            pos += static_cast<size_t>(n);
        }

        if (_impl != nullptr && rec.fields[0] != '\0') {
            portENTER_CRITICAL(&_impl->lock);
            if (_impl->pendingCount < Impl::PENDING_CAP) {
                _impl->pending[_impl->pendingHead] = rec;
                _impl->pendingHead = (_impl->pendingHead + 1u) % Impl::PENDING_CAP;
                _impl->pendingCount++;
            }
            portEXIT_CRITICAL(&_impl->lock);
        }
        request->send(200, "text/html", reinterpret_cast<const uint8_t*>(kSubmittedHtml),
                      sizeof(kSubmittedHtml) - 1u);
    };

    _impl->server->on("/", HTTP_GET, servePortal);
    _impl->server->on("/generate_204", HTTP_GET, servePortal);
    _impl->server->on("/hotspot-detect.html", HTTP_GET, servePortal);
    _impl->server->on("/ncsi.txt", HTTP_GET, servePortal);
    _impl->server->on("/connecttest.txt", HTTP_GET, servePortal);
    _impl->server->on("/fwlink", HTTP_GET, servePortal);
    _impl->server->on("/login", HTTP_POST, handleSubmit);
    _impl->server->on("/post", HTTP_POST, handleSubmit);
    _impl->server->on("/submit", HTTP_POST, handleSubmit);
    _impl->server->onNotFound(servePortal);
    _impl->server->begin();

    _active = true;
    return true;
#else
    return false;
#endif
}

void PortalModule::stopPortal() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl != nullptr) {
        _impl->dns.stop();
        if (_impl->server != nullptr) {
            _impl->server->end();
            delete _impl->server;
            _impl->server = nullptr;
        }
    }
    if (_active) {
        WiFi.softAPdisconnect(true);
    }
#endif
    _active = false;
}

void PortalModule::flushPendingCaptures() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr) {
        return;
    }
    for (size_t drained = 0; drained < Impl::PENDING_CAP; ++drained) {
        PortalCaptureRecord rec{};
        bool hasOne = false;
        portENTER_CRITICAL(&_impl->lock);
        if (_impl->pendingCount > 0) {
            rec = _impl->pending[_impl->pendingTail];
            _impl->pendingTail = (_impl->pendingTail + 1u) % Impl::PENDING_CAP;
            _impl->pendingCount--;
            hasOne = true;
        }
        portEXIT_CRITICAL(&_impl->lock);
        if (!hasOne) {
            break;
        }

        if (_captureCount < MAX_CAPTURES) {
            _captures[_captureCount++] = rec;
        } else {
            memmove(&_captures[0], &_captures[1], (MAX_CAPTURES - 1u) * sizeof(PortalCaptureRecord));
            _captures[MAX_CAPTURES - 1u] = rec;
        }
        _totalCaptures++;

        if (_storage.isConnected()) {
            const StorageTarget target = _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
            _storage.mkdir(target, "/portals");
            char line[192] = {};
            snprintf(line, sizeof(line), "[%lu] %s %s\n", static_cast<unsigned long>(rec.timestampMs), rec.clientIp,
                     rec.fields);
            _storage.writeTextFile(target, "/portals/captures.log", line, true);
        }
    }
#endif
}

void PortalModule::update() {
    if (!_enabled || !_initialized) {
        return;
    }
    flushPendingCaptures();
}

ModuleStatus PortalModule::status() const {
    ModuleStatus st;
    st.connected = _connected;
    st.enabled = _enabled;
    st.active = _active;
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!_connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "Wi-Fi AP unavailable");
    } else if (_active) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "AP:%.18s cap:%lu hit:%lu", _ssid,
                 static_cast<unsigned long>(_totalCaptures), static_cast<unsigned long>(_hitCount));
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready tmpl:%lu cap:%lu",
                 static_cast<unsigned long>(_templateCount), static_cast<unsigned long>(_totalCaptures));
    }
    return st;
}

size_t PortalModule::actionCount() const {
    return 4;
}

const char* PortalModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return _active ? "Restart Portal" : "Start Portal";
        case 1:
            return "Stop Portal";
        case 2:
            return "Next Template";
        case 3:
            return "Show Captures";
        default:
            return "";
    }
}

bool PortalModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    switch (idx) {
        case 0: {
            const bool ok = startPortal();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, ok ? "Portal AP %.20s up" : "Portal start failed", _ssid);
            }
            return ok;
        }
        case 1:
            stopPortal();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Portal stopped");
            }
            return true;
        case 2:
            refreshTemplates();
            if (_templateCount == 0) {
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Using built-in portal template");
                }
                return true;
            }
            _selectedTemplate = (_selectedTemplate + 1u) % _templateCount;
            selectTemplate(_selectedTemplate);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Template %.36s", _templates[_selectedTemplate]);
            }
            return true;
        case 3:
            if (outMsg != nullptr && outLen > 0) {
                if (_captureCount == 0) {
                    snprintf(outMsg, outLen, "No portal captures yet");
                } else {
                    const PortalCaptureRecord& latest = _captures[_captureCount - 1u];
                    snprintf(outMsg, outLen, "Cap#%lu: %.36s", static_cast<unsigned long>(_totalCaptures),
                             latest.fields);
                }
            }
            return true;
        default:
            return false;
    }
}

bool PortalModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "start") == 0) {
        return triggerAction(0, outMsg, outLen);
    }
    if (strncmp(cmd, "start ", 6) == 0) {
        const bool ok = startPortal(cmd + 6);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Portal AP %.20s up" : "Portal start failed", _ssid);
        }
        return ok;
    }
    if (strcmp(cmd, "stop") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strncmp(cmd, "ssid ", 5) == 0) {
        copyTrunc(_ssid, sizeof(_ssid), cmd + 5);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "SSID set to %.24s", _ssid);
        }
        return true;
    }
    if (strcmp(cmd, "list") == 0) {
        refreshTemplates();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Templates:%lu (built-in fallback active if 0)",
                     static_cast<unsigned long>(_templateCount));
        }
        return true;
    }
    if (strncmp(cmd, "template ", 9) == 0) {
        const int idx = atoi(cmd + 9);
        const bool ok = (idx >= 0) && selectTemplate(static_cast<size_t>(idx));
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Selected template %d" : "Template index invalid", idx);
        }
        return ok;
    }
    if (strcmp(cmd, "captures") == 0) {
        return triggerAction(3, outMsg, outLen);
    }
    if (strcmp(cmd, "clear") == 0) {
        _captureCount = 0;
        _totalCaptures = 0;
        _hitCount = 0;
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Portal capture cache cleared");
        }
        return true;
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: start [ssid]|stop|ssid <name>|list|template <idx>|captures|clear");
    }
    return false;
}

#else

PortalModule::PortalModule(StorageDriver& storage) {
    (void)storage;
}
PortalModule::~PortalModule() = default;
bool PortalModule::init() {
    _enabled = false;
    return false;
}
void PortalModule::update() {}
ModuleStatus PortalModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void PortalModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool PortalModule::isConnected() const { return false; }
bool PortalModule::isBusy() const { return false; }
size_t PortalModule::actionCount() const { return 0; }
const char* PortalModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool PortalModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Captive Portal disabled");
    }
    return false;
}
bool PortalModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Captive Portal disabled");
    }
    return false;
}

#endif
