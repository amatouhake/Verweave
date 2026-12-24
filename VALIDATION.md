# Validation

The first two records (2026-12-21 and 2026-12-22) are of a build made under an earlier working name; they are written here with the current name, and the hash is that of the original file. `"enabled": true` in them corresponds to `"mode": "manual"` now.

## 2026-12-21: protocol 2225 client on a protocol 2259 server

Result: **passed for a local vanilla server smoke test**.

Build under test:

- Verweave working tree after the unified-memory-operator fix
- Deployed `Verweave.dll` SHA-256: `2D2491ABCFC88D1BE80E3CEB21269E9127604435FDD8D5BFCB14B589864F951E`

Environment:

- Client: Minecraft Bedrock 1.26.60+3c21f4e, protocol 2225, LeviLamina 26.60.14
- Server: Bedrock Dedicated Server 1.26.70.3, protocol 2259
- Server address: `127.0.0.1:19170`
- Server settings relevant to the test: vanilla world, creative mode, `online-mode=false`, no allow-list
- Other loaded mods: Lamium and arke

Observed in game:

- The client connected to the 26.70 server and entered the world.
- Terrain was visible.
- Movement worked.
- Placing and breaking blocks worked.
- Chat sending worked; the clientbound chat echo was also translated.
- Moving around loaded additional chunks.
- Lamium and arke continued to work.
- The new 26.70 `minecraft:ice_ball` item appeared with the untranslated item key (`item.ice_ball.name`) because the old client has no texture or localization for it. Using it threw an invisible, silent projectile. This is the expected fallback behavior when a 26.60 client uses Endweave translation against a newer server.

Log evidence:

- The server accepted and spawned the player twice: at 23:41 and again at 23:49, followed in each case by a normal disconnect.
- Verweave logged `Bridging protocol 2225 to 2259 (wire 2225 -> 2259)` at each connection.
- The first translated packet types included `networksettings`, `resourcepackstack`, `startgame`, `itemregistrypacket`, `biomedefinitionlist`, `creativecontent`, `inventorycontent`, `craftingdata`, `fullchunkdata`, `subchunkpacket`, `playerauthinputpacket`, `inventorytransaction`, `itemstackrequest`, `itemstackresponse`, and `text` in the expected clientbound/serverbound directions.
- The Verweave logs contained no warning, error, translation failure, or dropped-packet message during the joins or play session.
- The game log contained no Verweave error. Lamium and arke logged normal startup and runtime messages.

Not covered by this smoke test:

- Realms, Featured Servers, remote Internet servers, and servers with authentication-required configurations.
- Every packet type or gameplay feature.
- Long-session stability.
- Correct visual representation of blocks, items, entities, sounds, or effects introduced after 26.60; those remain limited to Endweave's fallbacks.
- Behavior when the configured target protocol does not match the server.

## 2026-12-22: online-mode=true server, direct connect versus LAN discovery

Result: **passed for a direct server entry against an authentication-required server; the LAN-discovered join fails before the protocol layer, outside what the mod translates**.

Build under test:

- Same deployed `Verweave.dll` as the first test, SHA-256 `2D2491ABCFC88D1BE80E3CEB21269E9127604435FDD8D5BFCB14B589864F951E` (verified unchanged)

Environment:

- Same client and server as above; server restarted with `online-mode=true` (`allow-list` still false), port `19170`, NetherNet transport with `server-udp-ports=19170`
- Client signed in to Xbox Live; mod configuration `enabled: true`, `target_protocol: 2259`, `log_packets: true`
- Three join paths compared: the "My Servers" direct entry and the LAN-discovered world entry in the Worlds tab (each tried twice with identical results), plus a friend's world hosted on a newer client version

Observed in game:

- Direct entry: both joins succeeded. Chat sending, block breaking and placing, and chunk loading while moving all worked.
- LAN-discovered entry: both attempts failed before joining with "Your client is having trouble establishing a connection to multiplayer services" (the NetherNet-named connection error).
- Friend's world entry (a world hosted on a newer client version): joining was refused instantly, with no connection attempt or wait, showing "Game update required: You will need to update your game to the latest version to access this world."

