#include "network/GameCode.h"

#include "ll/api/memory/Signature.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstddef>
#include <cstring>
#include <span>

namespace verweave::network {
namespace {

// The .text section of the game's executable.
std::span<std::byte> gameCode() {
    auto* const base = reinterpret_cast<std::byte*>(GetModuleHandleW(nullptr));
    if (!base) return {};
    auto const* const dos = reinterpret_cast<IMAGE_DOS_HEADER const*>(base);
    auto const* const nt = reinterpret_cast<IMAGE_NT_HEADERS64 const*>(base + dos->e_lfanew);
    auto const* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text\0\0", 8) == 0) {
            return {base + section->VirtualAddress, section->Misc.VirtualSize};
        }
    }
    return {};
}

} // namespace

ll::memory::FuncPtr findGameFunction(std::string_view bytes, std::string_view purpose, std::string& error) {
    auto const signature = ll::memory::Signature::parse(bytes);
    auto const code = gameCode();
    auto* const found = code.empty() ? nullptr : static_cast<std::byte*>(signature.view().resolve(code, true));
    if (!found) {
        error = "this game build has no known function that " + std::string(purpose);
        return nullptr;
    }
    auto const rest = code.subspan(static_cast<std::size_t>(found - code.data()) + 1);
    if (signature.view().resolve(rest, true)) {
        error = "more than one function in this game build looks like the one that " + std::string(purpose);
        return nullptr;
    }
    return found;
}

} // namespace verweave::network
