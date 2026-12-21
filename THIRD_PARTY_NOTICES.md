# Third-party notices

Noboundaries incorporates or builds against the following components.

## Endweave

- Repository: <https://github.com/EndstoneMC/endweave>
- License: Apache License 2.0
- Use: protocol translation engine, protocol mappings and fallback tables, linked as part of `NoboundariesEngine`. Endweave's Python/Endstone plugin layer and nanobind binding are not used.

A copy of the license is in `licenses/endweave-APACHE-2.0.txt`.

## bedrock-protocol

- Repository: <https://github.com/EndstoneMC/bedrock-protocol>
- License: MIT License
- Use: typed Minecraft Bedrock packet codec runtime. The C++ codecs are generated from the schema at configure time and linked as part of `NoboundariesEngine`.

A copy of the license is in `licenses/bedrock-protocol-MIT.txt`.

## LeviLamina

- Repository: <https://github.com/LiteLDev/LeviLamina>
- License: GNU Lesser General Public License v3.0
- Use: client mod loader SDK, headers and import library. Noboundaries is not an official LeviMC product and is not approved by or associated with LeviMC.

A copy of the license is in `licenses/LeviLamina-LGPL-3.0.txt`.

## Build-time import libraries

Two import libraries are generated during the build and are not shipped separately: `LeviLamina.lib` from the official LeviLamina release DLL's exports, and `bedrock_runtime_api.lib`, made by LiteLDev's prelink tool from [bedrock-runtime-data](https://github.com/LiteLDev/bedrock-runtime-data) (MIT) for the delay-loaded `bedrock_runtime.dll`. Only import records reach `Noboundaries.dll`. LeviBuildScript is used only as xmake build rules and is not distributed in the mod package.