Log evidence:

- The two direct joins (15:32:05 and 15:33:57) each logged `Bridging protocol 2225 to 2259` followed by clean two-way translation including `startgame`, `itemregistrypacket`, `fullchunkdata`, `subchunkpacket`, `playerauthinputpacket`, `inventorytransaction` and both directions of `text`. No warning, error, translation failure or dropped packet appears in either session.
- The LAN attempts produced no Verweave log activity at all: no bridging message and no packets. The connection never reached the first Bedrock packet, so the failure is in NetherNet/WebRTC session establishment, below the packet protocol the mod rewrites and translates.

Interpretation:

- `online-mode=true` works through the bridge: the server validated the Xbox Live login chain and accepted the session with the protocol field rewritten. The authentication chain is not invalidated by the handshake rewrite.
- The three join paths have three different gates. A manually added server entry goes straight to the NetherNet signaling and packet flow, where the bridge works. A friend's world is refused by the client's own version comparison before any connection is attempted, so packet translation never gets a chance to run; supporting that path would require neutralizing that client-side gate, which is separate work from packet translation. The LAN-discovered entry does attempt a connection but fails during NetherNet/WebRTC session establishment, also before the first packet.
- Neither alternate-path failure is a translation failure. The hooks never engage because no connection is established, so Endweave-style packet translation can neither cause nor fix them. Direct connections to the same server prove that the NetherNet transport itself is cross-version compatible here.
- Control experiment result: vanilla unmodded 26.71 and 26.70 clients both joined this same server through LAN discovery without problems. The LAN failure is therefore specific to the older client generation rather than the environment or the mere presence of a version gap: LAN-initiated NetherNet session negotiation is version-incompatible below the packet layer in the old-client-to-new-server direction. Notably even a newer-than-server client (26.71) joins fine, so the incompatibility is in what the 26.60 client speaks or expects during LAN session initiation, not in the version difference itself.
- Workaround: add the server under "My Servers" and connect directly. That path is validated working.

Not covered by this test:

- Remote Internet servers (this was still loopback), Realms, and Featured Servers.
- What exactly differs in the LAN session negotiation (the discovery response or signaling exchange has not been captured or analyzed), and whether it could be bridged at all.

## 2026-12-23: auto mode, alternating between protocol 2225 and 2259 servers

Result: **passed on localhost; every join reached the world without changing the configuration**.

Build under test:

- Verweave built from `main` at `fa2c627`, installed as `mods/Verweave/` with the earlier build moved out of `mods/`
- `Verweave.dll` SHA-256: `FAAF29D8A08DE73CDC350ABD8784AD30E160E5947C086F7CD0E7A8D224070399`

Environment:

- Client: Minecraft Bedrock 1.26.60+3c21f4e, protocol 2225, LeviLamina 26.60.14, with Lamium 0.12.0
- Configuration: the defaults written at first launch (`"mode": "auto"`, `log_packets: false`)
- Server A: `127.0.0.1:19132`, 1.26.60, protocol 2225, `online-mode=false`
- Server B: `127.0.0.1:19170`, BDS 1.26.70.3, protocol 2259, `online-mode=true`

Joins, all in one game session:

| Time | Server | Protocol reported by `/v1/join` | Bridged | World loaded |
| --- | --- | --- | --- | --- |
| 17:23:58 | A | 2225 | no | yes |
| 17:26:25 | B | 2259 | 2225 -> 2259 | yes |
| 17:26:52 | A | 2225 | no | yes |
| 17:27:05 | B | 2259 | 2225 -> 2259 | yes |

Log evidence:

