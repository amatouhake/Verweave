# Noboundaries

Noboundaries is an experimental LeviLamina Client mod for Minecraft: Bedrock Edition. It translates Bedrock protocol packets inside the client so a client kept on an older LeviLamina-supported version can try to join a server running a newer protocol.

The first target is a Minecraft Bedrock 1.26.60 client (protocol 2225) joining a 1.26.70 server (protocol 2259). The translation engine is Endweave's C++ engine, built without Endstone, together with the EndstoneMC bedrock-protocol codec library.

> [!NOTE]
> Not an official LeviMC product. Not approved by LeviMC and not associated
> with LeviMC. NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR
> ASSOCIATED WITH MOJANG OR MICROSOFT. Noboundaries is an independent
> community project, published and maintained by amatouhake, who is
> responsible for it. Contact:
> [GitHub issues](https://github.com/amatouhake/Noboundaries/issues), or a
> private report from the repository's Security tab.

## Status

Experimental. A localhost smoke test on 2026-12-21 successfully joined a vanilla BDS 1.26.70.3 server from a 1.26.60 client, entered the world, moved, placed and broke blocks, used chat, and loaded chunks; see `VALIDATION.md`. This is not exhaustive verification. Use it first only on your own server or a server whose owner allows client modifications. Do not use it on Featured Servers or other servers where modified clients or translated traffic break the rules.

Known limits:

- The server protocol is not auto-detected yet. Set it in `config.json` before connecting. While `enabled` is true, every remote connection is treated as that protocol, including servers still on the client's own version; turn it off for normal servers.
- Only servers added manually under "My Servers" are validated. Friends' worlds are refused by the client's own "game update required" check before any connection is attempted, and LAN-discovered entries fail during connection setup; both happen before the packet layer the mod translates. Realms and Featured Servers are unsupported.
- Packets with no counterpart in the other version are dropped.
- New blocks, items and entities are represented by the fallbacks Endweave provides, or are absent when no fallback exists. The old client still lacks their new textures, localized names, sounds and behaviors.
- Android, consoles and server-side use are unsupported.

## Scope and security boundary

Noboundaries translates application protocol data inside the user's own client for interoperability. It does not attempt to bypass Microsoft/Xbox authentication, connection encryption, server bans, allow lists, permissions or anti-cheat enforcement, and it does not redistribute Minecraft executables, textures, sounds or asset files. It does alter the protocol version and packet representations needed for cross-version compatibility; that can still violate a server's rules or expectations. Use it only where the server owner allows modified clients and cross-version connections.

The protocol mapping tables contain identifiers, numeric ids, state names and values, block properties and fallback correspondences. They do not contain new-item textures, localized display names, sounds or behaviors, which is why unsupported new content appears as fallback content in the old client.

## Configuration

After the first launch, edit `<instance>/mods/Noboundaries/config/config.json`:

```json
{
  "enabled": false,
  "target_protocol": 2259,
  "log_packets": false
}
```

- `target_protocol`: the exact protocol the server expects. `2259` is Bedrock 26.70. Hotfix numbers one above a supported protocol are routed to that protocol's wire format while the exact number is still sent in the login handshake.
- `enabled`: `false` makes every packet pass through unchanged. It defaults to `false` so ordinary same-version servers keep working; set it to `true` only before joining a server that uses `target_protocol`.
- `log_packets`: logs the first translated or dropped packet of each packet type. Keep this off during normal play; movement packets are frequent.

Restart the client after editing the file.

## Build

Prerequisites: Windows x64, Visual Studio 2022 C++ tools, Python 3.12 or newer, xmake, and network access for xmake packages. Clone with submodules:

```powershell
git clone --recurse-submodules https://github.com/amatouhake/Noboundaries.git
cd Noboundaries
```

Build:

```powershell
xmake f -a x64 -m release -p windows --target_type=client -y
xmake build Noboundaries
xmake build NoboundariesTests
xmake run NoboundariesTests
```

The DLL, PDB and manifest are written to `bin/Noboundaries/`.

## Deployment

Copy these files into `<LeviLauncher instance>/mods/Noboundaries/`:

- `bin/Noboundaries/Noboundaries.dll`
- `bin/Noboundaries/Noboundaries.pdb`
- `bin/Noboundaries/manifest.json`

The log is `<instance>/mods/Noboundaries/logs/noboundaries.log`.

## Third-party components

- [Endweave](https://github.com/EndstoneMC/endweave), Apache-2.0: protocol translation semantics and generated mappings.
- [bedrock-protocol](https://github.com/EndstoneMC/bedrock-protocol), MIT: typed Bedrock packet codecs.
- [LeviLamina](https://github.com/LiteLDev/LeviLamina), LGPL-3.0: client mod loader and SDK.
- [JSON for Modern C++](https://github.com/nlohmann/json), MIT: configuration serialization.

See `THIRD_PARTY_NOTICES.md` and the licenses directory.

## License

Copyright (C) 2026 amatouhake.

Noboundaries is licensed under the GNU Lesser General Public License, version 3 only
(`LGPL-3.0-only`); see [COPYING.LESSER](COPYING.LESSER) and [COPYING](COPYING).
Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
