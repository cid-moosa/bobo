#include "module_registry.h"

#include <cstring>

ModuleRegistry& ModuleRegistry::instance() {
    static ModuleRegistry inst;
    return inst;
}

bool ModuleRegistry::registerModule(IModule* mod) {
    if (mod == nullptr || mod->id() == nullptr || mod->id()[0] == '\0') {
        return false;
    }
    if (findModule(mod->id()) != nullptr) {
        return false;
    }
    if (_count >= MAX_MODULES) {
        return false;
    }
    _modules[_count++] = mod;
    return true;
}

size_t ModuleRegistry::initAll() {
    size_t initialized = 0;
    for (size_t i = 0; i < _count; ++i) {
        IModule* mod = _modules[i];
        if (mod == nullptr || !mod->isEnabled()) {
            continue;
        }
        if (mod->init()) {
            ++initialized;
        }
    }
    return initialized;
}

void ModuleRegistry::updateAll() {
    for (size_t i = 0; i < _count; ++i) {
        IModule* mod = _modules[i];
        if (mod != nullptr && mod->isEnabled() && mod->isConnected()) {
            mod->update();
        }
    }
}

std::vector<IModule*> ModuleRegistry::getVisibleModules() const {
    std::vector<IModule*> visible;
    visible.reserve(_count);
    for (size_t i = 0; i < _count; ++i) {
        IModule* mod = _modules[i];
        if (mod != nullptr && mod->isEnabled() && mod->isConnected()) {
            visible.push_back(mod);
        }
    }
    return visible;
}

size_t ModuleRegistry::getVisibleModules(IModule** outList, size_t maxCount) const {
    if (outList == nullptr || maxCount == 0) {
        return 0;
    }
    size_t written = 0;
    for (size_t i = 0; i < _count && written < maxCount; ++i) {
        IModule* mod = _modules[i];
        if (mod != nullptr && mod->isEnabled() && mod->isConnected()) {
            outList[written++] = mod;
        }
    }
    return written;
}

size_t ModuleRegistry::getAllModules(IModule** outList, size_t maxCount) const {
    if (outList == nullptr || maxCount == 0) {
        return 0;
    }
    size_t written = 0;
    for (size_t i = 0; i < _count && written < maxCount; ++i) {
        if (_modules[i] != nullptr) {
            outList[written++] = _modules[i];
        }
    }
    return written;
}

IModule* ModuleRegistry::findModule(const char* id) const {
    if (id == nullptr || id[0] == '\0') {
        return nullptr;
    }
    for (size_t i = 0; i < _count; ++i) {
        IModule* mod = _modules[i];
        if (mod != nullptr && mod->id() != nullptr &&
            std::strcmp(mod->id(), id) == 0) {
            return mod;
        }
    }
    return nullptr;
}

IModule* ModuleRegistry::findById(const char* id) const {
    return findModule(id);
}

bool ModuleRegistry::setModuleEnabled(const char* id, bool enabled) {
    IModule* mod = findModule(id);
    if (mod == nullptr) {
        return false;
    }
    mod->setEnabled(enabled);
    return true;
}

size_t ModuleRegistry::count() const {
    return _count;
}

void ModuleRegistry::clear() {
    for (size_t i = 0; i < MAX_MODULES; ++i) {
        _modules[i] = nullptr;
    }
    _count = 0;
}
