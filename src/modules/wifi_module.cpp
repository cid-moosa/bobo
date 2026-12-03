#include "modules/wifi_module.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "psram_allocator.h"

#if ENABLE_MODULE_WIFI

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <esp_wifi.h>
#include <esp_wps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#endif

namespace {

void copyTruncSafe(char* dst, size_t dstLen, const char* src) {
    if (dst == nullptr || dstLen == 0) {
        return;
    }
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dstLen, "%s", src);
}

void wipeSensitiveBuffer(char* buf, size_t len) {
    if (buf == nullptr || len == 0) {
        return;
    }
    volatile char* p = reinterpret_cast<volatile char*>(buf);
    for (size_t i = 0; i < len; ++i) {
        p[i] = '\0';
    }
}

constexpr uint32_t WIFI_SNORTY_STEP_MS = 1800;

#if !defined(UNIT_TEST) && defined(ARDUINO)
#define copyTrunc copyTruncSafe

constexpr uint32_t WIFI_SCAN_TIMEOUT_MS = 12000;
constexpr uint32_t WIFI_HOP_INTERVAL_MS = 250;
constexpr uint32_t WIFI_WPS_TIMEOUT_MS = 120000;
constexpr uint32_t WIFI_STA_CONNECT_TIMEOUT_MS = 15000;
constexpr uint16_t WIFI_PCAP_SNAPLEN = 256;
constexpr uint32_t WIFI_PCAP_MAGIC = 0xA1B2C3D4UL;
constexpr uint16_t WIFI_PCAP_VER_MAJ = 2;
constexpr uint16_t WIFI_PCAP_VER_MIN = 4;
constexpr uint32_t WIFI_PCAP_LINKTYPE_802_11 = 105;

struct __attribute__((packed)) PcapGlobalHeader {
    uint32_t magic;
    uint16_t versionMajor;
    uint16_t versionMinor;
    int32_t thiszone;
    uint32_t sigfigs;
    uint32_t snaplen;
    uint32_t network;
};

struct __attribute__((packed)) PcapPacketHeader {
    uint32_t tsSec;
    uint32_t tsUsec;
    uint32_t inclLen;
    uint32_t origLen;
};
#endif

}  // namespace

struct WifiModule::Impl {
    uint8_t* pcapRing = nullptr;
    size_t pcapSize = 0;
    size_t pcapHead = 0;
    size_t pcapTail = 0;
    size_t pcapUsed = 0;
    AllocRegion pcapRegion = AllocRegion::NONE;

    uint32_t chanPktCounts[WifiModule::NUM_CHANNELS] = {};
    WifiPacketSummary pktLog[WifiModule::MAX_PKT_LOG] = {};
    size_t pktHead = 0;
    size_t pktCount = 0;
    WifiClientProbe clientProbes[WifiModule::MAX_CLIENTS] = {};
    size_t clientCount = 0;
    WifiDeauthAlert deauth = {};
    uint32_t deauthWindowStartMs = 0;
    bool deauthWindowAlerted = false;
    WifiLanHost lanHosts[WifiModule::MAX_LAN_HOSTS] = {};
    size_t lanHostCount = 0;

#if !defined(UNIT_TEST) && defined(ARDUINO)
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    wifi_event_id_t eventId = 0;
    bool eventRegistered = false;
    volatile bool scanDoneFlag = false;
    volatile bool wpsSuccessFlag = false;
    volatile bool wpsFailedFlag = false;
    volatile bool wpsTimeoutFlag = false;
    char wpsPendingSsid[33] = {};
    char wpsPendingPass[65] = {};
    uint32_t scanStartMs = 0;
    uint32_t lastHopMs = 0;
    char lastPcapPath[64] = {};
#endif
};

float WifiModule::estimateDistanceMeters(int32_t rssi, int32_t txPowerDbm) {
    if (rssi <= -127) {
        return 999.0f;
    }
    if (rssi >= 0) {
        return 0.1f;
    }
    const float expVal = static_cast<float>(txPowerDbm - rssi) / 20.0f;
    const float meters = powf(10.0f, expVal);
    if (meters < 0.1f) {
        return 0.1f;
    }
    if (meters > 999.0f) {
        return 999.0f;
    }
    return meters;
}

const char* WifiModule::distanceZone(float meters) {
    if (meters < 1.0f) {
        return "<1m";
    }
    if (meters < 3.0f) {
        return "1-3m";
    }
    if (meters < 10.0f) {
        return "3-10m";
    }
    if (meters < 30.0f) {
        return "10-30m";
    }
    return ">30m";
}

const char* WifiModule::authLabel(uint8_t authMode) {
    switch (authMode) {
        case 0:
            return "OPEN";
        case 1:
            return "WEP";
        case 2:
            return "WPA";
        case 3:
            return "WPA2";
        case 4:
            return "WPA/2";
        case 5:
            return "WPA2-ENT";
        case 6:
            return "WPA3";
        case 7:
            return "WPA2/3";
        case 8:
            return "WAPI";
        case 9:
            return "OWE";
        default:
            return "SEC";
    }
}

const char* WifiModule::securityRating(uint8_t authMode) {
    if (authMode == 0 || authMode == 1) {
        return "HIGH_RISK";
    }
    if (authMode == 2 || authMode == 4) {
        return "LEGACY";
    }
    return "STRONG";
}

bool WifiModule::isDeauthWindowAlert(uint32_t countInWindow, uint32_t threshold) {
    return countInWindow > threshold;
}

const char* WifiModule::snortyDialogue(uint8_t index) {
    static constexpr const char* kLines[] = {
        "Sniffing RF waves...",
        "Oink! Beacon locked!",
        "Check auth posture!",
        "Tracking FSPL range!",
        "Watch deauth floods!",
        "Air clear, keep scan",
    };
    static constexpr size_t kLineCount = sizeof(kLines) / sizeof(kLines[0]);
    return kLines[index % kLineCount];
}

