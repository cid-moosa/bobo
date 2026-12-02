#include "boot_diagnostics.h"

#include <cstdio>

#include "config.h"

#if !defined(UNIT_TEST)
#include <Arduino.h>
#include <Esp.h>
#endif

#if !defined(UNIT_TEST)
void BootDiagnostics::printBanner(Print& out, const ConfigManager& cfg,
                                  const BusManager& bus,
                                  const ModuleRegistry& registry) {
    char buf[768];
    formatSummary(buf, sizeof(buf), cfg, bus, registry);
    out.print(buf);
}
#endif

size_t BootDiagnostics::formatSummary(char* buf, size_t bufLen,
                                      const ConfigManager& cfg,
                                      const BusManager& bus,
                                      const ModuleRegistry& registry) {
    if (buf == nullptr || bufLen == 0) {
        return 0;
    }

#if !defined(UNIT_TEST)
    const char* chipModel = ESP.getChipModel();
    const uint32_t cpuMHz = ESP.getCpuFreqMHz();
    const uint32_t flashBytes = ESP.getFlashChipSize();
    const uint32_t psramTotal = ESP.getPsramSize();
    const uint32_t psramFree = ESP.getFreePsram();
    const uint32_t heapFree = ESP.getFreeHeap();
#else
    const char* chipModel = "ESP32-S3 (UNIT_TEST)";
    const uint32_t cpuMHz = 240U;
    const uint32_t flashBytes = 16777216U;
    const uint32_t psramTotal = 8388608U;
    const uint32_t psramFree = 8388608U;
    const uint32_t heapFree = 327680U;
#endif

    IModule* visible[ModuleRegistry::MAX_MODULES] = {nullptr};
    const size_t visCount =
        registry.getVisibleModules(visible, ModuleRegistry::MAX_MODULES);

    int written = std::snprintf(
        buf, bufLen,
        "=== %s v%s (%s) ===\n"
        "Chip: %s @ %lu MHz | Flash: %lu MB | PSRAM: %lu/%lu KB free | Heap: %lu KB\n"
        "Buses: SPI2=%s SPI3=%s I2C0=%s (%lu Hz)\n"
        "Modules (%u/%u active):",
        SENTINEL_FW_NAME, SENTINEL_FW_VERSION, SENTINEL_HW_TARGET,
        chipModel != nullptr ? chipModel : "unknown",
        static_cast<unsigned long>(cpuMHz),
        static_cast<unsigned long>(flashBytes / (1024UL * 1024UL)),
        static_cast<unsigned long>(psramFree / 1024UL),
        static_cast<unsigned long>(psramTotal / 1024UL),
        static_cast<unsigned long>(heapFree / 1024UL),
        bus.isInitialized(BusId::SPI2_FSPI) ? "OK" : "OFF",
        bus.isInitialized(BusId::SPI3_HSPI) ? "OK" : "OFF",
        bus.isInitialized(BusId::I2C0_WIRE) ? "OK" : "OFF",
        static_cast<unsigned long>(cfg.i2cFreqHz()),
        static_cast<unsigned>(visCount),
        static_cast<unsigned>(registry.count()));

    if (written < 0) {
        buf[0] = '\0';
        return 0;
    }

    size_t offset = (static_cast<size_t>(written) < bufLen)
                        ? static_cast<size_t>(written)
                        : (bufLen - 1);

    for (size_t i = 0; i < visCount && offset + 1 < bufLen; ++i) {
        const char* modId = (visible[i] != nullptr && visible[i]->id() != nullptr)
                                ? visible[i]->id()
                                : "?";
        const int n = std::snprintf(buf + offset, bufLen - offset, " %s", modId);
        if (n <= 0) {
            break;
        }
        offset += (static_cast<size_t>(n) < (bufLen - offset))
                      ? static_cast<size_t>(n)
                      : (bufLen - offset - 1);
    }

    if (offset + 1 < bufLen) {
        buf[offset++] = '\n';
        buf[offset] = '\0';
    } else {
        buf[bufLen - 1] = '\0';
    }
    return offset;
}
