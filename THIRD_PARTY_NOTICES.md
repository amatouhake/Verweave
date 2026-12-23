# Third-party notices

## Verweave source

Verweave's source is at <https://github.com/amatouhake/Verweave>. A release is
built from the tag `v<version>` matching the version in `manifest.json`; the
build steps are in the README's Build section, and `xmake-requires.lock` at
that tag pins the dependency versions listed below. The dedicated server mod
is pinned by `server/xmake-requires.lock`; its versions are the same except
where noted.

Endweave and bedrock-protocol are git submodules. To obtain the complete
corresponding source, clone with `git clone --recurse-submodules` or run
`git submodule update --init --recursive` after cloning. GitHub's automatic
source archives do not include submodule contents.

## Endweave

- Repository: <https://github.com/EndstoneMC/endweave>
- Version: v0.7.0 plus one commit (`a24f608`), pinned as a git submodule
- License: Apache License 2.0
- Use: protocol translation engine, protocol mappings and fallback tables, linked as part of `VerweaveEngine`. Endweave's Python/Endstone plugin layer and nanobind binding are not used.

Endweave's generated mapping data used here consists of protocol numbers,
numeric ids, block/item/biome/entity identifiers, block state names and values,
block properties and fallback correspondences needed for wire interoperability.
Verweave does not redistribute Minecraft executables, textures, sounds or
other game assets.

A copy of the license is in [licenses/endweave-APACHE-2.0.txt](licenses/endweave-APACHE-2.0.txt).

## bedrock-protocol

- Repository: <https://github.com/EndstoneMC/bedrock-protocol>
- Version: commit `aaaa1b6d86ed2c7e20cc5fe4abff04903f927516`, pinned as a git submodule
- License: MIT License
- Use: typed Minecraft Bedrock packet codec runtime. The C++ codecs are generated from the schema at configure time and linked as part of `VerweaveEngine`.

A copy of the license is in [licenses/bedrock-protocol-MIT.txt](licenses/bedrock-protocol-MIT.txt).

## JSON for Modern C++