#if !defined(UNIT_TEST) && defined(ARDUINO)
namespace {

WifiModule* s_wifiSnifferOwner = nullptr;
portMUX_TYPE s_ownerLock = portMUX_INITIALIZER_UNLOCKED;

void formatMacStr(const uint8_t mac[6], char* out, size_t outLen) {
    if (out == nullptr || outLen < 18) {
        if (out != nullptr && outLen > 0) {
            out[0] = '\0';
        }
        return;
    }
    snprintf(out, outLen, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void extractProbeRequestSsid(const uint8_t* payload, uint16_t rawLen, char* outSsid, size_t outLen) {
    if (outSsid == nullptr || outLen == 0) {
        return;
    }
    outSsid[0] = '\0';
    // Probe Request fixed management frame header is 24 bytes, followed by tagged params
    size_t pos = 24u;
    while (pos + 2u <= rawLen) {
        const uint8_t tag = payload[pos];
        const uint8_t len = payload[pos + 1u];
        if (pos + 2u + len > rawLen) {
            break;
        }
        if (tag == 0u) {
            if (len == 0u) {
                snprintf(outSsid, outLen, "<wildcard>");
            } else {
                const size_t copyLen = (len < (outLen - 1u)) ? len : (outLen - 1u);
                for (size_t i = 0; i < copyLen; ++i) {
                    const uint8_t c = payload[pos + 2u + i];
                    outSsid[i] = (c >= 32u && c < 127u) ? static_cast<char>(c) : '.';
                }
                outSsid[copyLen] = '\0';
            }
            return;
        }
        pos += static_cast<size_t>(2u + len);
    }
}

void writeRingBytes(uint8_t* ring, size_t ringSize, size_t& head, size_t& used, const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ring[head] = data[i];
        head = (head + 1u) % ringSize;
    }
    used += len;
}

bool containsRsnPmkidKde(const uint8_t* keyData, size_t keyDataLen) {
    size_t pos = 0;
    while (pos + 6u <= keyDataLen) {
        const uint8_t tag = keyData[pos];
        const uint8_t len = keyData[pos + 1u];
        if (pos + 2u + len > keyDataLen) {
            break;
        }
        if (tag == 0xDDu && len >= 20u && keyData[pos + 2u] == 0x00u && keyData[pos + 3u] == 0x0Fu &&
            keyData[pos + 4u] == 0xACu && keyData[pos + 5u] == 0x04u) {
            for (size_t k = 6u; k < 22u && (pos + k) < keyDataLen; ++k) {
                if (keyData[pos + k] != 0u) {
                    return true;
                }
            }
        }
        pos += static_cast<size_t>(2u + len);
    }
    return false;
}

}  // namespace
#endif

WifiModule::WifiModule(StorageDriver& storage) : _storage(storage) {
    _impl = new Impl();
}

WifiModule::~WifiModule() {
    stopAllOperations();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portENTER_CRITICAL(&s_ownerLock);
    if (s_wifiSnifferOwner == this) {
        s_wifiSnifferOwner = nullptr;
    }
    portEXIT_CRITICAL(&s_ownerLock);
    if (_impl != nullptr && _impl->eventRegistered) {
        WiFi.removeEvent(_impl->eventId);
        _impl->eventRegistered = false;
    }
#endif
    if (_impl != nullptr) {
        if (_impl->pcapRing != nullptr) {
            PsramAllocator::free(_impl->pcapRing);
            _impl->pcapRing = nullptr;
        }
        delete _impl;
        _impl = nullptr;
    }
}

bool WifiModule::init() {
    if (_impl == nullptr) {
        _impl = new Impl();
    }
    if (_impl == nullptr) {
        _initialized = true;
        _connected = false;
        return false;
    }

    if (_impl->pcapRing == nullptr) {
        void* buf = PsramAllocator::alloc(PCAP_RING_BYTES, true, &_impl->pcapRegion);
        if (buf != nullptr) {
            _impl->pcapRing = static_cast<uint8_t*>(buf);
            _impl->pcapSize = PCAP_RING_BYTES;
            _impl->pcapHead = 0;
            _impl->pcapTail = 0;
            _impl->pcapUsed = 0;
        } else {
            _lastError = -1;
        }
    }

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_impl->eventRegistered) {
        _impl->eventId = WiFi.onEvent([this](arduino_event_id_t event, arduino_event_info_t info) {
            (void)info;
            if (_impl == nullptr) {
                return;
            }
            if (event == ARDUINO_EVENT_WIFI_SCAN_DONE) {
                _impl->scanDoneFlag = true;
            } else if (event == ARDUINO_EVENT_WPS_ER_SUCCESS) {
                esp_wifi_wps_disable();
                wifi_config_t cfg{};
                char ssidBuf[33] = {};
                char passBuf[65] = {};
                if (esp_wifi_get_config(WIFI_IF_STA, &cfg) == ESP_OK) {
                    memcpy(ssidBuf, cfg.sta.ssid, 32);
                    ssidBuf[32] = '\0';
                    memcpy(passBuf, cfg.sta.password, 64);
                    passBuf[64] = '\0';
                }
                portENTER_CRITICAL(&_impl->lock);
                copyTruncSafe(_impl->wpsPendingSsid, sizeof(_impl->wpsPendingSsid), ssidBuf);
                copyTruncSafe(_impl->wpsPendingPass, sizeof(_impl->wpsPendingPass), passBuf);
                _impl->wpsSuccessFlag = true;
                portEXIT_CRITICAL(&_impl->lock);
                wipeSensitiveBuffer(passBuf, sizeof(passBuf));
            } else if (event == ARDUINO_EVENT_WPS_ER_FAILED || event == ARDUINO_EVENT_WPS_ER_PBC_OVERLAP) {
                esp_wifi_wps_disable();
                _impl->wpsFailedFlag = true;
            } else if (event == ARDUINO_EVENT_WPS_ER_TIMEOUT) {
                esp_wifi_wps_disable();
                _impl->wpsTimeoutFlag = true;
            }
        });
        _impl->eventRegistered = true;
    }
    if (WiFi.getMode() == WIFI_MODE_NULL) {
        WiFi.mode(WIFI_STA);
    }
    _connected = true;
#else
    _connected = false;
#endif

    _initialized = true;
    return _connected;
}

void WifiModule::setEnabled(bool en) {
    _enabled = en;
    if (!en) {
        stopAllOperations();
    }
}

bool WifiModule::isConnected() const {
    return _connected;
}

bool WifiModule::isBusy() const {
    return _scanning || _sniffing || _snortyActive || (_wpsState == WifiWpsState::LISTENING_PBC) ||
           _lanScanning || _staConnecting;
}

void WifiModule::stopAllOperations() {
    stopSnorty();
    stopWpsPbc();
    stopLanScan();
    stopSniffer();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_scanning) {
        WiFi.scanDelete();
        _scanning = false;
    }
    _staConnecting = false;
#else
    _scanning = false;
    _staConnecting = false;
#endif
}

bool WifiModule::startScan() {
    if (!_enabled || !_connected) {
        return false;
    }
    if (_sniffing) {
        stopSniffer();
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const wifi_mode_t curMode = WiFi.getMode();
    if (curMode == WIFI_MODE_NULL) {
        WiFi.mode(WIFI_STA);
    } else if (curMode == WIFI_AP) {
        WiFi.mode(WIFI_AP_STA);
    }
    WiFi.scanDelete();
    if (_impl != nullptr) {
        _impl->scanDoneFlag = false;
    }
    const int16_t rc = WiFi.scanNetworks(true, true);
    if (rc == WIFI_SCAN_FAILED) {
        _lastError = rc;
        _scanning = false;
        return false;
    }
    _scanning = true;
    if (_impl != nullptr) {
        _impl->scanStartMs = millis();
    }
    return true;
#else
    return false;
#endif
}

void WifiModule::collectScanResults() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const int16_t count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) {
        return;
    }
    _scanning = false;
    if (_impl != nullptr) {
        _impl->scanDoneFlag = false;
    }
    if (count < 0) {
        _lastError = count;
        return;
    }

    _apCount = 0;
    const int16_t capped = (count > static_cast<int16_t>(MAX_APS)) ? static_cast<int16_t>(MAX_APS) : count;
    for (int16_t i = 0; i < capped; ++i) {
        WifiApRecord& rec = _aps[_apCount++];
        String s = WiFi.SSID(static_cast<uint8_t>(i));
        copyTrunc(rec.ssid, sizeof(rec.ssid), s.length() > 0 ? s.c_str() : "<hidden>");
        const uint8_t* bssid = WiFi.BSSID(static_cast<uint8_t>(i));
        if (bssid != nullptr) {
            memcpy(rec.bssid, bssid, 6);
        } else {
            memset(rec.bssid, 0, 6);
        }
        rec.rssi = WiFi.RSSI(static_cast<uint8_t>(i));
        rec.channel = static_cast<uint8_t>(WiFi.channel(static_cast<uint8_t>(i)));
        rec.authMode = static_cast<uint8_t>(WiFi.encryptionType(static_cast<uint8_t>(i)));
        wifi_ap_record_t* apInfo = static_cast<wifi_ap_record_t*>(WiFi.getScanInfoByIndex(static_cast<int>(i)));
        rec.wpsFlag = (apInfo != nullptr && apInfo->wps != 0);
    }
    if (_snortyActive && _apCount > 0) {
        const size_t idx = (_snortyTargetIdx >= 0 && static_cast<size_t>(_snortyTargetIdx) < _apCount)
                               ? static_cast<size_t>(_snortyTargetIdx)
                               : 0u;
        _snortyTargetIdx = static_cast<int32_t>(idx);
        copyTruncSafe(_snortyTargetSsid, sizeof(_snortyTargetSsid), _aps[idx].ssid);
        memcpy(_snortyTargetBssid, _aps[idx].bssid, 6);
        _snortyTargetRssi = _aps[idx].rssi;
        _snortyTargetAuth = _aps[idx].authMode;
        _snortyTargetChannel = _aps[idx].channel;
    }
    WiFi.scanDelete();
#endif
}

bool WifiModule::startSniffer(uint8_t channel, bool channelHop) {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    if (_scanning) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
        WiFi.scanDelete();
#endif
        _scanning = false;
    }
    _channel = (channel >= 1 && channel <= 13) ? channel : 1;
    _channelHop = channelHop;

