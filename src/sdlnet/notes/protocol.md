# Slicks 'N' Slide network protocol (version 1)

Shared contract of the game (C, `src/sdlnet/net*.c`) and the Go master server (`src/sdlnet/server/`).
Deterministic lockstep: every machine simulates the whole race; only inputs travel. A **frame authority**
(the in-game host, or the master server for server-hosted games) produces numbered frames.

## Roles
- **Authority (A)**: owns a session: peers, slot table, frame clock. In-game host: runs inside the
  hosting game (its own client is peer 0, connected internally). Server-hosted: the Go server.
- **Owner**: the peer that created the session (in-game host: peer 0; server-hosted: the first peer).
  Decides match flow (start, race setups, intermission). Messages that only the owner may send are
  marked (owner); A drops them from anyone else.
- **Peer**: one machine, 1–4 local human players. Max 4 humans per session (4 slots total).

## Transport
- UDP, default port **27651** (in-game host and master server). Max datagram 1400 bytes.
- Every datagram starts with a 4-byte header:
  ```
  0 u8  magic 0x53 ('S')   – the server demultiplexes its single UDP port by the first byte:
                             0x00-0x03 STUN, 0x14-0x3F DTLS (WebRTC), 0x53 this protocol
  1 u8  version 1
  2 u8  type (below)
  3 u8  session (session id assigned by A in WELCOME; 0 before)
  ```
- All integers little-endian. Strings: fixed-size, NUL-padded byte arrays (CP437).
- **Reliable channel** (per peer pair, ordered): type `REL` carries `seq u16` + one message (`mtype u8` +
  body). The sender keeps unacked messages and resends all of them, in order, every 200 ms. The receiver
  delivers only `seq == expected` (then `expected++`), and always answers with `ACK {next_expected u16}`
  (cumulative). Duplicates/out-of-order are dropped (the sender resends). Seq starts at 0 per connection
  (HELLO resets it).
- A peer is dropped after 15 s without any packet (a slow DOS machine does not poll while loading a track); everyone sends at least `PING` every 1 s.

## Unreliable message types
| type | name | direction | body |
|---|---|---|---|
| 0x01 | DISCOVER | broadcast → port 27651 | `u32 nonce` |
| 0x02 | ANNOUNCE | host → asker | `u32 nonce, char name[24], u8 humans, u8 max_humans(4), u8 state (0 lobby, 1 playing), u16 port` |
| 0x03 | PING | any | `u32 time_ms` |
| 0x04 | PONG | any | `u32 time_ms` (echoed) |
| 0x10 | INPUT | peer → A | `u32 seq, u32 race, u32 have, u32 done, u8 n, n × (u8 slot, u8 ctl)` – latest controls of the peer's humans, sent every simulated frame while racing; A keeps the newest `seq` per peer. `have`: frames 0..have-1 of `race` received (acknowledgement); `done`: frames simulated (pacing) |
| 0x11 | FRAMES | A → peers | `u32 race, u32 first, u8 count, count × FRAME` – per peer: the frames not sent to it yet plus the last 8 (loss); if its `have` hasn't advanced for 200 ms, from `have` again (up to 150 frames). A keeps the last 512 frames |
| 0x12 | HASH | peer → A | `u32 race, u32 frame, u32 hash` – every 35th frame (frame % 35 == 0) |
| 0x20 | REL | both | `u16 seq, u8 mtype, body` |
| 0x21 | ACK | both | `u16 next_expected` |
| 0x30 | PUNCH | peer ↔ peer | `u32 nonce` (NAT hole punching, see master server) |

`FRAME` (7 bytes): `u8 dt, u8 ctl[4], u8 events, u8 ai_mask`
- `dt`: timer ticks simulated (1..45); `ctl[slot]`: bit0 accel, bit1 brake, bit2 left, bit3 right, bit4 fire.
- `events`: bit0 END_RACE (race over after this frame), bit1 END_MATCH (skip the rest of the playlist).
- `ai_mask`: bit n = slot n becomes a computer driver from this frame on (its peer left).
- `race`: race number in the match (0, 1, …); frames of another race are ignored.

## Reliable messages (mtype, inside REL)
| mtype | name | direction | body |
|---|---|---|---|
| 0x01 | HELLO | peer → A | `u8 game_version (2), u8 nlocal, nlocal × PLAYER, u32 crc_slicks000, u32 crc_slicksdat` |
| 0x02 | WELCOME | A → peer | `u8 session, u8 peer_id, u8 nlocal, nlocal × u8 slot` |
| 0x03 | REFUSE | A → peer | `char reason[64]` (full, running, version/data mismatch) |
| 0x04 | LOBBY | A → all | `u8 owner_peer, u8 state, 4 × SLOTINFO` (whenever peers/slots change) |
| 0x05 | LEAVE | peer → A | – |
| 0x06 | PEER_LEFT | A → all | `u8 peer_id, u8 slot_mask` (lobby/shop; in a race see FRAME.ai_mask) |
| 0x10 | MATCH | owner → A → all | `u32 match_seed, u16 tick_hz_x100, SETTINGS, u8 ntracks, ntracks × (char name[9], u32 crc), 4 × SLOTDEF` |
| 0x11 | SHOP_DONE | peer → A → all | `u8 n, n × (u8 slot, u8 car, i16 money, 13 × i16 upgrades)` |
| 0x12 | RACE_SETUP | owner → A → all | `u32 race, u16 len, len bytes` = the race setup block (netgame.c `setup_write`) |
| 0x13 | READY | peer → A | `u32 race` – race loaded, waiting for frames |
| 0x14 | GO | A → all | `u32 race` – frames of this race start now (sent when every peer is READY) |
| 0x15 | EVENT | owner → A | `u8 events` – injected into the next frame (END_RACE / END_MATCH) |
| 0x16 | RACE_DONE | peer → A | `u32 race, u32 last_frame` – A stops the frame clock at the first one |
| 0x17 | NEXT | owner → A → all | `u8 choice` – after a race: 0 next race, 1 end match |
| 0x18 | DESYNC | A → all | `u32 race, u32 frame` – hashes differed: the race is aborted |
| 0x19 | CHAT | any → A → all | `char text[64]` (lobby) |

