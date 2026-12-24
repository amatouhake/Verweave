#pragma once

#include "app/Config.h"

#include "ll/api/mod/NativeMod.h"

namespace verweave::app {

class Runtime {
public:
    static Runtime& instance();

    bool load();
    bool enable();
    bool disable();

    ll::mod::NativeMod& self() { return mod; }
    Config const& config() const { return activeConfig; }

private:
    void startHosting();

    ll::mod::NativeMod& mod = *ll::mod::NativeMod::current();
    Config activeConfig;
    bool hooksInstalled = false;
    bool joinHooksInstalled = false;
};

} // namespace verweave::app