#if !defined(UNIT_TEST) && defined(ARDUINO)
    const wifi_mode_t curMode = WiFi.getMode();
    if (curMode == WIFI_MODE_NULL) {
        WiFi.mode(WIFI_STA);
    }

    portENTER_CRITICAL(&_impl->lock);
    _stats = WifiSnifferStats{};
    _stats.currentChannel = _channel;
    _impl->pcapHead = 0;
    _impl->pcapTail = 0;
    _impl->pcapUsed = 0;
    portEXIT_CRITICAL(&_impl->lock);

    portENTER_CRITICAL(&s_ownerLock);
    s_wifiSnifferOwner = this;
    portEXIT_CRITICAL(&s_ownerLock);

    const wifi_promiscuous_filter_t filter = {WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_CTRL |
                                              WIFI_PROMIS_FILTER_MASK_DATA};
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_filter(&filter);
    esp_wifi_set_promiscuous_rx_cb([](void* buf, wifi_promiscuous_pkt_type_t type) {
        WifiModule* owner = nullptr;
        portENTER_CRITICAL(&s_ownerLock);
        owner = s_wifiSnifferOwner;
        portEXIT_CRITICAL(&s_ownerLock);
        if (owner == nullptr || owner->_impl == nullptr || buf == nullptr || type == WIFI_PKT_MISC) {
            return;
        }

        const wifi_promiscuous_pkt_t* pkt = static_cast<const wifi_promiscuous_pkt_t*>(buf);
        const uint16_t sigLen = static_cast<uint16_t>(pkt->rx_ctrl.sig_len);
        const uint16_t rawLen = (sigLen > 4u) ? static_cast<uint16_t>(sigLen - 4u) : sigLen;
        if (rawLen < 4u) {
            return;
        }
        const uint8_t* payload = pkt->payload;
        const uint8_t fc0 = payload[0];
        const uint8_t fc1 = payload[1];
        const uint8_t frameType = static_cast<uint8_t>((fc0 >> 2) & 0x03u);
        const uint8_t frameSub = static_cast<uint8_t>((fc0 >> 4) & 0x0Fu);

        bool isBeacon = false;
        bool isProbeReq = false;
        bool isDeauth = false;
        bool isEapol = false;
        bool hasPmkid = false;

        if (frameType == 0u) {
            isBeacon = (frameSub == 8u);
            isProbeReq = (frameSub == 4u);
            isDeauth = (frameSub == 10u || frameSub == 12u);
        } else if (frameType == 2u) {
            size_t macHdrLen = 24u;
            if ((fc1 & 0x03u) == 0x03u) {
                macHdrLen += 6u;
            }
            if ((frameSub & 0x08u) != 0u) {
                macHdrLen += 2u;
            }
            if (rawLen >= macHdrLen + 8u && payload[macHdrLen] == 0xAAu && payload[macHdrLen + 1u] == 0xAAu &&
                payload[macHdrLen + 2u] == 0x03u && payload[macHdrLen + 3u] == 0x00u &&
                payload[macHdrLen + 4u] == 0x00u && payload[macHdrLen + 5u] == 0x00u &&
                payload[macHdrLen + 6u] == 0x88u && payload[macHdrLen + 7u] == 0x8Eu) {
                isEapol = true;
                const size_t eapolOff = macHdrLen + 8u;
                if (rawLen >= eapolOff + 99u && payload[eapolOff + 1u] == 0x03u) {
                    const uint16_t keyDataLen =
                        static_cast<uint16_t>((static_cast<uint16_t>(payload[eapolOff + 97u]) << 8u) |
                                              static_cast<uint16_t>(payload[eapolOff + 98u]));
                    if (rawLen >= eapolOff + 99u + keyDataLen && keyDataLen >= 22u) {
                        hasPmkid = containsRsnPmkidKde(payload + eapolOff + 99u, keyDataLen);
                    }
                }
            }
        }

        const uint8_t rxCh = static_cast<uint8_t>(pkt->rx_ctrl.channel);
        const int8_t rxRssi = static_cast<int8_t>(pkt->rx_ctrl.rssi);
        const uint32_t nowMs = millis();
        char srcMacStr[18] = "00:00:00:00:00:00";
        if (rawLen >= 16u) {
            formatMacStr(payload + 10u, srcMacStr, sizeof(srcMacStr));
        }
        char probeSsid[33] = {};
        if (isProbeReq && rawLen >= 26u) {
            extractProbeRequestSsid(payload, rawLen, probeSsid, sizeof(probeSsid));
        }
        const char* kind = "DATA";
        if (hasPmkid) {
            kind = "PMKID";
        } else if (isEapol) {
            kind = "EAPOL";
        } else if (isDeauth) {
            kind = "DEAUTH";
        } else if (isProbeReq) {
            kind = "PROBE";
        } else if (isBeacon) {
            kind = "BEACON";
        } else if (type == WIFI_PKT_MGMT) {
            kind = "MGMT";
        } else if (type == WIFI_PKT_CTRL) {
            kind = "CTRL";
        }

        const uint16_t capLen = (rawLen > WIFI_PCAP_SNAPLEN) ? WIFI_PCAP_SNAPLEN : rawLen;
        const size_t recLen = sizeof(PcapPacketHeader) + capLen;
        const uint32_t nowUs = micros();
        PcapPacketHeader hdr{};
        hdr.tsSec = nowUs / 1000000UL;
        hdr.tsUsec = nowUs % 1000000UL;
        hdr.inclLen = capLen;
        hdr.origLen = rawLen;

        WifiModule::Impl* impl = owner->_impl;
        portENTER_CRITICAL(&impl->lock);
        owner->_stats.totalPackets++;
        if (rxCh >= 1u && rxCh <= WifiModule::NUM_CHANNELS) {
            impl->chanPktCounts[rxCh - 1u]++;
        }
        if (type == WIFI_PKT_MGMT) {
            owner->_stats.mgmtPackets++;
        } else if (type == WIFI_PKT_CTRL) {
            owner->_stats.ctrlPackets++;
        } else if (type == WIFI_PKT_DATA) {
            owner->_stats.dataPackets++;
        }
        if (isBeacon) {
            owner->_stats.beaconPackets++;
        }
        if (isProbeReq) {
            owner->_stats.probeReqPackets++;
        }
        if (isDeauth) {
            owner->_stats.deauthPackets++;
            if (impl->deauthWindowStartMs == 0 ||
                static_cast<uint32_t>(nowMs - impl->deauthWindowStartMs) > WifiModule::DEAUTH_WINDOW_MS) {
                impl->deauthWindowStartMs = nowMs;
                impl->deauth.recentWindowCount = 0;
                impl->deauthWindowAlerted = false;
            }
            impl->deauth.recentWindowCount++;
            if (WifiModule::isDeauthWindowAlert(impl->deauth.recentWindowCount)) {
                impl->deauth.alertActive = true;
                impl->deauth.lastAlertMs = nowMs;
                impl->deauth.alertChannel = rxCh;
                copyTruncSafe(impl->deauth.bssidStr, sizeof(impl->deauth.bssidStr), srcMacStr);
                if (!impl->deauthWindowAlerted) {
                    impl->deauthWindowAlerted = true;
                    impl->deauth.totalAlerts++;
                }
            }
        }
        if (isEapol) {
            owner->_stats.eapolPackets++;
        }
        if (hasPmkid) {
            owner->_stats.pmkidCount++;
        }

        if (owner->_snortyActive && rawLen >= 22u) {
            const bool matchAddr2 = (memcmp(payload + 10u, owner->_snortyTargetBssid, 6) == 0);
            const bool matchAddr3 = (memcmp(payload + 16u, owner->_snortyTargetBssid, 6) == 0);
            if (matchAddr2 || matchAddr3) {
                owner->_snortyTargetRssi = rxRssi;
            }
        }

        WifiPacketSummary& entry = impl->pktLog[impl->pktHead];
        entry.tsMs = nowMs;
        entry.channel = rxCh;
        entry.rssi = rxRssi;
        copyTruncSafe(entry.kind, sizeof(entry.kind), kind);
        copyTruncSafe(entry.srcMac, sizeof(entry.srcMac), srcMacStr);
        if (isProbeReq && probeSsid[0] != '\0') {
            copyTruncSafe(entry.info, sizeof(entry.info), probeSsid);
        } else {
            snprintf(entry.info, sizeof(entry.info), "ch%u %ddBm %uB", static_cast<unsigned>(rxCh),
                     static_cast<int>(rxRssi), static_cast<unsigned>(rawLen));
        }
        impl->pktHead = (impl->pktHead + 1u) % WifiModule::MAX_PKT_LOG;
        if (impl->pktCount < WifiModule::MAX_PKT_LOG) {
            impl->pktCount++;
        }

        if (isProbeReq && rawLen >= 16u) {
            size_t slot = impl->clientCount;
            uint32_t oldestMs = 0xFFFFFFFFUL;
            size_t oldestSlot = 0;
            for (size_t i = 0; i < impl->clientCount; ++i) {
                if (strcmp(impl->clientProbes[i].mac, srcMacStr) == 0) {
                    slot = i;
                    break;
                }
                if (impl->clientProbes[i].lastSeenMs < oldestMs) {
                    oldestMs = impl->clientProbes[i].lastSeenMs;
                    oldestSlot = i;
                }
            }
            if (slot == impl->clientCount) {
                if (impl->clientCount < WifiModule::MAX_CLIENTS) {
                    slot = impl->clientCount++;
                } else {
                    slot = oldestSlot;
                }
            }
            WifiClientProbe& cp = impl->clientProbes[slot];
            copyTruncSafe(cp.mac, sizeof(cp.mac), srcMacStr);
            if (probeSsid[0] != '\0') {
                copyTruncSafe(cp.probedSsid, sizeof(cp.probedSsid), probeSsid);
            }
            cp.rssi = rxRssi;
            cp.channel = rxCh;
            cp.lastSeenMs = nowMs;
        }

        if (impl->pcapRing != nullptr && (impl->pcapSize - impl->pcapUsed) >= recLen) {
            writeRingBytes(impl->pcapRing, impl->pcapSize, impl->pcapHead, impl->pcapUsed,
                           reinterpret_cast<const uint8_t*>(&hdr), sizeof(hdr));
            writeRingBytes(impl->pcapRing, impl->pcapSize, impl->pcapHead, impl->pcapUsed, payload, capLen);
            owner->_stats.pcapBytesBuffered = static_cast<uint32_t>(impl->pcapUsed);
        } else {
            owner->_stats.pcapDropped++;
        }
        portEXIT_CRITICAL(&impl->lock);
    });

    esp_wifi_set_channel(_channel, WIFI_SECOND_CHAN_NONE);
    if (esp_wifi_set_promiscuous(true) != ESP_OK) {
        _lastError = -2;
        return false;
    }
    _sniffing = true;
    _impl->lastHopMs = millis();
    return true;
