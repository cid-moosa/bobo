#include "modules/gps_module.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#endif

#if ENABLE_MODULE_GPS

namespace {

uint32_t currentMillis() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return millis();
#else
    return 0;
#endif
}

constexpr uint32_t GPS_LOG_INTERVAL_MS = 2000;

}  // namespace

GpsModule::GpsModule(GpsDriver& drv, StorageDriver& storage) : _drv(drv), _storage(storage) {}

bool GpsModule::init() {
    _initialized = true;
    if (!_drv.isConnected() && !_drv.isUartReady()) {
        _lastError = -1;
        return false;
    }
    _lastError = 0;
    return true;
}

void GpsModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopWardrive();
    }
}

bool GpsModule::isConnected() const {
    return _drv.isConnected() || _drv.isUartReady();
}

bool GpsModule::isBusy() const {
    return _logging;
}

StorageTarget GpsModule::activeStorageTarget() const {
    return _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
}

bool GpsModule::ensureLogFiles() {
    if (!_storage.isConnected()) {
        return false;
    }
    _logTarget = activeStorageTarget();
    _storage.mkdir(_logTarget, "/wardrive");

    if (_csvPath[0] == '\0') {
        const uint32_t stamp = currentMillis();
        snprintf(_csvPath, sizeof(_csvPath), "/wardrive/wigle_%lu.csv", static_cast<unsigned long>(stamp));
        snprintf(_kmlPath, sizeof(_kmlPath), "/wardrive/track_%lu.kml", static_cast<unsigned long>(stamp));
    }

    if (!_csvHeaderWritten) {
        static const char kWigleHeader[] =
            "WigleWifi-1.4,appRelease=Sentinel-S3,model=ESP32-S3-N16R8,release=0.1.0,device=Sentinel,display=OLED/TFT,board=ESP32S3,brand=Sentinel\n"
            "MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type\n";
        if (!_storage.writeTextFile(_logTarget, _csvPath, kWigleHeader, false)) {
            return false;
        }
        _csvHeaderWritten = true;
    }

    if (!_kmlStarted) {
        static const char kKmlHeader[] =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<kml xmlns=\"http://www.opengis.net/kml/2.2\">\n"
            "<Document><name>Sentinel-S3 Wardrive Track</name>\n";
        if (!_storage.writeTextFile(_logTarget, _kmlPath, kKmlHeader, false)) {
            return false;
        }
        _kmlStarted = true;
    }
    return true;
}

bool GpsModule::appendWigleRow(const char* mac, const char* ssid, const char* auth, int32_t rssi, uint8_t channel,
                               const char* typeTag) {
    if (!_drv.hasFix() || !ensureLogFiles()) {
        return false;
    }
    const GpsFixData& f = _drv.fix();
    char tsBuf[32] = {};
    if (f.dateValid && f.timeValid) {
        snprintf(tsBuf, sizeof(tsBuf), "%04u-%02u-%02u %02u:%02u:%02u", static_cast<unsigned>(f.year),
                 static_cast<unsigned>(f.month), static_cast<unsigned>(f.day), static_cast<unsigned>(f.hour),
                 static_cast<unsigned>(f.minute), static_cast<unsigned>(f.second));
    } else {
        snprintf(tsBuf, sizeof(tsBuf), "1970-01-01 00:00:%02lu",
                 static_cast<unsigned long>((currentMillis() / 1000u) % 60u));
    }

    char row[256] = {};
    snprintf(row, sizeof(row), "%s,%.32s,%s,%s,%u,%ld,%.6f,%.6f,%.1f,%.1f,%s\n",
             mac ? mac : "00:00:00:00:00:00", ssid ? ssid : "TRACKPOINT", auth ? auth : "[ESS]", tsBuf,
             static_cast<unsigned>(channel), static_cast<long>(rssi), f.latitude, f.longitude, f.altitudeMeters,
             f.hdop > 0.0 ? f.hdop * 5.0 : 5.0, typeTag ? typeTag : "WIFI");
    if (!_storage.writeTextFile(_logTarget, _csvPath, row, true)) {
        return false;
    }
    _loggedPoints++;
    return true;
}

