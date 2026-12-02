#pragma once

#include <cstddef>
#include <cstdint>

enum class AllocRegion : uint8_t {
    NONE = 0,
    PSRAM,
    INTERNAL_DRAM
};

struct PsramStats {
    uint32_t psramAllocs = 0;
    uint32_t dramFallbacks = 0;
    uint32_t failedAllocs = 0;
    uint32_t frees = 0;
};

class PsramAllocator {
  public:
    static bool isPsramAvailable();

    static void* alloc(size_t size, bool allowDramFallback = true,
                       AllocRegion* outRegion = nullptr);
    static void* calloc(size_t count, size_t elemSize,
                        bool allowDramFallback = true,
                        AllocRegion* outRegion = nullptr);
    static void* realloc(void* ptr, size_t newSize,
                         bool allowDramFallback = true,
                         AllocRegion* outRegion = nullptr);
    static void free(void* ptr);

    static PsramStats stats();
    static void resetStats();

#ifdef UNIT_TEST
    static void setMockPsramAvailable(bool available);
    static void setMockPsramFail(bool shouldFail);
#endif
};