#else
    return false;
#endif
}

void WifiModule::stopSniffer() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_sniffing) {
        esp_wifi_set_promiscuous(false);
        esp_wifi_set_promiscuous_rx_cb(nullptr);
    }
#endif
    _sniffing = false;
}

bool WifiModule::setChannel(uint8_t channel) {
    if (channel < 1 || channel > 13) {
        return false;
    }
    _channel = channel;
    _stats.currentChannel = channel;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) == ESP_OK;
#else
    return false;
#endif
}

bool WifiModule::flushPcapToStorage(char* outPath, size_t outPathLen) {
    if (_impl == nullptr || _impl->pcapRing == nullptr || !_storage.isConnected()) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const StorageTarget target = _storage.isSdMounted() ? StorageTarget::SD : StorageTarget::LITTLEFS;
    _storage.mkdir(target, "/captures");

    char pathBuf[64] = {};
    snprintf(pathBuf, sizeof(pathBuf), "/captures/wifi_%lu.pcap", static_cast<unsigned long>(millis()));

    PcapGlobalHeader gh{};
    gh.magic = WIFI_PCAP_MAGIC;
    gh.versionMajor = WIFI_PCAP_VER_MAJ;
    gh.versionMinor = WIFI_PCAP_VER_MIN;
    gh.thiszone = 0;
    gh.sigfigs = 0;
    gh.snaplen = WIFI_PCAP_SNAPLEN;
    gh.network = WIFI_PCAP_LINKTYPE_802_11;

    if (!_storage.writeFile(target, pathBuf, reinterpret_cast<const uint8_t*>(&gh), sizeof(gh), false)) {
        return false;
    }

    uint8_t chunk[512] = {};
    const size_t maxChunks = (_impl->pcapSize / sizeof(chunk)) + 2u;
    for (size_t iter = 0; iter < maxChunks; ++iter) {
        size_t chunkLen = 0;
        portENTER_CRITICAL(&_impl->lock);
        while (chunkLen < sizeof(chunk) && _impl->pcapUsed > 0) {
            chunk[chunkLen++] = _impl->pcapRing[_impl->pcapTail];
            _impl->pcapTail = (_impl->pcapTail + 1u) % _impl->pcapSize;
            _impl->pcapUsed--;
        }
        _stats.pcapBytesBuffered = static_cast<uint32_t>(_impl->pcapUsed);
        portEXIT_CRITICAL(&_impl->lock);

        if (chunkLen == 0) {
            break;
        }
        if (!_storage.writeFile(target, pathBuf, chunk, chunkLen, true)) {
            return false;
        }
    }

    copyTrunc(_impl->lastPcapPath, sizeof(_impl->lastPcapPath), pathBuf);
    if (outPath != nullptr && outPathLen > 0) {
        copyTrunc(outPath, outPathLen, pathBuf);
    }
    return true;
#else
    (void)outPath;
    (void)outPathLen;
    return false;
#endif
}

WifiSnifferStats WifiModule::snifferStats() const {
    if (_impl == nullptr) {
        return _stats;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    WifiSnifferStats snap;
    portENTER_CRITICAL(&_impl->lock);
    snap = _stats;
    portEXIT_CRITICAL(&_impl->lock);
    return snap;
#else
    return _stats;
#endif
}

void WifiModule::update() {
    if (!_enabled || !_initialized) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const uint32_t now = millis();
    if (_scanning && _impl != nullptr) {
        if (_impl->scanDoneFlag || WiFi.scanComplete() >= 0) {
            collectScanResults();
        } else if ((now - _impl->scanStartMs) >= WIFI_SCAN_TIMEOUT_MS) {
            WiFi.scanDelete();
            _scanning = false;
            _lastError = -3;
        }
    }

    if (_sniffing && _channelHop && _impl != nullptr && (now - _impl->lastHopMs) >= WIFI_HOP_INTERVAL_MS) {
        _impl->lastHopMs = now;
        uint8_t nextCh = static_cast<uint8_t>((_channel % 13u) + 1u);
        setChannel(nextCh);
    }

    if (_impl != nullptr) {
        if (_impl->wpsSuccessFlag) {
            char ssidBuf[33] = {};
            char passBuf[65] = {};
            portENTER_CRITICAL(&_impl->lock);
            _impl->wpsSuccessFlag = false;
            copyTruncSafe(ssidBuf, sizeof(ssidBuf), _impl->wpsPendingSsid);
            copyTruncSafe(passBuf, sizeof(passBuf), _impl->wpsPendingPass);
            wipeSensitiveBuffer(_impl->wpsPendingPass, sizeof(_impl->wpsPendingPass));
            _impl->wpsPendingSsid[0] = '\0';
            portEXIT_CRITICAL(&_impl->lock);
            handleWpsSuccess(ssidBuf, passBuf);
            wipeSensitiveBuffer(passBuf, sizeof(passBuf));
        } else if (_impl->wpsFailedFlag) {
            _impl->wpsFailedFlag = false;
            _wpsState = WifiWpsState::FAILED;
            if (_wpsCoexCb != nullptr) {
                _wpsCoexCb(_wpsCoexCtx, false);
            }
        } else if (_impl->wpsTimeoutFlag) {
            _impl->wpsTimeoutFlag = false;
            _wpsState = WifiWpsState::TIMEOUT;
            if (_wpsCoexCb != nullptr) {
                _wpsCoexCb(_wpsCoexCtx, false);
            }
        } else if (_wpsState == WifiWpsState::LISTENING_PBC &&
                   static_cast<uint32_t>(now - _wpsStartMs) >= WIFI_WPS_TIMEOUT_MS) {
            esp_wifi_wps_disable();
            _wpsState = WifiWpsState::TIMEOUT;
            if (_wpsCoexCb != nullptr) {
                _wpsCoexCb(_wpsCoexCtx, false);
            }
        }

        bool clearAlert = false;
        portENTER_CRITICAL(&_impl->lock);
        if (_impl->deauth.alertActive &&
            static_cast<uint32_t>(now - _impl->deauth.lastAlertMs) >= 8000u) {
            _impl->deauth.alertActive = false;
            _impl->deauth.recentWindowCount = 0;
            _impl->deauthWindowAlerted = false;
            clearAlert = true;
        }
        portEXIT_CRITICAL(&_impl->lock);
        (void)clearAlert;
    }

    if (_staConnecting) {
        if (WiFi.status() == WL_CONNECTED) {
            _staConnecting = false;
        } else if (static_cast<uint32_t>(now - _staConnectStartMs) >= WIFI_STA_CONNECT_TIMEOUT_MS) {
            _staConnecting = false;
            _lastError = -4;
        }
    }

    if (_snortyActive) {
        stepSnorty(now);
    }
    if (_lanScanning) {
        stepLanScan(now);
    }
#else
    (void)_wpsStartMs;
    (void)_staConnectStartMs;
#endif
}

ModuleStatus WifiModule::status() const {
    ModuleStatus st;
    st.connected = _connected;
    st.enabled = _enabled;
    st.active = isBusy();
    st.lastError = _lastError;
    if (!_enabled) {
        st.state = ModuleState::STATE_DISABLED;
        snprintf(st.summary, sizeof(st.summary), "disabled");
    } else if (!_connected) {
        st.state = ModuleState::DISCONNECTED;
        snprintf(st.summary, sizeof(st.summary), "Wi-Fi radio not ready");
    } else if (_wpsState == WifiWpsState::LISTENING_PBC) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "WPS PBC Listening...");
    } else if (_snortyActive) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "Snorty: %.14s %lddBm", _snortyTargetSsid,
                 static_cast<long>(_snortyTargetRssi));
    } else if (_lanScanning) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "LAN Scan %u%% (%u up)",
                 static_cast<unsigned>(lanScanProgressPct()), static_cast<unsigned>(_lanScanTotalAlive));
    } else if (_sniffing) {
        st.state = ModuleState::ACTIVE;
        const WifiSnifferStats snap = snifferStats();
        snprintf(st.summary, sizeof(st.summary), "SNIFF ch%u pkt:%lu deauth:%lu",
                 static_cast<unsigned>(snap.currentChannel), static_cast<unsigned long>(snap.totalPackets),
                 static_cast<unsigned long>(snap.deauthPackets));
    } else if (_scanning) {
        st.state = ModuleState::ACTIVE;
        snprintf(st.summary, sizeof(st.summary), "Scanning APs...");
    } else {
        st.state = ModuleState::READY;
        snprintf(st.summary, sizeof(st.summary), "Ready APs:%lu EAPOL:%lu",
                 static_cast<unsigned long>(_apCount), static_cast<unsigned long>(_stats.eapolPackets));
    }
    return st;
}