- The answer to `/v1/join` took 1 to 2 ms, and bridging started about 0.3 s after it, so the answer was there before the connection's first packet.
- Joining A after B was not bridged, and joining B again was: no state carried over from the previous connection.
- `verweave.log` contained no warning or error, and the client's game log contained no error. The game closed normally.
- "World loaded" is read from the client's game log, where Lamium loaded its per-server data and joined the level after each join. The servers' own logs were not checked.
- Each join asked the server twice, because the game passes through both hooked entry points. It did no harm here.
- A local world opened before these joins also worked, with no probe and no bridging.

Not covered by this test:

- Servers across the Internet, where the answer may take longer than the 1.5 second wait.
- The disconnect message after a translation error: no error occurred.
- Gameplay and long sessions on server B: both stays were under 30 seconds, and what was done in the world was not recorded.
- Dropped packets: they are only logged with `log_packets: true`.

## 2026-12-23: Drop 4 content with the experiment turned on (trial build)

Result: **passed on localhost for the ice ball, icicle and ice crystal; the ice ball's throw sound is missing**. `main` does not contain this change.

Build under test:

- Verweave built from `main` at `1b06ee6` with `patches/endweave/drop4-experiment.patch` from the `experiment/drop4` branch applied to the Endweave submodule. The patch was removed from the working tree after the build.
- `Verweave.dll` SHA-256: `6D54E2BFBDC6C1510A5735470CCA895D66B4335E8C970E8F243373A1649BFCBB`

Environment:

- Client: Minecraft Bedrock 1.26.60, protocol 2225, `"mode": "auto"`
- Server: `127.0.0.1:19170`, BDS 1.26.70.3, protocol 2259, `online-mode=true`

Checked first, without a server:

- A 1.26.60 world with the experiment "Drop 4 of 2026" on showed the items and a thrown ice ball almost the same as 26.70 does. Its `level.dat` has `y_2026_drop_4: 1` under `experiments`, the name the patch uses.

Observed on the server:

- The items showed their textures, and their names in both English and Japanese. Without the patch, the ice ball showed `item.ice_ball.name` and no texture.
- A thrown ice ball was visible in flight. Without the patch it was invisible.
- A placed icicle and ice crystal looked right and stayed.
- Moving, placing, breaking and chat showed nothing unusual, and `verweave.log` had no warning or error.
- No sound was heard when throwing an ice ball. `ICE_BALL_THROW` is new in protocol 2259, and the 26.60 Drop 4 resource pack has a break sound for the ice ball but no throw sound.
- No sound was heard when throwing a snowball either, while a bow was audible. Whether translation causes this is not known: it has not been compared with a 26.60 server.

Not covered by this test:

- Blocks new in 26.70, such as the calcite and ice brick sets. They still appear as Endweave's fallbacks.
- Frostbites, and the ice ball's break sound.
- 26.40 to 26.52 clients, which would also be sent `y_2026_drop_4`.

