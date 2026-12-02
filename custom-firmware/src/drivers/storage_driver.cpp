#include "drivers/storage_driver.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

#if !defined(UNIT_TEST) && defined(ARDUINO)
#ifndef DISABLE_FS_H_WARNING
#define DISABLE_FS_H_WARNING
#endif
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <SdFat.h>
#endif

struct StorageDriver::Impl {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    SdFs sd;
#else
    uint8_t unused = 0;
#endif
};

StorageDriver::StorageDriver() = default;

StorageDriver::~StorageDriver() {
    unmountSd();
    delete _impl;
    _impl = nullptr;
}

bool StorageDriver::init() {
    BusManager& bus = BusManager::instance();
    return init(bus, bus.activePins());
}

bool StorageDriver::init(const PinConfig& pins) {
    return init(BusManager::instance(), pins);
}

bool StorageDriver::init(BusManager& bus, const PinConfig& pins) {
    _bus = &bus;
    _sdCsPin = pins.sdCs;
    if (_impl == nullptr) {
        _impl = new Impl();
    }

    _lfsMounted = mountLittleFs();
    _sdMounted = mountSdInternal();
    _initialized = true;
    return _lfsMounted || _sdMounted;
}

void StorageDriver::update() {
    // Non-blocking periodic maintenance hook; SD probing runs explicitly via probeSd().
}

DriverStatus StorageDriver::status() const {
    DriverStatus st;
    st.initialized = _initialized;
    st.connected = isConnected();
    if (!_initialized) {
        snprintf(st.summary, sizeof(st.summary), "not initialized");
    } else if (_sdMounted) {
        const uint32_t mb = static_cast<uint32_t>(_sdTotalBytes / (1024ULL * 1024ULL));
        snprintf(st.summary, sizeof(st.summary), "LFS:%s SD:OK(%luMB)", _lfsMounted ? "OK" : "NO",
                 static_cast<unsigned long>(mb));
    } else {
        snprintf(st.summary, sizeof(st.summary), "LFS:%s SD:ABSENT", _lfsMounted ? "OK" : "NO");
    }
    return st;
}

bool StorageDriver::isConnected() const {
    return _lfsMounted || _sdMounted;
}

bool StorageDriver::mountLittleFs() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (LittleFS.begin(false, "/littlefs", 10, SentinelConfig::CONFIG_FS_PARTITION)) {
        return true;
    }
    return LittleFS.begin(true, "/littlefs", 10, SentinelConfig::CONFIG_FS_PARTITION);
#else
    return false;
#endif
}

bool StorageDriver::mountSdInternal() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_impl == nullptr || _bus == nullptr || !PinGuardrails::isValidEsp32S3Gpio(_sdCsPin)) {
        return false;
    }
    if (!_bus->isInitialized(BusId::SPI2_FSPI) || _bus->spi2() == nullptr) {
        return false;
    }

    pinMode(static_cast<uint8_t>(_sdCsPin), OUTPUT);
    digitalWrite(static_cast<uint8_t>(_sdCsPin), HIGH);

    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }

    BusManager::preDeselectSpiDevices(_bus->activePins());
    SdSpiConfig sdCfg(static_cast<SdCsPin_t>(_sdCsPin), SHARED_SPI, SD_SCK_MHZ(16), _bus->spi2());
    if (!_impl->sd.begin(sdCfg)) {
        _sdTotalBytes = 0;
        return false;
    }

    uint64_t cardSectors = 0;
    if (_impl->sd.card() != nullptr) {
        cardSectors = _impl->sd.card()->sectorCount();
    }
    _sdTotalBytes = cardSectors * 512ULL;
    return true;
#else
    (void)_sdCsPin;
    return false;
#endif
}

bool StorageDriver::probeSd() {
    if (!_initialized) {
        return false;
    }
    if (_sdMounted) {
        return true;
    }
    _sdMounted = mountSdInternal();
    return _sdMounted;
}

void StorageDriver::unmountSd() {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (_sdMounted && _impl != nullptr) {
        if (_bus != nullptr && _bus->isInitialized(BusId::SPI2_FSPI)) {
            BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
            if (lock) {
                _impl->sd.end();
            }
        } else {
            _impl->sd.end();
        }
    }
#endif
    _sdMounted = false;
    _sdTotalBytes = 0;
}

const char* StorageDriver::normalizePath(const char* path, char* scratch, size_t scratchLen) const {
    if (path == nullptr || path[0] == '\0') {
        snprintf(scratch, scratchLen, "/");
        return scratch;
    }
    if (path[0] == '/') {
        snprintf(scratch, scratchLen, "%s", path);
    } else {
        snprintf(scratch, scratchLen, "/%s", path);
    }
    return scratch;
}

uint64_t StorageDriver::totalBytes(StorageTarget target) const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (target == StorageTarget::LITTLEFS) {
        return _lfsMounted ? static_cast<uint64_t>(LittleFS.totalBytes()) : 0ULL;
    }
    if (!_sdMounted || _impl == nullptr) {
        return 0ULL;
    }
    const uint64_t clusters = _impl->sd.clusterCount();
    const uint64_t sectorsPerCluster = _impl->sd.sectorsPerCluster();
    if (clusters > 0 && sectorsPerCluster > 0) {
        return clusters * sectorsPerCluster * 512ULL;
    }
    return _sdTotalBytes;