size_t WifiModule::actionCount() const {
    return 6;
}

const char* WifiModule::actionLabel(size_t idx) const {
    switch (idx) {
        case 0:
            return "AP Scan";
        case 1:
            return _sniffing ? "Stop Sniff" : "Sniff + PCAP";
        case 2:
            return "Save PCAP";
        case 3:
            return _snortyActive ? "Stop Snorty" : "Snorty Pig";
        case 4:
            return (_wpsState == WifiWpsState::LISTENING_PBC) ? "Stop WPS" : "WPS PBC";
        case 5:
            return "Stop Radio";
        default:
            return "";
    }
}

bool WifiModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    bool ok = false;
    switch (idx) {
        case 0:
            ok = startScan();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Wi-Fi AP scan started" : "Wi-Fi scan failed");
            }
            return ok;
        case 1:
            if (_sniffing) {
                stopSniffer();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Wi-Fi sniffer stopped");
                }
                return true;
            }
            ok = startSniffer(_channel, true);
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Promiscuous PCAP capture active" : "Sniffer failed");
            }
            return ok;
        case 2: {
            char saved[64] = {};
            ok = flushPcapToStorage(saved, sizeof(saved));
            if (outMsg != nullptr && outLen > 0) {
                if (ok) {
                    snprintf(outMsg, outLen, "Saved %.48s", saved);
                } else {
                    snprintf(outMsg, outLen, "PCAP save failed (no storage)");
                }
            }
            return ok;
        }
        case 3:
            if (_snortyActive) {
                stopSnorty();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "Snorty stopped");
                }
                return true;
            }
            ok = startSnorty();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Snorty diagnostic active!" : "Snorty start failed");
            }
            return ok;
        case 4:
            if (_wpsState == WifiWpsState::LISTENING_PBC) {
                stopWpsPbc();
                if (outMsg != nullptr && outLen > 0) {
                    snprintf(outMsg, outLen, "WPS PBC cancelled");
                }
                return true;
            }
            ok = startWpsPbc();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "%s", ok ? "Press router WPS button!" : "WPS PBC start failed");
            }
            return ok;
        case 5:
            stopAllOperations();
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Wi-Fi radio idle");
            }
            return true;
        default:
            if (outMsg != nullptr && outLen > 0) {
                snprintf(outMsg, outLen, "Unknown action");
            }
            return false;
    }
}

