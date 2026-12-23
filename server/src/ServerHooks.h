#pragma once

#include <string>

namespace verweave::server {

bool installServerHooks(std::string& error) noexcept;
bool uninstallServerHooks() noexcept;

} // namespace verweave::server
