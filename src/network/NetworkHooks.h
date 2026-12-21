#pragma once

#include <string>

namespace noboundaries::network {

bool installNetworkHooks(std::string& error) noexcept;
bool uninstallNetworkHooks() noexcept;

} // namespace noboundaries::network
