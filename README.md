<p align="center">
  <img src="assets/icon/verweave-icon.svg" alt="Verweave icon" width="120">
</p>

# Verweave

Verweave is an experimental LeviLamina Client mod for Minecraft: Bedrock Edition. It translates Bedrock protocol packets inside the client so a client kept on an older LeviLamina-supported version can try to join a server running a newer protocol.

There is also a mod for the other side: it lets clients on another version join a LeviLamina dedicated server. See [Dedicated server](#dedicated-server).

The first target is a Minecraft Bedrock 1.26.60 client (protocol 2225) joining a 1.26.70 server (protocol 2259). The translation engine is Endweave's C++ engine, built without Endstone, together with the EndstoneMC bedrock-protocol codec library. Verweave is not an EndstoneMC project and is not endorsed by EndstoneMC.

> [!NOTE]
> Not an official LeviMC product. Not approved by LeviMC and not associated
> with LeviMC. NOT AN OFFICIAL MINECRAFT PRODUCT. NOT APPROVED BY OR
> ASSOCIATED WITH MOJANG OR MICROSOFT. Verweave is an independent
> community project, published and maintained by amatouhake, who is
> responsible for it. Contact:
> [GitHub issues](https://github.com/amatouhake/Verweave/issues), or a
> private report from the repository's Security tab.

## Status

Experimental; both mods are in beta, and releases are pre-releases for now. Everything below was checked with a 1.26.60 client, in short sessions:

- Joining 1.26.70 and 1.26.71 servers on the same PC, and one public 1.26.70 server across the Internet
- Joining a friend's 1.26.70 world from the friend list
- A friend on an unmodified 1.26.70 joining a world opened in the 1.26.60 game, with [a setting that is off by default](#letting-2670-friends-join-your-world)
- Moving, placing and breaking blocks, chat (with the limit below) and loading chunks

`VALIDATION.md` has the details and what is not covered; long sessions are not. Use Verweave first only on your own server or a server whose owner allows client modifications. Do not use it on Featured Servers or other servers where modified clients or translated traffic break the rules.

Known limits:

- Auto mode only finds the protocol of servers joined by address that answer `GET /v1/join` (NetherNet servers, such as BDS 26.50 and newer). For other servers, set `mode` to `"manual"` and the protocol before connecting, and set it back afterwards: in manual mode every remote connection is treated as that protocol.
- Servers added manually under "My Servers" and friends' worlds are validated. LAN-discovered entries fail during connection setup, before the packet layer the mod translates. Realms and Featured Servers are unsupported.
- Friends' worlds need auto mode. The game function involved has no name in the SDK, so Verweave looks it up by its code. In a game build where it is not found, the log says so, friends' worlds on another version stay refused by the game, and everything else works as usual.
- In a friend's 26.70 world, an older client cannot send normal chat: the message disappears when you press Enter, also on your own screen, and nobody receives it. 26.70 has chat checked and signed by Microsoft's chat service, which an older client cannot do, and Verweave does not imitate the signature. Verweave says so the first time you chat; `/tell` works both ways. Chat from 26.70 players is shown in its redacted form, and Verweave does not check its signature. The 26.70 servers tested so far accept chat from older clients.
- Packets with no counterpart in the other version are dropped, as Endweave does. A packet that fails to translate closes the connection, with a message on the disconnect screen that points to `verweave.log`; continuing would leave the client and the server out of step.
- New blocks, items and entities are represented by the fallbacks Endweave provides, or are absent when no fallback exists. The old client still lacks their new textures, localized names, sounds and behaviors. The exception is content the old client already ships behind an experiment: a 26.60 client on a 26.70 server is told to turn on "Drop 4 of 2026", so ice balls, icicles and ice crystals show as themselves.
- Letting 26.70 friends into your own world has limits of its own; see [below](#letting-2670-friends-join-your-world).
- Android and consoles are unsupported.

## Install

You need Windows x64, Minecraft 1.26.60 and LeviLamina Client 26.60.8 or later in the 26.60 series. It was tested with 26.60.14.

1. Download `Verweave-<version>-client-windows-x64.mcmod` from the [Releases](https://github.com/amatouhake/Verweave/releases) page. The `.pdb.zip` files are only needed to read crash addresses.
2. Close the game.
3. Import the file on the mods page of LeviLauncher.

A `.mcmod` file is a ZIP, so you can also rename it to `.zip` and extract its contents into `<LeviLauncher instance>/mods/Verweave/`.

To update, do the same with the new file. Importing over an installed version can delete `config/` and `logs/`, so copy what you want to keep first; extracting by hand over the old files leaves both alone. For the dedicated server, see [below](#dedicated-server).

To uninstall, close the game and delete `<instance>/mods/Verweave/`. This also deletes your settings and logs.

## Scope and security boundary

Verweave translates application protocol data inside the user's own client, or inside a dedicated server by its owner's choice, for interoperability. It does not attempt to bypass Microsoft/Xbox authentication, connection encryption, server bans, allow lists, permissions or anti-cheat enforcement, and it does not redistribute Minecraft executables, textures, sounds or asset files. It does alter the protocol version and packet representations needed for cross-version compatibility; that can still violate a server's rules or expectations. Use it only where the server owner allows modified clients and cross-version connections.

The protocol mapping tables contain identifiers, numeric ids, state names and values, block properties and fallback correspondences. They do not contain new-item textures, localized display names, sounds or behaviors, which is why unsupported new content appears as fallback content in the old client.

## Configuration

After the first launch, edit `<instance>/mods/Verweave/config/config.json`:

```json
{
  "mode": "auto",
  "target_protocol": 2259,
  "log_packets": false,
  "share_world_as_26_70": false
}
```

- `mode`:
  - `"auto"` (default): when you join a server by address, Verweave asks it for its protocol (`GET /v1/join` on the server's port, the request the game itself makes for NetherNet servers) and, for a server added by name on the default port 19132, also `https://<name>/v1/join`, because some servers answer only there. The server's own port counts first. Verweave waits up to 1.5 seconds for the answer at the connection's first packet. A server on your own version, an unsupported version, or one that does not answer is left alone, and the log says why. For a friend's world, the protocol comes from its entry in the friend list: Verweave shows a world it can translate to the game as being on the game's own version, and the game then joins the way it always does, with the host's own checks in place.
  - `"manual"`: every remote connection is translated to `target_protocol`, including servers still on the client's own version. Use it when auto mode cannot find a server's protocol.
  - `"off"`: every packet passes through unchanged.
- `target_protocol`: the exact protocol the server expects in manual mode; auto mode ignores it. `2259` is Bedrock 26.70. Hotfix numbers one above a supported protocol are routed to that protocol's wire format while the exact number is still sent in the login handshake.
- `log_packets`: logs the first translated or dropped packet of each packet type. Keep this off during normal play; movement packets are frequent.
- `share_world_as_26_70`: lets friends on 26.70 join worlds you open; see [below](#letting-2670-friends-join-your-world). Off when absent, and a new `config.json` does not contain it, so add the line yourself.

The older setting `"enabled": true` / `false` is still read when `mode` is absent, as `"manual"` / `"off"`, with a warning. Replace it with `mode`.

Restart the client after editing the file.

Messages Verweave shows in the game follow the game's language: Japanese, Simplified Chinese, Traditional Chinese, or English for every other language. The log is always in English.

## Letting 26.70 friends join your world

With `"share_world_as_26_70": true` and `"mode": "auto"`, a world you open in the 26.60 game is published to your friends as 1.26.70, and Verweave translates for each friend who joins on that version. They need no mod.

- Only the published version and protocol number change. Who may join, the Xbox sign-in and the host's own checks stay with the game.
- While it is on, friends on 26.60 without Verweave are expected to be refused, because the world looks newer than their game. Turn it off to play with them.
- It works only in game build 1.26.60.05, the one it was made for. Where the game function is not found, the log says so and your worlds are published as usual.
- If you run `ll disable Verweave` while a 26.70 friend is in your world, the friend loses the connection without an explanation. Closing the world shows the usual message.
- `verweave.log` says `Hosted world: published as 1.26.70 (protocol 2259)` when it takes effect.

Long sessions, several guests at once and invites have not been tested.

## Dedicated server

`server/` builds Verweave for a LeviLamina dedicated server. It translates for each client whose version differs from the server's, so those players need no mod. It has been tested with one 1.26.70 client on a local 1.26.60 server, joined by address, in short sessions. Not tested: `online-mode=true`, players joining over the Internet, 1.26.71 clients, and several players at once; see `VALIDATION.md`.

- A client announces its protocol in its first packet and the server knows its own, so there is no protocol to set. Clients on the server's own version are left alone.
- The server mod reads the same `config.json`, in the server's `mods/Verweave/config/`. `mode` is `"auto"` or `"off"`; `"manual"` is treated as `"auto"`, and `target_protocol` is not used.
- The server still advertises its own version.
- To install it, stop the server and extract `Verweave-<version>-server-windows-x64.zip` into the server's `mods` folder, so that `mods/Verweave/manifest.json` exists. In `0.1.0-beta.1` this file ends in `.mcmod` and has no `Verweave` folder inside: rename it to `.zip` and extract its contents into `mods/Verweave/`.

## Build

Prerequisites: Windows x64, Visual Studio 2022 C++ tools with clang-cl, Python 3.12 or newer, xmake, and network access for xmake packages. Clone with submodules:

```powershell
git clone --recurse-submodules https://github.com/amatouhake/Verweave.git
cd Verweave
```

Build:

```powershell
xmake f -a x64 -m release -p windows --target_type=client -y
xmake build Verweave
xmake build VerweaveTests
xmake run VerweaveTests
```

The DLL, PDB and manifest are written to `bin/Verweave/`.

The dedicated server mod is an xmake project of its own. Keep `-P .`; without it xmake uses the client's project in the parent directory:

```powershell
cd server
xmake f -P . -a x64 -m release -p windows -y
xmake build -P . Verweave
```

Its files are written to `server/bin/Verweave/`. Copy that folder into the server's `mods/` directory.

GitHub Actions runs the same builds and the tests on every push to `main` and on pull requests (`.github/workflows/build.yml`), and keeps the built client and server mods as artifacts for 14 days.

To release, set the version in `xmake.lua`, `server/xmake.lua` and `lip.toml`, write `docs/releases/v<version>.md`, try the CI build of that commit in game, and push the tag `v<version>`. CI builds the tag and leaves a draft release with the client and server files; publishing it is a manual step.

## Deployment

To try your own build, copy these files into `<LeviLauncher instance>/mods/Verweave/`:

- `bin/Verweave/Verweave.dll`
- `bin/Verweave/manifest.json`
- `bin/Verweave/Verweave.pdb` (optional; only needed to read crash addresses)

The log is `<instance>/mods/Verweave/logs/verweave.log`.

## Contributing

Bug reports and pull requests are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md). Report security problems privately from the repository's Security tab.

## Third-party components

- [Endweave](https://github.com/EndstoneMC/endweave), Apache-2.0: protocol translation semantics and generated mappings.
- [bedrock-protocol](https://github.com/EndstoneMC/bedrock-protocol), MIT: typed Bedrock packet codecs.
- [LeviLamina](https://github.com/LiteLDev/LeviLamina), LGPL-3.0: client and server mod loader and SDK.
- [JSON for Modern C++](https://github.com/nlohmann/json), MIT: configuration serialization.

See `THIRD_PARTY_NOTICES.md` and the licenses directory.

## License

Copyright (C) 2026 amatouhake.

Verweave is licensed under the GNU Lesser General Public License, version 3 only
(`LGPL-3.0-only`); see [COPYING.LESSER](COPYING.LESSER) and [COPYING](COPYING).
Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