Track CRCs (MATCH) are CRC32 of the `.SS` file with bytes 0x08..0x16a (TOP 10 records, race count,
checksum – rewritten by the game after races) counted as zeros (`net_track_crc32`).

`PLAYER` (30 bytes): `char name[21], u8 level, u8 flags, u8 colors[6], u8 car`
`SLOTINFO` (33 bytes): `u8 type (0 empty, 1 computer, 0xFF human), u8 peer, PLAYER player (from HELLO), u8 ready` – the owner builds MATCH's SLOTDEFs for the humans from these
`SLOTDEF` (31 bytes): `u8 type, PLAYER player` (same order as the race setup)
`SETTINGS` (22 bytes): the 11 option values from `laps` on (`i16` each, see `GameSettings`).

## Session flow
1. **Discovery** (LAN): client broadcasts DISCOVER; in-game hosts (in lobby state) answer ANNOUNCE.
   Internet games: from the master server (below).
2. **Join**: HELLO → A checks protocol, data CRCs, free slots → WELCOME (assigns slots, lowest free first)
   or REFUSE; then LOBBY to everyone.
3. **Match**: owner sends MATCH (its settings, playlist with track CRCs, slot table: humans in slot
   order, then the owner's computer drivers). A relays it. Every peer resets money/upgrades exactly like
   a local new game (`main.c`), using `match_seed` for anything random.
4. **Per race** (`race` = 0, 1, …):
   - shop on every machine for its own humans → SHOP_DONE (relayed to all);
   - when the owner has every human's SHOP_DONE it builds the race setup (seed = hash(match_seed, race))
     → RACE_SETUP; every peer applies it, loads the track → READY;
   - A sends GO and starts the frame clock: at most **70 frames/s**, and a new frame only while every
     peer's `done` is at most 4 frames behind (the slowest machine sets the pace, like the original game
     on a slow PC). `dt` = timer ticks elapsed in real time since the previous frame
     (`tick_hz_x100/100` ticks per second; at least 1, at most 45: below that the race slows down);
     each frame takes the newest INPUT of every human slot (unchanged if none arrived), plus pending
     EVENTs and ai_masks;
   - peers simulate every frame in order (no skipping; when behind they run frames without waiting for
     vsync), send HASH every 35 frames; A compares hashes of the same frame → DESYNC on mismatch;
   - the race ends inside the simulation (identical everywhere) → RACE_DONE; A stops the clock.
   - after the race: owner shows the intermission and sends NEXT; others wait.
5. Leaving: LEAVE or timeout → PEER_LEFT (lobby/shop) or `ai_mask` in the next frame (race). If the owner
   leaves an in-game hosted session, the session ends.

## Master server (Go)
Same UDP port demultiplexed by first byte; HTTP for the web site and `/api`.

| type | name | direction | body |
|---|---|---|---|
| 0x40 | LIST | client → server | `u32 nonce` |
| 0x41 | LISTED | server → client | `u32 nonce, u8 n, n × GAMEINFO` (several packets if needed) |
| 0x42 | REGISTER | in-game host → server | `char name[24], u8 humans, u8 state` – every 5 s while hosting on the internet |
| 0x43 | CREATE | client → server | `char name[24]` – a server-hosted session; reply WELCOME-less: client then sends HELLO with `session = returned id` via 0x44 |
| 0x44 | CREATED | server → client | `u8 session` |
| 0x45 | CONNECT | client → server | `u32 game_id` – in-game host (id ≥ 256): server sends INTRODUCE to both; server-hosted (id = session 1..255): answered by CREATED{session} (0 = gone) |
| 0x46 | INTRODUCE | server → both | `u8 ip[4] (network order), u16 port` (the other side's public address): both send PUNCH; if the host doesn't answer HELLO within 3 s, the client uses RELAY |
| 0x47 | RELAY | client ↔ server ↔ host | `u32 id, …protocol packet` – client→server and server→client: id = the host's game id; server↔host: id = a per-client token chosen by the server (the host answers with the same token) |

`GAMEINFO` (38 bytes): `u32 game_id, char name[24], u8 humans, u8 max, u8 state, u8 kind (0 server-hosted, 1 in-game host), u8 ip[4] (network order, a.b.c.d), u16 port`

- **STUN**: RFC 5389 Binding requests on the same port are answered (XOR-MAPPED-ADDRESS) – clients learn
  their public address; WebRTC (browsers) uses it too.
- **Server-hosted sessions**: the server is A (frame clock, relays, hash check) but never simulates.
- **Web clients**: WebRTC data channels to the server (`POST /api/rtc` SDP offer → answer). Channel
  `ctl` (reliable, ordered) and `game` (unordered, maxRetransmits 0) carry exactly these protocol
  packets; the server bridges them into sessions like a UDP peer (and through RELAY to in-game hosts).
- `GET /api/games` → JSON list (same data as LISTED).