Configuration serialization uses [nlohmann/json](https://github.com/nlohmann/json)
v3.12.0, MIT, copyright 2013-2025 Niels Lohmann. Its license is included in
[licenses/nlohmann-json-MIT.txt](licenses/nlohmann-json-MIT.txt).

## LeviLamina

[LeviLamina](https://github.com/LiteLDev/LeviLamina) 26.60.4 (client) or 26.60.7 (dedicated server) is a separately installed
runtime and SDK licensed under LGPL-3.0. Its license remains applicable to that
dependency. Verweave does not bundle Minecraft or the LeviLamina runtime.
The SDK's [GPL text](licenses/LeviLamina-GPL-3.0.txt) and
[LGPL supplement](licenses/LeviLamina-LGPL-3.0.txt) are included together.
Verweave uses the separately replaceable runtime through its SDK; these notices
do not change the LGPL-3.0-only license of Verweave's original code.

## SDK dependencies

The following notices cover the libraries made available by the locked SDK
build, including header-only libraries. Inclusion here does not imply that all
of a library's implementation is present in every resulting DLL. License files
are retained verbatim from the indicated version's upstream source.

| Component | Version | Upstream source | Included notice |
| --- | --- | --- | --- |
| {fmt} | 11.2.0 | [fmtlib/fmt](https://github.com/fmtlib/fmt/tree/11.2.0) | [MIT with optional exception](licenses/fmt.txt) |
| EnTT | v4.0.0 | [skypjack/entt](https://github.com/skypjack/entt/tree/v4.0.0) | [MIT](licenses/entt.txt) |
| Microsoft GSL | v4.2.0 | [microsoft/GSL](https://github.com/microsoft/GSL/tree/v4.2.0) | [MIT](licenses/gsl.txt) |
| expected-lite | v0.8.0 | [nonstd-lite/expected-lite](https://github.com/nonstd-lite/expected-lite/tree/v0.8.0) | [Boost](licenses/expected-lite.txt) |
| GLM | 1.0.1 | [g-truc/glm](https://github.com/g-truc/glm/tree/1.0.1) | [Dual license; MIT option used](licenses/glm.txt) |
| LevelDB | 1.23 | [google/leveldb](https://github.com/google/leveldb/tree/1.23) | [BSD](licenses/leveldb.txt) |
| Snappy | 1.2.2 | [google/snappy](https://github.com/google/snappy/tree/1.2.2) | [BSD and upstream test-data notices](licenses/snappy.txt) |
| magic_enum | v0.9.7 | [Neargye/magic_enum](https://github.com/Neargye/magic_enum/tree/v0.9.7) | [MIT](licenses/magic-enum.txt) |
| RapidJSON | 2025.02.05 | [Tencent/rapidjson](https://github.com/Tencent/rapidjson) | [MIT and upstream third-party notices](licenses/rapidjson.txt) |
| type_safe | v0.2.4 | [foonathan/type_safe](https://github.com/foonathan/type_safe/tree/v0.2.4) | [MIT](licenses/type-safe.txt) |
| debug_assert | v1.3.4 | [foonathan/debug_assert](https://github.com/foonathan/debug_assert/tree/v1.3.4) | [zlib](licenses/debug-assert.txt) |
| PCG C++ | v1.0.0 | [imneme/pcg-cpp](https://github.com/imneme/pcg-cpp/tree/v1.0.0) | [MIT option](licenses/pcg-cpp-MIT.txt) |
| Boost.PFR | 2.1.1 | [boostorg/pfr](https://github.com/boostorg/pfr/tree/2.1.1) | [Boost](licenses/boost-pfr.txt) |
| parallel-hashmap | v2.0.0 | [greg7mdp/parallel-hashmap](https://github.com/greg7mdp/parallel-hashmap/tree/v2.0.0) | [Apache-2.0](licenses/parallel-hashmap.txt) |
| concurrentqueue | v1.0.4 | [cameron314/concurrentqueue](https://github.com/cameron314/concurrentqueue/tree/v1.0.4) | [BSD/Boost](licenses/concurrentqueue.txt), [semaphore zlib notice](licenses/concurrentqueue-semaphore.txt) |
| stb | 2025.03.14 | [nothings/stb](https://github.com/nothings/stb) | [MIT/public-domain alternatives](licenses/stb.txt) |
| SymbolProvider | v1.3.0 | [LiteLDev/SymbolProvider](https://github.com/LiteLDev/SymbolProvider/tree/6c93ec45c8455992ee726d92df60316c8e731c44) | [Source-file notice](licenses/symbolprovider.txt) |

Snappy test data and RapidJSON's jsonchecker executable are not shipped with
Verweave. Their mentions above are preserved as part of the upstream notice files.
SymbolProvider has a public-domain notice in its source file rather than a root
LICENSE file. The referenced [MinGW disclaimer](licenses/mingw-w64-DISCLAIMER.PD.txt)
is retained from [mingw-w64 at commit 57b5950](https://github.com/mingw-w64/mingw-w64/blob/57b595039040eaa15bece85b7cc71d952281b269/DISCLAIMER.PD).

## Build-time import libraries

Two import libraries are generated during the build and are not shipped separately:
`LeviLamina.lib` from the official LeviLamina release DLL's exports (for the dedicated
server, from the LeviLamina package that xmake builds from source), and
`bedrock_runtime_api.lib`, made by LiteLDev's prelink tool from
[bedrock-runtime-data](https://github.com/LiteLDev/bedrock-runtime-data)
v26.60.5-client.22, or v26.60.6-server.14 for the dedicated server, (MIT) for the delay-loaded `bedrock_runtime.dll`. Only import records reach
`Verweave.dll`. A copy of the bedrock-runtime-data license is in
[licenses/bedrock-runtime-data-MIT.txt](licenses/bedrock-runtime-data-MIT.txt).

CMake, Ninja, prelink and LeviBuildScript are used only as build tools or xmake
build rules and are not distributed in the mod package.
