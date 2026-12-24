#pragma once

#include "ll/api/memory/Memory.h"

#include <string>
#include <string_view>

namespace verweave::network {

// Finds a function of the game that has no symbol, by the bytes it starts with. Returns null and says
// why when there is not exactly one match. `purpose` ends the sentence "the function that ...".
ll::memory::FuncPtr findGameFunction(std::string_view code, std::string_view purpose, std::string& error);

} // namespace verweave::network