bool GpsModule::appendKmlPoint(const char* label, const GpsFixData& fix) {
    if (!ensureLogFiles()) {
        return false;
    }
    char placemark[256] = {};
    snprintf(placemark, sizeof(placemark),
             "<Placemark><name>%.32s</name><Point><coordinates>%.6f,%.6f,%.1f</coordinates></Point></Placemark>\n",
             label ? label : "PT", fix.longitude, fix.latitude, fix.altitudeMeters);
    return _storage.writeTextFile(_logTarget, _kmlPath, placemark, true);
}

bool GpsModule::startWardrive() {
    if (!_enabled || !isConnected()) {
        return false;
    }
    _csvPath[0] = '\0';
    _kmlPath[0] = '\0';
    _csvHeaderWritten = false;
    _kmlStarted = false;
    _hasLastLoggedCoord = false;
    _logging = true;
    _lastLogMs = currentMillis() - GPS_LOG_INTERVAL_MS;
    ensureLogFiles();
    return true;
}

void GpsModule::stopWardrive() {
    if (_logging && _kmlStarted && _storage.isConnected()) {
        _storage.writeTextFile(_logTarget, _kmlPath, "</Document>\n</kml>\n", true);
    }
    _logging = false;
}

bool GpsModule::logApObservation(const char* bssid, const char* ssid, const char* auth, int32_t rssi,
                                 uint8_t channel) {
    if (!_enabled || !_drv.hasFix()) {
        return false;
    }
    const bool ok = appendWigleRow(bssid, ssid, auth, rssi, channel, "WIFI");
    if (ok) {
        appendKmlPoint(ssid ? ssid : "AP", _drv.fix());
    }
    return ok;
}

bool GpsModule::exportKmlSnapshot(char* outPath, size_t outPathLen) {
    if (!_drv.hasFix()) {
        return false;
    }
    if (!appendKmlPoint("Snapshot", _drv.fix())) {
        return false;
    }
    if (outPath != nullptr && outPathLen > 0) {
        snprintf(outPath, outPathLen, "%s", _kmlPath);
    }
    return true;
}

void GpsModule::update() {
    if (!_enabled || !_initialized || !_logging) {
        return;
    }
    const uint32_t now = currentMillis();
    if ((now - _lastLogMs) < GPS_LOG_INTERVAL_MS) {
        return;
    }
    _lastLogMs = now;

    if (!_drv.hasFix()) {
        return;
    }
    const GpsFixData& f = _drv.fix();
    if (_hasLastLoggedCoord && fabs(f.latitude - _lastLat) < 0.00001 && fabs(f.longitude - _lastLon) < 0.00001) {
        return;
    }
    _lastLat = f.latitude;
    _lastLon = f.longitude;
    _hasLastLoggedCoord = true;
    appendWigleRow("00:00:00:00:00:00", "Sentinel-Track", "[GPS]", 0, 0, "GPS");
    appendKmlPoint("Track", f);
}

ModuleStatus GpsModule::status() const {
    ModuleStatus st;
    st.connected = isConnected();
    st.enabled = _enabled;
    st.active = _logging;
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!st.connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "GPS pins unassigned");
    } else if (_logging) {
        st.state = ModuleState::ACTIVE;
        const GpsFixData& f = _drv.fix();
        if (f.locationValid) {
            snprintf(st.summary, sizeof(st.summary), "LOG %.3f,%.3f pt:%lu", f.latitude, f.longitude,
                     static_cast<unsigned long>(_loggedPoints));
        } else {
            snprintf(st.summary, sizeof(st.summary), "Wardrive NO-FIX (%lusat)",
                     static_cast<unsigned long>(f.satellites));
        }
    } else {
        st.state = ModuleState::READY;
        const GpsFixData& f = _drv.fix();
        if (f.locationValid) {
            snprintf(st.summary, sizeof(st.summary), "FIX %.3f,%.3f sat:%lu", f.latitude, f.longitude,
                     static_cast<unsigned long>(f.satellites));
        } else if (_drv.isConnected()) {
            snprintf(st.summary, sizeof(st.summary), "NMEA OK NO-FIX (%lusat)",
                     static_cast<unsigned long>(f.satellites));
        } else {
            snprintf(st.summary, sizeof(st.summary), "UART ready (awaiting NMEA)");
        }
    }
    return st;
}