bool WifiModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    if (cmd == nullptr) {
        return false;
    }
    while (*cmd == ' ' || *cmd == '\t') {
        ++cmd;
    }
    if (strcmp(cmd, "scan") == 0) {
        return triggerAction(0, outMsg, outLen);
    }
    if (strcmp(cmd, "sniff start") == 0 || strcmp(cmd, "sniff") == 0) {
        const bool ok = startSniffer(_channel, _channelHop);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Sniffer started" : "Sniffer start failed");
        }
        return ok;
    }
    if (strcmp(cmd, "sniff stop") == 0 || strcmp(cmd, "stop") == 0) {
        stopAllOperations();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Wi-Fi stopped");
        }
        return true;
    }
    if (strncmp(cmd, "ch ", 3) == 0) {
        const int ch = atoi(cmd + 3);
        const bool ok = (ch >= 1 && ch <= 13) ? setChannel(static_cast<uint8_t>(ch)) : false;
        if (ok) {
            _channelHop = false;
        }
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Channel set to %d" : "Invalid channel %d", ch);
        }
        return ok;
    }
    if (strcmp(cmd, "hop on") == 0) {
        _channelHop = true;
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Channel hop enabled");
        }
        return true;
    }
    if (strcmp(cmd, "hop off") == 0) {
        _channelHop = false;
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Channel hop disabled");
        }
        return true;
    }
    if (strcmp(cmd, "save") == 0) {
        return triggerAction(2, outMsg, outLen);
    }
    if (strcmp(cmd, "list") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            if (_apCount == 0) {
                snprintf(outMsg, outLen, "No APs cached");
            } else {
                snprintf(outMsg, outLen, "APs:%lu top:%.24s (%lddBm ch%u)", static_cast<unsigned long>(_apCount),
                         _aps[0].ssid, static_cast<long>(_aps[0].rssi), static_cast<unsigned>(_aps[0].channel));
            }
        }
        return true;
    }
    if (strcmp(cmd, "stats") == 0) {
        const WifiSnifferStats snap = snifferStats();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "pkt:%lu mgmt:%lu eapol:%lu pmkid:%lu buf:%luB",
                     static_cast<unsigned long>(snap.totalPackets), static_cast<unsigned long>(snap.mgmtPackets),
                     static_cast<unsigned long>(snap.eapolPackets), static_cast<unsigned long>(snap.pmkidCount),
                     static_cast<unsigned long>(snap.pcapBytesBuffered));
        }
        return true;
    }
    if (strcmp(cmd, "clear") == 0) {
        _apCount = 0;
        clearWpsTempRam();
        if (_impl != nullptr) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
            portENTER_CRITICAL(&_impl->lock);
#endif
            _stats = WifiSnifferStats{};
            _impl->pcapHead = 0;
            _impl->pcapTail = 0;
            _impl->pcapUsed = 0;
            memset(_impl->chanPktCounts, 0, sizeof(_impl->chanPktCounts));
            _impl->pktHead = 0;
            _impl->pktCount = 0;
            _impl->clientCount = 0;
            _impl->deauth = WifiDeauthAlert{};
            _impl->deauthWindowStartMs = 0;
            _impl->deauthWindowAlerted = false;
            _impl->lanHostCount = 0;
#if !defined(UNIT_TEST) && defined(ARDUINO)
            portEXIT_CRITICAL(&_impl->lock);
#endif
        }
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Wi-Fi buffers cleared");
        }
        return true;
    }

    if (strcmp(cmd, "audit") == 0) {
        if (outMsg != nullptr && outLen > 0) {
            if (_apCount == 0) {
                snprintf(outMsg, outLen, "No APs cached; run 'scan' first");
            } else {
                const WifiApRecord& top = _aps[0];
                const float d = estimateDistanceMeters(top.rssi);
                snprintf(outMsg, outLen, "APs:%lu top:%.18s %s %.1fm %s wps:%u",
                         static_cast<unsigned long>(_apCount), top.ssid, authLabel(top.authMode),
                         static_cast<double>(d), securityRating(top.authMode), top.wpsFlag ? 1u : 0u);
            }
        }
        return true;
    }

    if (strcmp(cmd, "spectrum") == 0) {
        WifiChannelStat stats[NUM_CHANNELS] = {};
        computeChannelStats(stats);
        const uint8_t best = cleanestChannel();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Best ch:%u | c1:%u c6:%u c11:%u pkts:%lu", static_cast<unsigned>(best),
                     static_cast<unsigned>(stats[0].apCount), static_cast<unsigned>(stats[5].apCount),
                     static_cast<unsigned>(stats[10].apCount),
                     static_cast<unsigned long>(stats[best - 1u].pktCount));
        }
        return true;
    }

    if (strcmp(cmd, "snorty") == 0 || strcmp(cmd, "snorty start") == 0) {
        const bool ok = startSnorty();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "Snorty diagnostic started" : "Snorty unavailable");
        }
        return ok;
    }
    if (strcmp(cmd, "snorty stop") == 0) {
        stopSnorty();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Snorty stopped");
        }
        return true;
    }
    if (strcmp(cmd, "snorty next") == 0) {
        const bool ok = selectNextSnortyTarget();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Target: %.20s (%lddBm)" : "No cached APs", _snortyTargetSsid,
                     static_cast<long>(_snortyTargetRssi));
        }
        return ok;
    }

    if (strcmp(cmd, "probes") == 0) {
        WifiClientProbe probes[4] = {};
        const size_t n = copyClientProbes(probes, 4);
        if (outMsg != nullptr && outLen > 0) {
            if (n == 0) {
                snprintf(outMsg, outLen, "No client probes captured yet");
            } else {
                snprintf(outMsg, outLen, "Probes:%lu latest %s -> %.16s", static_cast<unsigned long>(n),
                         probes[0].mac, probes[0].probedSsid);
            }
        }
        return true;
    }

    if (strcmp(cmd, "pkts") == 0) {
        WifiPacketSummary pkts[4] = {};
        const size_t n = copyPacketLog(pkts, 4);
        if (outMsg != nullptr && outLen > 0) {
            if (n == 0) {
                snprintf(outMsg, outLen, "Packet feed empty; start sniffer");
            } else {
                snprintf(outMsg, outLen, "Recent %lu: %s %s ch%u", static_cast<unsigned long>(n), pkts[0].kind,
                         pkts[0].srcMac, static_cast<unsigned>(pkts[0].channel));
            }
        }
        return true;
    }

    if (strcmp(cmd, "wps") == 0 || strcmp(cmd, "wps start") == 0) {
        return triggerAction(4, outMsg, outLen);
    }
    if (strcmp(cmd, "wps stop") == 0) {
        stopWpsPbc();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "WPS PBC stopped");
        }
        return true;
    }
    if (strcmp(cmd, "wps clear") == 0) {
        clearWpsTempRam();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "WPS temporary RAM cleared");
        }
        return true;
    }

    if (strncmp(cmd, "connect ", 8) == 0) {
        char buf[120] = {};
        copyTruncSafe(buf, sizeof(buf), cmd + 8);
        char* sp = strchr(buf, ' ');
        const char* pass = "";
        if (sp != nullptr) {
            *sp = '\0';
            pass = sp + 1;
        }
        const bool ok = connectSta(buf, pass);
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, ok ? "Connecting STA to %.28s..." : "STA connect failed", buf);
        }
        return ok;
    }

    if (strcmp(cmd, "lanscan") == 0) {
        const bool ok = startLanScan();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "%s", ok ? "LAN subnet scan started" : "Connect STA first for LAN scan");
        }
        return ok;
    }
    if (strcmp(cmd, "lanstop") == 0) {
        stopLanScan();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "LAN scan stopped");
        }
        return true;
    }
    if (strcmp(cmd, "hosts") == 0) {
        WifiLanHost hosts[4] = {};
        const size_t n = copyLanHosts(hosts, 4);
        if (outMsg != nullptr && outLen > 0) {
            if (n == 0) {
                snprintf(outMsg, outLen, "No LAN hosts scanned yet");
            } else {
                snprintf(outMsg, outLen, "Hosts:%lu first %s (%u ports)",
                         static_cast<unsigned long>(_lanScanTotalAlive), hosts[0].ip,
                         static_cast<unsigned>(hosts[0].portCount));
            }
        }
        return true;
    }

    if (strcmp(cmd, "deauth clear") == 0) {
        clearDeauthAlert();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Deauth alert cleared");
        }
        return true;
    }
    if (strcmp(cmd, "deauth") == 0) {
        const WifiDeauthAlert da = deauthAlert();
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Deauth alert:%s win:%lu tot:%lu ch%u",
                     da.alertActive ? "ACTIVE" : "clear", static_cast<unsigned long>(da.recentWindowCount),
                     static_cast<unsigned long>(da.totalAlerts), static_cast<unsigned>(da.alertChannel));
        }
        return true;
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen,
                 "Cmds: scan|sniff|stop|ch <1-13>|hop on/off|save|list|stats|audit|spectrum|snorty|wps|lanscan|hosts|deauth|clear");
    }
    return false;
}

void WifiModule::computeChannelStats(WifiChannelStat outStats[NUM_CHANNELS]) const {
    if (outStats == nullptr) {
        return;
    }
    for (size_t i = 0; i < NUM_CHANNELS; ++i) {
        outStats[i] = WifiChannelStat{};
        outStats[i].channel = static_cast<uint8_t>(i + 1u);
        outStats[i].peakRssi = -127;
    }
    for (size_t i = 0; i < _apCount; ++i) {
        const uint8_t ch = _aps[i].channel;
        if (ch >= 1u && ch <= NUM_CHANNELS) {
            WifiChannelStat& st = outStats[ch - 1u];
            st.apCount++;
            if (_aps[i].rssi > st.peakRssi) {
                st.peakRssi = _aps[i].rssi;
            }
        }
    }
    if (_impl != nullptr) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
        portENTER_CRITICAL(&_impl->lock);
#endif
        for (size_t i = 0; i < NUM_CHANNELS; ++i) {
            outStats[i].pktCount = _impl->chanPktCounts[i];
        }
#if !defined(UNIT_TEST) && defined(ARDUINO)
        portEXIT_CRITICAL(&_impl->lock);
#endif
    }
    for (size_t i = 0; i < NUM_CHANNELS; ++i) {
        const uint32_t rssiWeight =
            (outStats[i].peakRssi > -100) ? static_cast<uint32_t>(outStats[i].peakRssi + 100) : 0u;
        outStats[i].congestionScore =
            static_cast<uint32_t>(outStats[i].apCount) * 30u + rssiWeight + (outStats[i].pktCount / 8u);
    }
}

uint8_t WifiModule::cleanestChannel() const {
    WifiChannelStat stats[NUM_CHANNELS] = {};
    computeChannelStats(stats);
    static constexpr uint8_t kNonOverlapping[] = {1u, 6u, 11u};
    uint8_t bestCh = 1u;
    uint32_t bestScore = 0xFFFFFFFFUL;
    for (size_t i = 0; i < 3u; ++i) {
        const uint8_t ch = kNonOverlapping[i];
        if (stats[ch - 1u].congestionScore < bestScore) {
            bestScore = stats[ch - 1u].congestionScore;
            bestCh = ch;
        }
    }
    return bestCh;
}

