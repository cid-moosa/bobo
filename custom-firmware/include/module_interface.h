#pragma once

#include <cstdint>

enum class ModuleState : uint8_t {
    UNINITIALIZED = 0,
    READY,
    ACTIVE,
    DISCONNECTED,
    STATE_DISABLED,
    ERROR
};

struct ModuleStatus {
    bool connected = false;
    bool enabled = false;
    bool active = false;
    ModuleState state = ModuleState::UNINITIALIZED;
    int32_t lastError = 0;
    char summary[64] = {0};
};

class IModule {
  public:
    virtual ~IModule() = default;

    virtual const char* name() const = 0;
    virtual const char* id() const = 0;

    // Must degrade gracefully returning false on missing/unresponsive hardware.
    virtual bool init() = 0;

    // Non-blocking periodic tick with bounded execution time.
    virtual void update() = 0;

    virtual ModuleStatus status() const = 0;
    virtual bool isEnabled() const = 0;
    virtual void setEnabled(bool en) = 0;
    virtual bool isConnected() const = 0;
};