size_t GpsModule::actionCount() const {
    return 4;
}

const char* GpsModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return _logging ? "Stop Wardrive" : "Start Wardrive";
        case 1:
            return "Export KML";
        case 2:
            return "GPS Fix Info";
        case 3:
            return "Log Trackpoint";
        default:
            return "";
    }
}

bool GpsModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    switch (idx) {
        case 0:
            if (_logging) {
                stopWardrive();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Wardrive stopped (%lu pts)", static_cast<unsigned long>(_loggedPoints));
                }
                return true;
            }
            if (startWardrive()) {
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Wardrive logging active");
                }
                return true;
            }
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "GPS not ready");
            }
            return false;
        case 1: {
            char path[64] = {};
            const bool ok = exportKmlSnapshot(path, sizeof(path));
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, ok ? "KML updated: %.42s" : "Need valid GPS fix + storage", path);
            }
            return ok;
        }
        case 2: {
            const GpsFixData& f = _drv.fix();
            if (outMsg != nullptr && outLen > 0) {
                if (f.locationValid) {
                    snprintf(outMsg, outLen, "Lat:%.5f Lon:%.5f Sat:%lu Alt:%.1fm", f.latitude, f.longitude,
                             static_cast<unsigned long>(f.satellites), f.altitudeMeters);
                } else {
                    snprintf(outMsg, outLen, "NMEA:%s Sat:%lu Chars:%lu", _drv.isConnected() ? "YES" : "NO",
                             static_cast<unsigned long>(f.satellites), static_cast<unsigned long>(f.charsProcessed));
                }
            }
            return true;
        }
        case 3: {
            const bool ok = logApObservation("00:00:00:00:00:00", "Manual-Waypoint", "[GPS]", 0, 0);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Logged GPS waypoint" : "Need valid fix + storage");
            }
            return ok;
        }
        default:
            return false;
    }
}

bool GpsModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "start") == 0) {
        const bool ok = startWardrive();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Wardrive started" : "GPS not ready");
        }
        return ok;
    }
    if (strcmp(cmd, "stop") == 0) {
        stopWardrive();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Wardrive stopped");
        }
        return true;
    }
    if (strcmp(cmd, "fix") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "kml") == 0) {
        return triggerAction(1, outMsg, outLen);
    }
    if (strncmp(cmd, "log ", 4) == 0) {
        const bool ok = logApObservation("00:11:22:33:44:55", cmd + 4, "[WPA2]", -60, 6);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "WiGLE observation logged" : "Need GPS fix + storage");
        }
        return ok;
    }
    if (strcmp(cmd, "stats") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Logged:%lu CSV:%.42s", static_cast<unsigned long>(_loggedPoints),
                     _csvPath[0] ? _csvPath : "none");
        }
        return true;
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: start|stop|fix|kml|log <ssid>|stats");
    }
    return false;
}

#else

GpsModule::GpsModule(GpsDriver& drv, StorageDriver& storage) {
    (void)drv;
    (void)storage;
}
bool GpsModule::init() {
    _initialized = true;
    _enabled = false;
    return false;
}
void GpsModule::update() {}
ModuleStatus GpsModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void GpsModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool GpsModule::isConnected() const { return false; }
bool GpsModule::isBusy() const { return false; }
size_t GpsModule::actionCount() const { return 0; }
const char* GpsModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool GpsModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "GPS disabled");
    }
    return false;
}
bool GpsModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "GPS disabled");
    }
    return false;
}

#endif
