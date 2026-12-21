# Validation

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
