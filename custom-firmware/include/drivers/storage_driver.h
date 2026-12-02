#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "bus_manager.h"
#include "pin_guardrails.h"

#ifndef SENTINEL_DRIVER_STATUS_DEFINED
#define SENTINEL_DRIVER_STATUS_DEFINED
struct DriverStatus {
    bool initialized = false;
    bool connected = false;
    char summary[64] = {};
};
#endif

enum class StorageTarget : uint8_t {
    LITTLEFS = 0,
    SD = 1
};

struct StorageEntry {
    char name[64] = {};
    uint64_t size = 0;
    bool isDir = false;
};

class StorageDriver {
  public:
    using Status = DriverStatus;
    using LineCallback = bool (*)(const char* line, void* ctx);

    StorageDriver();
    ~StorageDriver();

    StorageDriver(const StorageDriver&) = delete;
    StorageDriver& operator=(const StorageDriver&) = delete;

    bool init();
    bool init(const PinConfig& pins);
    bool init(BusManager& bus, const PinConfig& pins);
    void update();
    DriverStatus status() const;
    bool isConnected() const;

    bool isLittleFsMounted() const { return _lfsMounted; }
    bool isSdMounted() const { return _sdMounted; }
    bool probeSd();
    void unmountSd();

    uint64_t totalBytes(StorageTarget target) const;
    uint64_t usedBytes(StorageTarget target) const;
    uint64_t freeBytes(StorageTarget target) const;

    bool exists(StorageTarget target, const char* path);
    bool mkdir(StorageTarget target, const char* path);
    bool remove(StorageTarget target, const char* path);

    bool readFile(StorageTarget target, const char* path, uint8_t* outBuf, size_t maxLen, size_t* outRead);
    bool readFileChunk(StorageTarget target, const char* path, uint64_t offset, uint8_t* outBuf, size_t maxLen,
                       size_t* outRead, bool* outEof = nullptr);
    bool readTextFile(StorageTarget target, const char* path, std::string& outContent, size_t maxBytes = 65536);
    bool streamLines(StorageTarget target, const char* path, LineCallback cb, void* ctx);

    bool writeFile(StorageTarget target, const char* path, const uint8_t* data, size_t len, bool append = false);
    bool writeTextFile(StorageTarget target, const char* path, const char* text, bool append = false);
    bool listDir(StorageTarget target, const char* dirPath, std::vector<StorageEntry>& outEntries,
                 size_t maxEntries = 64);

  private:
    bool mountLittleFs();
    bool mountSdInternal();
    const char* normalizePath(const char* path, char* scratch, size_t scratchLen) const;

    BusManager* _bus = nullptr;
    int8_t _sdCsPin = -1;
    bool _initialized = false;
    bool _lfsMounted = false;
    bool _sdMounted = false;
    uint64_t _sdTotalBytes = 0;

    struct Impl;
    Impl* _impl = nullptr;
};
