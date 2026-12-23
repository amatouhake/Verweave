# Validation

The mod was called Noboundaries until 2026-12-22. Records from before that keep the old names (`Noboundaries.dll`, `mods/Noboundaries/`, `noboundaries.log`, `"enabled"`); they are left as they were written. `"enabled": true` there corresponds to `"mode": "manual"` now.

## 2026-12-21: protocol 2225 client on a protocol 2259 server

Result: **passed for a local vanilla server smoke test**.

Build under test:

- Noboundaries working tree after the unified-memory-operator fix
- Deployed `Noboundaries.dll` SHA-256: `2D2491ABCFC88D1BE80E3CEB21269E9127604435FDD8D5BFCB14B589864F951E`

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
- Noboundaries logged `Bridging protocol 2225 to 2259 (wire 2225 -> 2259)` at each connection.
- The first translated packet types included `networksettings`, `resourcepackstack`, `startgame`, `itemregistrypacket`, `biomedefinitionlist`, `creativecontent`, `inventorycontent`, `craftingdata`, `fullchunkdata`, `subchunkpacket`, `playerauthinputpacket`, `inventorytransaction`, `itemstackrequest`, `itemstackresponse`, and `text` in the expected clientbound/serverbound directions.
- The Noboundaries logs contained no warning, error, translation failure, or dropped-packet message during the joins or play session.
- The game log contained no Noboundaries error. Lamium and arke logged normal startup and runtime messages.

Not covered by this smoke test:

- Realms, Featured Servers, remote Internet servers, and servers with authentication-required configurations.
- Every packet type or gameplay feature.
- Long-session stability.
- Correct visual representation of blocks, items, entities, sounds, or effects introduced after 26.60; those remain limited to Endweave's fallbacks.
- Behavior when the configured target protocol does not match the server.

## 2026-12-22: online-mode=true server, direct connect versus LAN discovery

Result: **passed for a direct server entry against an authentication-required server; the LAN-discovered join fails before the protocol layer, outside what the mod translates**.

Build under test:

- Same deployed `Noboundaries.dll` as the first test, SHA-256 `2D2491ABCFC88D1BE80E3CEB21269E9127604435FDD8D5BFCB14B589864F951E` (verified unchanged)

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
- The LAN attempts produced no Noboundaries log activity at all: no bridging message and no packets. The connection never reached the first Bedrock packet, so the failure is in NetherNet/WebRTC session establishment, below the packet protocol the mod rewrites and translates.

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

- Verweave built from `main` at `fa2c627`, installed as `mods/Verweave/` with `mods/Noboundaries/` moved out of `mods/`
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