size_t WifiModule::copyPacketLog(WifiPacketSummary* out, size_t maxCount) const {
    if (out == nullptr || maxCount == 0 || _impl == nullptr) {
        return 0;
    }
    size_t copied = 0;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portENTER_CRITICAL(&_impl->lock);
#endif
    const size_t total = _impl->pktCount;
    const size_t limit = (total < maxCount) ? total : maxCount;
    for (size_t i = 0; i < limit; ++i) {
        const size_t idx = (_impl->pktHead + MAX_PKT_LOG - 1u - i) % MAX_PKT_LOG;
        out[copied++] = _impl->pktLog[idx];
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portEXIT_CRITICAL(&_impl->lock);
#endif
    return copied;
}

size_t WifiModule::copyClientProbes(WifiClientProbe* out, size_t maxCount) const {
    if (out == nullptr || maxCount == 0 || _impl == nullptr) {
        return 0;
    }
    size_t copied = 0;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portENTER_CRITICAL(&_impl->lock);
#endif
    const size_t limit = (_impl->clientCount < maxCount) ? _impl->clientCount : maxCount;
    for (size_t i = 0; i < limit; ++i) {
        out[copied++] = _impl->clientProbes[i];
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portEXIT_CRITICAL(&_impl->lock);
#endif
    return copied;
}

WifiDeauthAlert WifiModule::deauthAlert() const {
    WifiDeauthAlert da{};
    if (_impl == nullptr) {
        return da;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portENTER_CRITICAL(&_impl->lock);
#endif
    da = _impl->deauth;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portEXIT_CRITICAL(&_impl->lock);
#endif
    return da;
}

void WifiModule::clearDeauthAlert() {
    if (_impl == nullptr) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portENTER_CRITICAL(&_impl->lock);
#endif
    _impl->deauth.alertActive = false;
    _impl->deauth.recentWindowCount = 0;
    _impl->deauthWindowAlerted = false;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portEXIT_CRITICAL(&_impl->lock);
#endif
}

bool WifiModule::startSnorty(int32_t targetIdx) {
    if (!_enabled || !_connected) {
        return false;
    }
    stopWpsPbc();
    stopLanScan();
    _snortyActive = true;
    _snortyDialogueIdx = 0;
    if (_apCount == 0) {
        copyTruncSafe(_snortyTargetSsid, sizeof(_snortyTargetSsid), "Scanning...");
        _snortyTargetIdx = -1;
        _snortyTargetRssi = -80;
        _snortyTargetAuth = 0;
        _snortyTargetChannel = _channel;
        startScan();
        return true;
    }
    const size_t idx = (targetIdx >= 0 && static_cast<size_t>(targetIdx) < _apCount)
                           ? static_cast<size_t>(targetIdx)
                           : 0u;
    _snortyTargetIdx = static_cast<int32_t>(idx);
    copyTruncSafe(_snortyTargetSsid, sizeof(_snortyTargetSsid), _aps[idx].ssid);
    memcpy(_snortyTargetBssid, _aps[idx].bssid, 6);
    _snortyTargetRssi = _aps[idx].rssi;
    _snortyTargetAuth = _aps[idx].authMode;
    _snortyTargetChannel = (_aps[idx].channel >= 1u && _aps[idx].channel <= 13u) ? _aps[idx].channel : 1u;
    startSniffer(_snortyTargetChannel, false);
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _lastSnortyStepMs = millis();
#endif
    return true;
}

void WifiModule::stopSnorty() {
    if (_snortyActive) {
        _snortyActive = false;
        stopSniffer();
    }
}

bool WifiModule::selectNextSnortyTarget() {
    if (_apCount == 0) {
        return false;
    }
    const size_t next = (_snortyTargetIdx < 0) ? 0u : ((static_cast<size_t>(_snortyTargetIdx) + 1u) % _apCount);
    _snortyTargetIdx = static_cast<int32_t>(next);
    copyTruncSafe(_snortyTargetSsid, sizeof(_snortyTargetSsid), _aps[next].ssid);
    memcpy(_snortyTargetBssid, _aps[next].bssid, 6);
    _snortyTargetRssi = _aps[next].rssi;
    _snortyTargetAuth = _aps[next].authMode;
    _snortyTargetChannel = (_aps[next].channel >= 1u && _aps[next].channel <= 13u) ? _aps[next].channel : 1u;
    if (_snortyActive) {
        setChannel(_snortyTargetChannel);
    }
    return true;
}

float WifiModule::snortyTargetDistanceM() const {
    return estimateDistanceMeters(_snortyTargetRssi);
}

const char* WifiModule::snortyCurrentLine() const {
    return snortyDialogue(_snortyDialogueIdx);
}

void WifiModule::stepSnorty(uint32_t nowMs) {
    if (!_snortyActive) {
        return;
    }
    if (static_cast<uint32_t>(nowMs - _lastSnortyStepMs) >= WIFI_SNORTY_STEP_MS) {
        _lastSnortyStepMs = nowMs;
        _snortyDialogueIdx = static_cast<uint8_t>((_snortyDialogueIdx + 1u) % 6u);
        if (!_scanning && !_sniffing && _apCount > 0) {
            const uint8_t ch = (_snortyTargetChannel >= 1u && _snortyTargetChannel <= 13u)
                                   ? _snortyTargetChannel
                                   : 1u;
            startSniffer(ch, false);
        }
    }
}

void WifiModule::setWpsCoexCallback(WpsCoexCallback cb, void* ctx) {
    _wpsCoexCb = cb;
    _wpsCoexCtx = ctx;
}

bool WifiModule::startWpsPbc() {
    if (!_enabled || !_connected || _impl == nullptr) {
        return false;
    }
    stopSnorty();
    stopSniffer();
    stopLanScan();
    clearWpsTempRam();

#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_scanning) {
        WiFi.scanDelete();
        _scanning = false;
    }
    if (_wpsCoexCb != nullptr) {
        _wpsCoexCb(_wpsCoexCtx, true);
    }
    WiFi.mode(WIFI_MODE_STA);
    WiFi.disconnect(false, false);

    esp_wps_config_t config;
    memset(&config, 0, sizeof(config));
    config.wps_type = WPS_TYPE_PBC;
    snprintf(config.factory_info.manufacturer, sizeof(config.factory_info.manufacturer), "ESPRESSIF");
    snprintf(config.factory_info.model_number, sizeof(config.factory_info.model_number), "%s", CONFIG_IDF_TARGET);
    snprintf(config.factory_info.model_name, sizeof(config.factory_info.model_name), "BOBO-S3");
    snprintf(config.factory_info.device_name, sizeof(config.factory_info.device_name), "BOBO-S3");
    snprintf(config.pin, sizeof(config.pin), "00000000");

    _impl->wpsSuccessFlag = false;
    _impl->wpsFailedFlag = false;
    _impl->wpsTimeoutFlag = false;

    const esp_err_t enErr = esp_wifi_wps_enable(&config);
    if (enErr != ESP_OK) {
        _lastError = static_cast<int32_t>(enErr);
        _wpsState = WifiWpsState::FAILED;
        if (_wpsCoexCb != nullptr) {
            _wpsCoexCb(_wpsCoexCtx, false);
        }
        return false;
    }
    const esp_err_t stErr = esp_wifi_wps_start(0);
    if (stErr != ESP_OK) {
        esp_wifi_wps_disable();
        _lastError = static_cast<int32_t>(stErr);
        _wpsState = WifiWpsState::FAILED;
        if (_wpsCoexCb != nullptr) {
            _wpsCoexCb(_wpsCoexCtx, false);
        }
        return false;
    }
    _wpsState = WifiWpsState::LISTENING_PBC;
    _wpsStartMs = millis();
    return true;
#else
    return false;
#endif
}

void WifiModule::stopWpsPbc() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_wpsState == WifiWpsState::LISTENING_PBC) {
        esp_wifi_wps_disable();
        if (_wpsCoexCb != nullptr) {
            _wpsCoexCb(_wpsCoexCtx, false);
        }
    }
#endif
    if (_wpsState == WifiWpsState::LISTENING_PBC) {
        _wpsState = WifiWpsState::IDLE;
    }
}

void WifiModule::handleWpsSuccess(const char* ssid, const char* pass) {
    _wpsResult = WifiWpsResult{};
    _wpsResult.valid = true;
    _wpsResult.pendingPrompt = true;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    _wpsResult.capturedAtMs = millis();
#endif
    copyTruncSafe(_wpsResult.ssid, sizeof(_wpsResult.ssid), ssid);
    copyTruncSafe(_wpsResult.pass, sizeof(_wpsResult.pass), pass);

    if (_storage.isSdMounted()) {
        _storage.mkdir(StorageTarget::SD, "/wps");
        char pathBuf[64] = {};
        snprintf(pathBuf, sizeof(pathBuf), "/wps/wps_%lu.txt", static_cast<unsigned long>(_wpsResult.capturedAtMs));
        char body[160] = {};
        snprintf(body, sizeof(body), "ssid=%s\npassphrase=%s\ncaptured_ms=%lu\n", _wpsResult.ssid, _wpsResult.pass,
                 static_cast<unsigned long>(_wpsResult.capturedAtMs));
        if (_storage.writeTextFile(StorageTarget::SD, pathBuf, body, false)) {
            copyTruncSafe(_wpsResult.sdPath, sizeof(_wpsResult.sdPath), pathBuf);
            _wpsResult.savedToSd = true;
            _wpsResult.passCleared = true;
            wipeSensitiveBuffer(_wpsResult.pass, sizeof(_wpsResult.pass));
        }
        wipeSensitiveBuffer(body, sizeof(body));
    }

    _wpsState = WifiWpsState::SUCCESS_WAIT_CHOICE;
    if (_wpsCoexCb != nullptr) {
        _wpsCoexCb(_wpsCoexCtx, false);
    }
}