#else
    (void)target;
    return 0ULL;
#endif
}

uint64_t StorageDriver::usedBytes(StorageTarget target) const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (target == StorageTarget::LITTLEFS) {
        return _lfsMounted ? static_cast<uint64_t>(LittleFS.usedBytes()) : 0ULL;
    }
    const uint64_t total = totalBytes(StorageTarget::SD);
    const uint64_t free = freeBytes(StorageTarget::SD);
    return (total >= free) ? (total - free) : 0ULL;
#else
    (void)target;
    return 0ULL;
#endif
}

uint64_t StorageDriver::freeBytes(StorageTarget target) const {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    if (target == StorageTarget::LITTLEFS) {
        if (!_lfsMounted) {
            return 0ULL;
        }
        const uint64_t total = LittleFS.totalBytes();
        const uint64_t used = LittleFS.usedBytes();
        return (total >= used) ? (total - used) : 0ULL;
    }
    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return 0ULL;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return 0ULL;
    }
    const int32_t freeClusters = _impl->sd.freeClusterCount();
    if (freeClusters <= 0) {
        return 0ULL;
    }
    return static_cast<uint64_t>(freeClusters) * static_cast<uint64_t>(_impl->sd.sectorsPerCluster()) * 512ULL;
#else
    (void)target;
    return 0ULL;
#endif
}

bool StorageDriver::exists(StorageTarget target, const char* path) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        return _lfsMounted && LittleFS.exists(norm);
    }
    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->sd.exists(norm);
#else
    (void)target;
    (void)path;
    return false;
#endif
}

bool StorageDriver::mkdir(StorageTarget target, const char* path) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        return _lfsMounted && (LittleFS.exists(norm) || LittleFS.mkdir(norm));
    }
    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->sd.exists(norm) || _impl->sd.mkdir(norm, true);
#else
    (void)target;
    (void)path;
    return false;
#endif
}

bool StorageDriver::remove(StorageTarget target, const char* path) {
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        return _lfsMounted && LittleFS.remove(norm);
    }
    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    return _impl->sd.remove(norm);
#else
    (void)target;
    (void)path;
    return false;
#endif
}

bool StorageDriver::readFile(StorageTarget target, const char* path, uint8_t* outBuf, size_t maxLen, size_t* outRead) {
    if (outRead != nullptr) {
        *outRead = 0;
    }
    if (outBuf == nullptr || maxLen == 0) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        if (!_lfsMounted) {
            return false;
        }
        fs::File f = LittleFS.open(norm, FILE_READ);
        if (!f || f.isDirectory()) {
            return false;
        }
        const size_t n = f.read(outBuf, maxLen);
        f.close();
        if (outRead != nullptr) {
            *outRead = n;
        }
        return true;
    }

    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    FsFile f = _impl->sd.open(norm, O_RDONLY);
    if (!f || f.isDir()) {
        return false;
    }
    const int n = f.read(outBuf, maxLen);
    f.close();
    if (n < 0) {
        return false;
    }
    if (outRead != nullptr) {
        *outRead = static_cast<size_t>(n);
    }
    return true;
#else
    (void)target;
    (void)path;
    return false;
#endif
}

bool StorageDriver::readFileChunk(StorageTarget target, const char* path, uint64_t offset, uint8_t* outBuf,
                                  size_t maxLen, size_t* outRead, bool* outEof) {
    if (outRead != nullptr) {
        *outRead = 0;
    }
    if (outEof != nullptr) {
        *outEof = true;
    }
    if (outBuf == nullptr || maxLen == 0) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        if (!_lfsMounted) {
            return false;
        }
        fs::File f = LittleFS.open(norm, FILE_READ);
        if (!f || f.isDirectory()) {
            return false;
        }
        if (offset > 0 && !f.seek(static_cast<uint32_t>(offset))) {
            f.close();
            return false;
        }
        const size_t n = f.read(outBuf, maxLen);
        const bool eof = (f.available() == 0);
        f.close();
        if (outRead != nullptr) {
            *outRead = n;
        }
        if (outEof != nullptr) {
            *outEof = eof;
        }
        return true;
    }

    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    FsFile f = _impl->sd.open(norm, O_RDONLY);
    if (!f || f.isDir()) {
        return false;
    }
    if (offset > 0 && !f.seekSet(offset)) {
        f.close();
        return false;
    }
    const int n = f.read(outBuf, maxLen);
    const bool eof = (f.available() == 0);
    f.close();
    if (n < 0) {
        return false;
    }
    if (outRead != nullptr) {
        *outRead = static_cast<size_t>(n);
    }
    if (outEof != nullptr) {
        *outEof = eof;
    }
    return true;
#else
    (void)target;
    (void)path;
    (void)offset;
    return false;
#endif
}

