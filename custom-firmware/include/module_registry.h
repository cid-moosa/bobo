#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "module_interface.h"

class ModuleRegistry {
  public:
    static constexpr size_t MAX_MODULES = 16;

    static ModuleRegistry& instance();

    ModuleRegistry() = default;

    bool registerModule(IModule* mod);
    size_t initAll();
    void updateAll();

    std::vector<IModule*> getVisibleModules() const;
    size_t getVisibleModules(IModule** outList, size_t maxCount) const;
    size_t getAllModules(IModule** outList, size_t maxCount) const;

    IModule* findModule(const char* id) const;
    IModule* findById(const char* id) const;
    bool setModuleEnabled(const char* id, bool enabled);

    size_t count() const;
    void clear();

  private:
    IModule* _modules[MAX_MODULES] = {nullptr};
    size_t _count = 0;
};