The change was proposed upstream in [EndstoneMC/endweave#91](https://github.com/EndstoneMC/endweave/pull/91).

## 2026-12-23: main build on three servers, with an Endstone server

Result: **passed on localhost**, except that throwing an item was silent on the 26.70 server (see the next entry).

Build under test:

- Verweave from `main` at `e708b2d`, which has Endweave at `a24f608`
- `Verweave.dll` SHA-256: `FE149E8EF93900E6ACEFB038A65944E1C3801EFC5061E704AF483A473AD55956`

Environment:

- Client: Minecraft Bedrock 1.26.60, protocol 2225, `"mode": "auto"`
- Server A: `127.0.0.1:19132`, BDS 1.26.60 with LeviLamina, protocol 2225, `online-mode=false`
- Server B: `127.0.0.1:19170`, BDS 1.26.70.3, protocol 2259, `online-mode=true`
- Server C: `127.0.0.1:19232`, BDS 1.26.71 with Endstone 0.11.18 (a custom build) and without Endweave, protocol 2259, `online-mode=true`

Joined in the order A, B, C, A in one client session. `verweave.log` shows bridging for B and C only, and no warning or error.

- B: the ice ball, icicle and ice crystal had their names and textures, and the icicle and ice crystal could be placed, with their sounds. This is the Drop 4 change from the entry above, now in `main`.
- C: terrain, movement, chat and other players looked right, and a command of a server plugin worked.
- A: throwing a snowball made a sound. On B it did not.

## 2026-12-23: sounds of thrown items (trial builds)

Result: **passed on localhost for the throw and breaking sounds; an eye of ender that shatters still sounds wrong**. `main` does not contain this change.

Cause: a 26.70 server plays a thrown item's sounds as the projectile's own, for example `throw` of `minecraft:ender_pearl`, where a 26.60 server sends `throw` of `minecraft:player`. A 26.60 client has no sound for the projectile, so it plays nothing. The packet's shape is the same, so Endweave passed it on unchanged.

Builds under test: `main` at `e708b2d` with temporary changes to the Endweave submodule and, in the first two, a sound log. None of them is committed here.

- First trial, sound change and a sound log. SHA-256: `5AE096C69745BF5AE357C0863073BD8DC243FA556E3605ACA9AEAC04C493E153`
- Second trial, which also logged untranslated connections, to compare servers A and B. SHA-256: `312B5DD6D004C61AA05B3187F6B444C6B1D4CE259CA37CB1BC30044125CE6203`
- Third trial, sound change without the log, and with the eye of ender's shattering sound dropped. SHA-256: `72DF3E362AA7F76B2C958437B53436641C98421D942D54E08AE0C4CD84656C00`

Same client as above, on server B unless noted:

- Throw sound heard: snowball, egg, ice ball, ender pearl, eye of ender, splash potion, lingering potion, bottle o' enchanting, wind charge and fishing rod.
- Breaking sound heard: ice ball, splash potion, lingering potion and bottle o' enchanting. The ice ball uses the snowball's throw sound and its own breaking sound.
- Placing and breaking blocks, doors, chests and dropping an item sounded as before.
- The ender pearl's teleport sound was heard on A and B, near and far. Both servers send the same event for it.
- Eye of ender that shatters: A sends `LevelEvent` 1041, the item frame break sound. B sends `death` of the eye, and the client plays what sounds like a death. The third trial made it silent, which is easy to mistake for an eye that survived, so that part was left out of the upstream change.

Not covered by this test:

- The exact change proposed upstream, which is the third trial without the dropped sound.
- 26.40 to 26.52 clients.

The change was proposed upstream in [EndstoneMC/endweave#92](https://github.com/EndstoneMC/endweave/pull/92).

## 2026-12-24: one probe per join, and a log line for connections left alone

Result: **passed on localhost**.

Build under test:

- Verweave from `main` at `eb929ce` with the change that adds this entry
- `Verweave.dll` SHA-256: `27F0CAF580C03DD7755B0C802518C876487A3DC6204004EFC220EDDF63EE8FB0`

Same client and servers as in the three-server test above. Joined in the order A, B, A, B, B, C in one client session; the second B was cancelled and joined again.

- `verweave.log` has one `/v1/join` answer for each of the six joins. Before this change each join had two.
- Both joins of A logged that the client and the server use the same protocol, so the connection passes through unchanged. The joins of B and C were bridged.
- No warning or error was logged.

Not covered by this test:

- Joining the same server again within one second, when the earlier probe may be reused. The two joins of B were about six seconds apart.

## 2026-12-24: other sounds a 26.70 server names differently (tracing build)

Result: **a villager's work sound is lost; an enderman's teleport is unsettled; the rest checked was heard**. Nothing was changed for these. Work on them is paused.

Build under test: `main` at `d9a6d2f` with an uncommitted change that logs the sounds and particles a server sends. Translation is the same as `main`. SHA-256: `CB318BC4F00DE23E8BF52B2FF4447F7910483B5BE0646EAEE8C2B5FECFB8C8C3`

Same client and servers A and B as in the three-server test above. What was heard was compared with the log.

- Villager at a stonecutter: A sends `block.stonecutter.use`. B sends `mob.villager.work_mason`, which a 26.60 client has no sound for. It came six times in about two minutes on B, and no work sound was noticed there. On A an unfamiliar sound was heard.
- Enderman teleport: A sends `LevelEvent` 1018. B sends the sound event `teleport` of `minecraft:enderman`. Some sound was heard on B, but the enderman's damage sounds covered it, so whether the client plays the teleport is not known.
- Heard on B: the frostbite's own sounds, a button, and a dispenser firing and failing to fire.

Not covered by this test:

- The other twelve villager professions. The 26.70.3 server program holds a `mob.villager.work_` name for each, and the 26.60 samples have none of them.
- A zombie turning into a frostbite and the music disc Flurry. The 26.60 samples have no sound for either.

## 2026-12-24: a 26.70 client on a 26.60 dedicated server (server-side prototype)

Result: **passed for one player in a short session**. The translation ran in the server; the client had no mods.

Build under test: the `server/` project on `feature/server-bridge`, uncommitted on top of `d9a6d2f`. SHA-256: `5075A054A996A0EC560B99274A1538EA4EA3F8666AF1AB4B66521C0F6B7DF86B`

- Client: 1.26.70.03, protocol 2259, without LeviLamina mods
- Server: `127.0.0.1:19132`, BDS 1.26.60.6 with LeviLamina 26.60.7, protocol 2225, `online-mode=false`, `transport=nethernet`. Lamium Server and LegacyScriptEngine were also loaded.

What was checked:

- Joining by address worked, although the server advertises protocol 2225 and version 1.26.60. The log has `Bridging protocol 2259 to 2225 (wire 2259 -> 2225)`.
- The player reported no problem with chat, block actions, chunk loading or how entities behave.
- Leaving and joining again about four seconds later worked. The log has a second `Bridging protocol` line, and the player reported no problem.
- In both sessions, about four minutes in all, the log had no translation error and no dropped or refused packet.

Not covered by this test:

- Players on 26.60 and 26.70 at the same time. Only the unit tests cover two connections.
- Long sessions and survival play
- The disconnect after a packet that cannot be translated. It was changed after this test and has only a unit test for the bridge half.
- `online-mode=true`, a 26.71 client, joining from the LAN list, and joining over the internet

### Turning the mod off and on again with a translated player

Result: **passed once**, with the build merged as `cbacc9b`. SHA-256: `2D204B4B88D0C68433ABBDA192DEFB5DB28A5F258E2357DFD69FCACBDFC4A037`. Same server as above; the client joined with protocol 2259.

- `ll disable Verweave` disconnected the player at once. The game showed "Verweave was turned off on this server, and your game is on another version."
- The server log has the translated `disconnect (5)`, `Disconnected 1 client(s) on another version`, and then the player's disconnect. The server kept running with no players left.
- `ll enable Verweave` about two minutes later, without restarting the server, let the same player join again. The log has a new `Bridging protocol` line and no translation error in the 17 seconds until the player left.
- Not covered: a player on the server's own version staying connected, and several players at once.

## 2026-12-24: a public server across the Internet

Result: **joined in manual mode, and in auto mode after a fix**, both for a short stay. Before the fix, auto mode could not find the protocol and the client was told to update. The server is not named here.

Build under test, before the fix: the friend-join trial (`diag/friend-join`), which translates like `main`. DLL SHA-256 starts with `D5F6DA780DF8`. Client: 1.26.60.05, protocol 2225. The server reports 1.26.70, protocol 2259, and was added by name on port 19132.

- `"mode": "manual"` with `target_protocol` 2259: the connection was bridged 2225 to 2259 and the player reported getting in. The log has no translation error or dropped packet in the 24 seconds until the player left. The player left on their own, although the server reported it as reason 55 (`Kicked`) with no message.
- A 26.60 client without Verweave could not join the same server, so the server does not appear to accept that version by itself.
- `"mode": "auto"`: refused with "Game update required", for two reasons. The game had resolved the name to an IPv6 address, which the probe did not put in brackets, so the request failed before it was sent. The server also does not answer `/v1/join` on its own port over IPv4 or IPv6, only on `https://<name>/v1/join`.

The fix: IPv6 addresses get brackets, and a server added by name is also asked over HTTPS. Tested with the client build of `fix/auto-mode-hostname`. SHA-256: `3AF043D69D13C7F627C0A72B2F4C62DCC9141FDBAB5942500ADD836AB4E76787`.

- `"mode": "auto"`: the player joined the same server. The HTTPS address reported protocol 2259 in 129 ms, and the connection was bridged 2225 to 2259 about a second later. The server's own port still did not answer.
- The log had no translation error or dropped packet when it was read, under a minute after joining.

Changed after this test: the HTTPS address is asked only for servers on port 19132, as this one is, because its answer does not say which port it is for.

Not covered: a longer stay, what was done in the world, and a server whose own port and HTTPS address report different protocols, which only the unit tests cover.

## 2026-12-24: a friend's world

Result: **joined and played** from 1.26.60.05 (protocol 2225) in a friend's ordinary 1.26.70 world (protocol 2259), with trial builds. Chat typed on 26.60 does not reach the other players. The friend and the world are not named here.

How the join got there:

- Connecting straight to the address in the friend list reached the host but was refused: reason 45 (`NotAllowed`) without an invite, 136 (`NonceMissing`) with one. The host expects a nonce that a player gets by joining the Xbox session.
- The trial build of `diag/friend-join-session` shows the session to the game with the game's own version and leaves the join to the game. The nonce was then present, and the host accepted the player.
- A 26.70 transfer lobby in the friend list was joined the same way, and the server it transfers to was joined after auto mode asked it for its protocol.
- Two joins in between ended with reason 95 (`NetherNetNegotiationTimeoutWaitingForResponse`). The unmodified 26.70 client could not join at that time either. The friend was playing online in a second game instance, and joining worked once that was closed.

What the player checked in the friend's world:

- Leaving and joining again, placing and breaking blocks, taking items from a chest and putting them in, skins and changing them, held items, commands, and death messages all worked. Ice balls had their texture and could be thrown.
- Chat did not arrive in either direction at first. The host sends chat as `ChatPacket` (361), which was dropped. With the trial build `699A693BE73D` (start of its SHA-256), the friend's chat was shown.
- Chat from 26.60 still does not reach the friend. `/tell` works both ways.
- `verweave.log` had no translation error, and no dropped packet other than chat before that fix.

Not covered: several guests at once, long sessions, Realms, and a host on a version other than 26.70.

### The version that finds the game function by its code

Result: **joined and rejoined**, with the client build of `feat/friend-worlds`. SHA-256: `91F614B021AA25EC7563659A12DA8173F6C0EB7F290FDB0DF6A59C4AC1F17886`. Same client version and the same kind of world as above.

- Joining the friend's world from the friend list worked, and so did leaving and joining again. Both connections were bridged 2225 to 2259, and the log has no translation error or dropped packet.
- The first chat message brought up the notice that other players cannot see it, in Japanese, the game's language.
- An earlier build of the same branch joined the 26.70 transfer lobby and the server behind it.
- Two connections shortly before had no address and a host that was not in the friend list, so they were passed through unchanged, and joining failed. As far as the player remembers, that was a Featured Server, which Verweave does not support.
- Not covered with this build: seeing the friend's chat, which worked with the trial build above, and the English and Chinese notices.

## 2026-12-24: a 26.70 friend in a world opened on 26.60

Result: **joined, played and rejoined**, with `share_world_as_26_70` on. The friend and the world are not named here.

Build under test: client build of `94292cb`, the first commit of this change; only a comment and documents changed after it. SHA-256: `50E08F8906EAE1107A437F9DE00F10FF3526DA3769DC8C6F5F3E639651922463`

- Host: 1.26.60.05, protocol 2225, `"mode": "auto"`, `log_packets: true`
- Guest: 1.26.70 without mods, protocol 2259

Alone first: a world opened with the setting on played as usual. The log has the line that it was published as protocol 2259, and the host's own connection was not translated.

With the friend, as the player reported:

- Chat in both directions, movement, placing and breaking blocks, a chest, and handing items over all worked.
- After leaving and joining again, the friend's inventory, game mode and position were kept.
- When the host closed the world, the friend saw the usual message that the host had disconnected them.

The log has three joins in about four minutes, each bridged 2259 to 2225, and the translated `disconnect (5)` at the end. It has no warning, error or dropped packet.

Not covered:

- Several guests at once, long sessions and joining through an invite
- Friends on 26.60 while the setting is on, with or without Verweave
- `ll disable Verweave` while a friend is in the world

### The dedicated server mod after its hooks moved

Result: **passed for one player at a time**, with the server build of the same commit. SHA-256: `ADCA45A757AD4273C407F9E4F58B77E1751C1AB76A7F27611936F0B7DDB05CBE`. The server mod's hooks moved to `src/network` in this change, so it was checked again on the 1.26.60.6 server of the earlier server test, joined by address.

- A 26.70 client without mods joined and was bridged 2259 to 2225. The player reported no problem with moving, placing and breaking blocks, and chat.
- `ll disable Verweave` disconnected that player at once, with the explanation in Japanese, the game's language. After `ll enable Verweave` the same client joined again and was bridged.
- A 26.60 client joined with Verweave and then without it, and the player reported no problem with either. The log says both connections passed through unchanged.
- The log has no warning, error or dropped packet.
- Not covered: several players at once, and the English and Chinese explanations.

## 2026-12-24: the release files of 0.1.0-beta.1

Result: **passed in short sessions**, for both mods. This is the build that CI made from `main` at `2576dc6` ([run 51586098739](https://github.com/amatouhake/Verweave/actions/runs/51586098739)); `main` has only had changes to text and comments since. The release itself is built again from its tag.

- `Verweave-0.1.0-beta.1-client-windows-x64.mcmod` SHA-256: `2D93BFB7F9E1D51D9B13CF419B1774BB5865E299AC1BF7059EF87326A40AA028`, its `Verweave.dll`: `F04F7C60F82084D42CD439A7A71DD003E43503B6637FC647974D2CF9E73BA01B`
- `Verweave-0.1.0-beta.1-server-windows-x64.mcmod` SHA-256: `155C36D2285AFD8AB05B4C36C24E4FE4DED385D2640A4532108FB5995191E58D`, its `Verweave.dll`: `8FFC2B6046F08B0B41DEF18A661491BF8B3A08A9C2605769EE1C405B726803D8`

As the player reported, with what the logs show:

- **Import:** the client's `.mcmod` file was imported in LeviLauncher over an older build. The installed DLL is the one in the file. The old settings and logs were gone, as the README warns, and the game started with the defaults (`"mode": "auto"`, `log_packets: false`).
- **Client, 1.26.70 server:** the 1.26.60.05 client joined BDS 1.26.70.3 on the same PC by address twice, both bridged 2225 to 2259. Moving, blocks, chat and a chest worked, and so did opening a local world.
- **Client, a friend's 1.26.70 world:** joined from the friend list and joined again, both bridged 2225 to 2259. Blocks, a chest, seeing the friend's chat and `/tell` both ways worked. This path had not been tried since its code was rearranged for letting 26.70 friends in. The friend and the world are not named here.
- **Server:** a 26.70 client without mods joined BDS 1.26.60.6 with `online-mode=false` on the same PC twice, both bridged 2259 to 2225. Moving, blocks and chat worked.

The logs have no warning or error. The server's log, with `log_packets: true`, has no dropped packet either; the client did not log packets.

Not covered: long sessions, several players at once, `online-mode=true` with the server mod, and `share_world_as_26_70` with this build.