bool StorageDriver::readTextFile(StorageTarget target, const char* path, std::string& outContent, size_t maxBytes) {
    outContent.clear();
    if (maxBytes == 0) {
        return false;
    }
    uint8_t buf[256] = {};
    uint64_t offset = 0;
    bool eof = false;
    while (!eof && outContent.size() < maxBytes) {
        const size_t toRead = (maxBytes - outContent.size() < sizeof(buf)) ? (maxBytes - outContent.size()) : sizeof(buf);
        size_t got = 0;
        if (!readFileChunk(target, path, offset, buf, toRead, &got, &eof)) {
            outContent.clear();
            return false;
        }
        if (got == 0) {
            break;
        }
        outContent.append(reinterpret_cast<const char*>(buf), got);
        offset += got;
    }
    return true;
}

bool StorageDriver::streamLines(StorageTarget target, const char* path, LineCallback cb, void* ctx) {
    if (cb == nullptr) {
        return false;
    }
    uint8_t chunk[256] = {};
    char line[512] = {};
    size_t lineLen = 0;
    uint64_t offset = 0;
    bool eof = false;
    bool stopRequested = false;

    while (!eof && !stopRequested) {
        size_t got = 0;
        if (!readFileChunk(target, path, offset, chunk, sizeof(chunk), &got, &eof)) {
            return false;
        }
        if (got == 0) {
            break;
        }
        offset += got;
        for (size_t i = 0; i < got; ++i) {
            const char c = static_cast<char>(chunk[i]);
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                line[lineLen] = '\0';
                if (!cb(line, ctx)) {
                    stopRequested = true;
                    break;
                }
                lineLen = 0;
            } else if (lineLen + 1 < sizeof(line)) {
                line[lineLen++] = c;
            }
        }
    }

    if (!stopRequested && lineLen > 0) {
        line[lineLen] = '\0';
        cb(line, ctx);
    }
    return true;
}

bool StorageDriver::writeFile(StorageTarget target, const char* path, const uint8_t* data, size_t len, bool append) {
    if (data == nullptr && len > 0) {
        return false;
    }
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(path, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        if (!_lfsMounted) {
            return false;
        }
        fs::File f = LittleFS.open(norm, append ? FILE_APPEND : FILE_WRITE);
        if (!f) {
            return false;
        }
        const size_t written = (len > 0) ? f.write(data, len) : 0;
        f.close();
        return written == len;
    }

    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    const oflag_t flags = append ? (O_WRONLY | O_CREAT | O_APPEND) : (O_WRONLY | O_CREAT | O_TRUNC);
    FsFile f = _impl->sd.open(norm, flags);
    if (!f) {
        return false;
    }
    const size_t written = (len > 0) ? f.write(data, len) : 0;
    f.close();
    return written == len;
#else
    (void)target;
    (void)path;
    (void)append;
    return false;
#endif
}

bool StorageDriver::writeTextFile(StorageTarget target, const char* path, const char* text, bool append) {
    if (text == nullptr) {
        return false;
    }
    return writeFile(target, path, reinterpret_cast<const uint8_t*>(text), strlen(text), append);
}

bool StorageDriver::listDir(StorageTarget target, const char* dirPath, std::vector<StorageEntry>& outEntries,
                            size_t maxEntries) {
    outEntries.clear();
#if !defined(UNIT_TEST) && defined(ARDUINO)
    char norm[192] = {};
    normalizePath(dirPath, norm, sizeof(norm));
    if (target == StorageTarget::LITTLEFS) {
        if (!_lfsMounted) {
            return false;
        }
        fs::File dir = LittleFS.open(norm);
        if (!dir || !dir.isDirectory()) {
            return false;
        }
        fs::File entry = dir.openNextFile();
        while (entry && outEntries.size() < maxEntries) {
            StorageEntry item;
            const char* name = entry.name();
            snprintf(item.name, sizeof(item.name), "%s", name ? name : "");
            item.isDir = entry.isDirectory();
            item.size = item.isDir ? 0ULL : static_cast<uint64_t>(entry.size());
            outEntries.push_back(item);
            entry.close();
            entry = dir.openNextFile();
        }
        dir.close();
        return true;
    }

    if (!_sdMounted || _impl == nullptr || _bus == nullptr) {
        return false;
    }
    BusLock lock(*_bus, BusId::SPI2_FSPI, SentinelConfig::BUS_MUTEX_TIMEOUT_MS);
    if (!lock) {
        return false;
    }
    FsFile dir = _impl->sd.open(norm, O_RDONLY);
    if (!dir || !dir.isDir()) {
        return false;
    }
    FsFile entry;
    while (entry.openNext(&dir, O_RDONLY) && outEntries.size() < maxEntries) {
        StorageEntry item;
        entry.getName(item.name, sizeof(item.name));
        item.isDir = entry.isDir();
        item.size = item.isDir ? 0ULL : entry.fileSize();
        outEntries.push_back(item);
        entry.close();
    }
    dir.close();
    return true;
#else
    (void)target;
    (void)dirPath;
    (void)maxEntries;
    return false;
#endif
}
