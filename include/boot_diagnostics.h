#pragma once

#include <cstddef>

#include "bus_manager.h"
#include "config_manager.h"
#include "module_registry.h"

#if !defined(UNIT_TEST)
#include <Print.h>
#endif

class BootDiagnostics {
  public:
#if !defined(UNIT_TEST)
    static void printBanner(Print& out, const ConfigManager& cfg,
                            const BusManager& bus,
                            const ModuleRegistry& registry);
#endif

    static size_t formatSummary(char* buf, size_t bufLen,
                                const ConfigManager& cfg,
                                const BusManager& bus,
                                const ModuleRegistry& registry);
};