void WifiModule::clearWpsTempRam() {
    wipeSensitiveBuffer(_wpsResult.pass, sizeof(_wpsResult.pass));
    wipeSensitiveBuffer(_wpsResult.ssid, sizeof(_wpsResult.ssid));
    _wpsResult = WifiWpsResult{};
    if (_wpsState != WifiWpsState::LISTENING_PBC) {
        _wpsState = WifiWpsState::IDLE;
    }
}

bool WifiModule::connectSta(const char* ssid, const char* pass) {
    if (!_enabled || !_connected || ssid == nullptr || ssid[0] == '\0') {
        return false;
    }
    stopSnorty();
    stopSniffer();
    stopWpsPbc();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    const wifi_mode_t cur = WiFi.getMode();
    if (cur == WIFI_MODE_NULL) {
        WiFi.mode(WIFI_STA);
    } else if (cur == WIFI_AP) {
        WiFi.mode(WIFI_AP_STA);
    }
    WiFi.begin(ssid, (pass != nullptr) ? pass : "");
    _staConnecting = true;
    _staConnectStartMs = millis();
    return true;
#else
    (void)pass;
    return false;
#endif
}

void WifiModule::disconnectSta() {
    stopLanScan();
    _staConnecting = false;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    WiFi.disconnect(false, false);
#endif
}

bool WifiModule::isStaConnected() const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    return WiFi.status() == WL_CONNECTED;
#else
    return false;
#endif
}

void WifiModule::staIpStr(char* out, size_t outLen) const {
    if (out == nullptr || outLen == 0) {
        return;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (WiFi.status() == WL_CONNECTED) {
        snprintf(out, outLen, "%s", WiFi.localIP().toString().c_str());
        return;
    }
#endif
    snprintf(out, outLen, "0.0.0.0");
}

bool WifiModule::startLanScan() {
    if (!_enabled || !_connected || _impl == nullptr || !isStaConnected()) {
        return false;
    }
    stopSnorty();
    stopSniffer();
    stopWpsPbc();
    _impl->lanHostCount = 0;
    _lanScanNextHost = 1;
    _lanScanTotalAlive = 0;
    _lanScanning = true;
    return true;
}

void WifiModule::stopLanScan() {
    _lanScanning = false;
}

void WifiModule::stepLanScan(uint32_t nowMs) {
    (void)nowMs;
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (!_lanScanning || _impl == nullptr || WiFi.status() != WL_CONNECTED) {
        _lanScanning = false;
        return;
    }
    if (_lanScanNextHost >= 255u) {
        _lanScanning = false;
        return;
    }

    const IPAddress local = WiFi.localIP();
    const uint8_t host = _lanScanNextHost++;
    if (host == local[3]) {
        return;
    }

    const IPAddress targetIp(local[0], local[1], local[2], host);
    WiFiClient probeClient;
    const uint32_t t0 = millis();
    const bool port80 = probeClient.connect(targetIp, 80, 28);
    const uint32_t dt = static_cast<uint32_t>(millis() - t0);
    probeClient.stop();

    if (!port80 && dt >= 22u) {
        return;
    }

    WifiLanHost item{};
    snprintf(item.ip, sizeof(item.ip), "%u.%u.%u.%u", targetIp[0], targetIp[1], targetIp[2], targetIp[3]);
    item.latencyMs = (dt > 0u) ? dt : 1u;
    item.alive = true;
    if (port80 && item.portCount < 6u) {
        item.ports[item.portCount++] = 80u;
    }

    static constexpr uint16_t kExtraPorts[] = {22u, 443u, 8080u, 554u, 3389u};
    for (size_t p = 0; p < sizeof(kExtraPorts) / sizeof(kExtraPorts[0]) && item.portCount < 6u; ++p) {
        WiFiClient c;
        if (c.connect(targetIp, kExtraPorts[p], 18)) {
            item.ports[item.portCount++] = kExtraPorts[p];
        }
        c.stop();
    }

    _lanScanTotalAlive++;
    if (_impl->lanHostCount < MAX_LAN_HOSTS) {
        _impl->lanHosts[_impl->lanHostCount++] = item;
    }
#endif
}

size_t WifiModule::copyLanHosts(WifiLanHost* out, size_t maxCount) const {
    if (out == nullptr || maxCount == 0 || _impl == nullptr) {
        return 0;
    }
    const size_t n = (_impl->lanHostCount < maxCount) ? _impl->lanHostCount : maxCount;
    for (size_t i = 0; i < n; ++i) {
        out[i] = _impl->lanHosts[i];
    }
    return n;
}

uint8_t WifiModule::lanScanProgressPct() const {
    if (!_lanScanning) {
        return (_lanScanNextHost > 1u) ? 100u : 0u;
    }
    const uint32_t pct = (static_cast<uint32_t>(_lanScanNextHost) * 100u) / 255u;
    return static_cast<uint8_t>((pct > 100u) ? 100u : pct);
}

const char* WifiModule::mascotHint() const {
    if (_impl != nullptr && _impl->deauth.alertActive) {
        return "deauth";
    }
    if (_wpsState == WifiWpsState::LISTENING_PBC) {
        return "wps";
    }
    if (_snortyActive) {
        return "snorty";
    }
    if (_lanScanning) {
        return "lan";
    }
    if (_sniffing || _scanning) {
        return "wifi";
    }
    return nullptr;
}

#if defined(UNIT_TEST)
void WifiModule::seedMockTestData(bool connected, size_t apCount, const WifiApRecord* aps) {
    _connected = connected;
    _apCount = (apCount < MAX_APS) ? apCount : MAX_APS;
    for (size_t i = 0; i < _apCount && aps != nullptr; ++i) {
        _aps[i] = aps[i];
    }
}
#endif

#else

float WifiModule::estimateDistanceMeters(int32_t rssi, int32_t txPowerDbm) {
    (void)rssi;
    (void)txPowerDbm;
    return 999.0f;
}
const char* WifiModule::distanceZone(float meters) {
    (void)meters;
    return ">30m";
}
const char* WifiModule::authLabel(uint8_t authMode) {
    (void)authMode;
    return "SEC";
}
const char* WifiModule::securityRating(uint8_t authMode) {
    (void)authMode;
    return "STRONG";
}
bool WifiModule::isDeauthWindowAlert(uint32_t countInWindow, uint32_t threshold) {
    return countInWindow > threshold;
}
const char* WifiModule::snortyDialogue(uint8_t index) {
    (void)index;
    return "Wi-Fi disabled";
}

WifiModule::WifiModule(StorageDriver& storage) {
    (void)storage;
}
WifiModule::~WifiModule() = default;
bool WifiModule::init() {
    _enabled = false;
    return false;
}
void WifiModule::update() {}
ModuleStatus WifiModule::status() const {
    ModuleStatus st;
    st.state = ModuleState::STATE_DISABLED;
    snprintf(st.summary, sizeof(st.summary), "compile-time disabled");
    return st;
}
void WifiModule::setEnabled(bool en) {
    (void)en;
    _enabled = false;
}
bool WifiModule::isConnected() const { return false; }
bool WifiModule::isBusy() const { return false; }
size_t WifiModule::actionCount() const { return 0; }
const char* WifiModule::actionLabel(size_t idx) const {
    (void)idx;
    return "";
}
bool WifiModule::triggerAction(size_t idx, char* outMsg, size_t outLen) {
    (void)idx;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Wi-Fi disabled");
    }
    return false;
}
bool WifiModule::executeCommand(const char* cmd, char* outMsg, size_t outLen) {
    (void)cmd;
    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Wi-Fi disabled");
    }
    return false;
}

#endif
