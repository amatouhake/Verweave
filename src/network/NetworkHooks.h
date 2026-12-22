#pragma once

#include <string>

namespace verweave::network {

bool installNetworkHooks(std::string& error) noexcept;
bool uninstallNetworkHooks() noexcept;

} // namespace verweave::network
