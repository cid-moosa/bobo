#include "psram_allocator.h"

#include <cstring>

#if !defined(UNIT_TEST)
#include <Arduino.h>
#include <esp_heap_caps.h>
#else
#include <cstdlib>
#endif

namespace {

PsramStats s_stats = {};

#if defined(UNIT_TEST)
bool s_mockPsramAvailable = true;
bool s_mockPsramFail = false;
#endif

void setRegion(AllocRegion* outRegion, AllocRegion region) {
    if (outRegion != nullptr) {
        *outRegion = region;
    }
}

}  // namespace

bool PsramAllocator::isPsramAvailable() {
#if !defined(UNIT_TEST)
    return psramFound();
#else
    return s_mockPsramAvailable;
#endif
}

void* PsramAllocator::alloc(size_t size, bool allowDramFallback, AllocRegion* outRegion) {
    if (size == 0) {
        ++s_stats.failedAllocs;
        setRegion(outRegion, AllocRegion::NONE);
        return nullptr;
    }

#if !defined(UNIT_TEST)
    if (psramFound()) {
        void* ptr = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (ptr != nullptr) {
            ++s_stats.psramAllocs;
            setRegion(outRegion, AllocRegion::PSRAM);
            return ptr;
        }
    }
    if (allowDramFallback) {
        void* ptr = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (ptr != nullptr) {
            ++s_stats.dramFallbacks;
            setRegion(outRegion, AllocRegion::INTERNAL_DRAM);
            return ptr;
        }
    }
#else
    if (s_mockPsramAvailable && !s_mockPsramFail) {
        void* ptr = std::malloc(size);
        if (ptr != nullptr) {
            ++s_stats.psramAllocs;
            setRegion(outRegion, AllocRegion::PSRAM);
            return ptr;
        }
    }
    if (allowDramFallback) {
        void* ptr = std::malloc(size);
        if (ptr != nullptr) {
            ++s_stats.dramFallbacks;
            setRegion(outRegion, AllocRegion::INTERNAL_DRAM);
            return ptr;
        }
    }
#endif

    ++s_stats.failedAllocs;
    setRegion(outRegion, AllocRegion::NONE);
    return nullptr;
}

void* PsramAllocator::calloc(size_t count, size_t elemSize, bool allowDramFallback,
                             AllocRegion* outRegion) {
    if (count == 0 || elemSize == 0 || count > (SIZE_MAX / elemSize)) {
        ++s_stats.failedAllocs;
        setRegion(outRegion, AllocRegion::NONE);
        return nullptr;
    }
    const size_t totalSize = count * elemSize;
    void* ptr = alloc(totalSize, allowDramFallback, outRegion);
    if (ptr != nullptr) {
        std::memset(ptr, 0, totalSize);
    }
    return ptr;
}

void* PsramAllocator::realloc(void* ptr, size_t newSize, bool allowDramFallback,
                              AllocRegion* outRegion) {
    if (ptr == nullptr) {
        return alloc(newSize, allowDramFallback, outRegion);
    }
    if (newSize == 0) {
        free(ptr);
        setRegion(outRegion, AllocRegion::NONE);
        return nullptr;
    }

#if !defined(UNIT_TEST)
    if (psramFound()) {
        void* nextPtr = heap_caps_realloc(ptr, newSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (nextPtr != nullptr) {
            ++s_stats.psramAllocs;
            setRegion(outRegion, AllocRegion::PSRAM);
            return nextPtr;
        }
    }
    if (allowDramFallback) {
        void* nextPtr = heap_caps_realloc(ptr, newSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (nextPtr != nullptr) {
            ++s_stats.dramFallbacks;
            setRegion(outRegion, AllocRegion::INTERNAL_DRAM);
            return nextPtr;
        }
    }
#else
    if (s_mockPsramAvailable && !s_mockPsramFail) {
        void* nextPtr = std::realloc(ptr, newSize);
        if (nextPtr != nullptr) {
            ++s_stats.psramAllocs;
            setRegion(outRegion, AllocRegion::PSRAM);
            return nextPtr;
        }
    }
    if (allowDramFallback) {
        void* nextPtr = std::realloc(ptr, newSize);
        if (nextPtr != nullptr) {
            ++s_stats.dramFallbacks;
            setRegion(outRegion, AllocRegion::INTERNAL_DRAM);
            return nextPtr;
        }
    }
#endif

    ++s_stats.failedAllocs;
    setRegion(outRegion, AllocRegion::NONE);
    return nullptr;
}

void PsramAllocator::free(void* ptr) {
    if (ptr == nullptr) {
        return;
    }
    ++s_stats.frees;
#if !defined(UNIT_TEST)
    heap_caps_free(ptr);
#else
    std::free(ptr);
#endif
}

PsramStats PsramAllocator::stats() {
    return s_stats;
}

void PsramAllocator::resetStats() {
    s_stats = PsramStats{};
}

#if defined(UNIT_TEST)
void PsramAllocator::setMockPsramAvailable(bool available) {
    s_mockPsramAvailable = available;
}

void PsramAllocator::setMockPsramFail(bool shouldFail) {
    s_mockPsramFail = shouldFail;
}
#endif
