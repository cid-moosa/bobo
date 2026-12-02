#include "modules/wifi_module.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "psram_allocator.h"

#if ENABLE_MODULE_WIFI

#if !defined(UNIT_TEST) && defined(ARDUINO)
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#endif

namespace {

#if !defined(UNIT_TEST) && defined(ARDUINO)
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

constexpr uint32_t WIFI_SCAN_TIMEOUT_MS = 12000;
constexpr uint32_t WIFI_HOP_INTERVAL_MS = 250;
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
#if !defined(UNIT_TEST) && defined(ARDUINO)
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    wifi_event_id_t eventId = 0;
    bool eventRegistered = false;
    volatile bool scanDoneFlag = false;
    uint32_t scanStartMs = 0;
    uint32_t lastHopMs = 0;
    char lastPcapPath[64] = {};
#endif
};

#if !defined(UNIT_TEST) && defined(ARDUINO)
namespace {

WifiModule* s_wifiSnifferOwner = nullptr;
portMUX_TYPE s_ownerLock = portMUX_INITIALIZER_UNLOCKED;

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
    return _scanning || _sniffing;
}

void WifiModule::stopAllOperations() {
    stopSniffer();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_scanning) {
        WiFi.scanDelete();
        _scanning = false;
    }
#else
    _scanning = false;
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
        }
        if (isEapol) {
            owner->_stats.eapolPackets++;
        }
        if (hasPmkid) {
            owner->_stats.pmkidCount++;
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
    } else if (_sniffing) {
        st.state = ModuleState::ACTIVE;
        const WifiSnifferStats snap = snifferStats();
        snprintf(st.summary, sizeof(st.summary), "SNIFF ch%u pkt:%lu eap:%lu",
                 static_cast<unsigned>(snap.currentChannel), static_cast<unsigned long>(snap.totalPackets),
                 static_cast<unsigned long>(snap.eapolPackets));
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
    return 4;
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
        if (_impl != nullptr) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
            portENTER_CRITICAL(&_impl->lock);
#endif
            _stats = WifiSnifferStats{};
            _impl->pcapHead = 0;
            _impl->pcapTail = 0;
            _impl->pcapUsed = 0;
#if !defined(UNIT_TEST) && defined(ARDUINO)
            portEXIT_CRITICAL(&_impl->lock);
#endif
        }
        if (outMsg != nullptr && outLen > 0) {
            snprintf(outMsg, outLen, "Wi-Fi buffers cleared");
        }
        return true;
    }

    if (outMsg != nullptr && outLen > 0) {
        snprintf(outMsg, outLen, "Cmds: scan|sniff|stop|ch <1-13>|hop on/off|save|list|stats|clear");
    }
    return false;
}

#else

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
