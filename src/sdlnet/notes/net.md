# sdlnet – network version of the SDL3 port

Cloned from `src/sdl` at commit b307d77. Plan: deterministic lockstep with a frame authority (in-game host
or the Go master server); see the phases in the commit history.

## Phase 1: lockstep path + record/replay (done)
- `netgame.c/.h`: race setup block (settings from laps on, rule globals, `-wpns`/`-ejvb` flags, players:
  type, profile name/level/flags, colours, car, money, points, upgrades, grid slot; per-race RNG seed;
  little-endian, also the future network format), frames `{dt, packed controls per slot, events}`.
- Hooks: `play_race` → `net_race_sync(track)` after the shop (applies/records the setup, zeroes the special
  block tables the original carried over between races, sets the RNG state); `wait_frame` →
  `net_frame_begin(&s_dt)` (dt + controls of all human slots from the frame); end of each loop iteration
  → `net_frame_end(&s_race_over)` (events END_RACE / END_MATCH, hash); `race_init` resets the statics the
  original never reset (`s_fire_held`, `s_smoke_count`, `s_collided_with`, …) in lockstep races.
- In a lockstep race keyboard (`keyboard_to_controls`) and joysticks (`read_local_joystick`) write
  `g_net_local_ctl`; `g_player_controls` of human slots only comes from frames. Edge flags in
  `read_player_joystick` still follow `g_player_controls`.
- `rng_state_get/set` (main.c): the full 32-bit Borland LCG state.
- Test harness: `SLICKS_NETREC=file` (records local races through the lockstep path),
  `SLICKS_NETPLAY=file` (replays without menus/shop/key waits, exits), `SLICKS_NETHASH=file|-` (hash of the
  simulation state per frame, `race_state_hash` in race.c). Web: `SLICKS.html?file.REC=url&env.SLICKS_NETPLAY=REC&env.SLICKS_NETHASH=-`.
- **Verified**: a 1422-frame race recorded on Linux replays with identical per-frame hashes on Linux,
  Windows (MinGW/Wine), DOS (DJGPP/DOSBox-X) and the web (Emscripten/Chromium).
- Track lookup by name is case-insensitive (DJGPP lists 8.3 names in lower case).

## Phase 2: UDP layer + Watt-32 (done)
- `plat_net.c/.h`: non-blocking IPv4 UDP (`plat_udp_open/send/recv`, broadcast, `plat_net_resolve`,
  `plat_net_local_ip`) on BSD sockets: Linux, Winsock 2 (Windows, links ws2_32), Watt-32 (DOS). The web
  backend is a stub until Phase 5 (WebRTC).
- Watt-32 (DJGPP builds): fetched at a pinned commit into `build/_watt32-src` and built with its own
  `configur.sh djgpp` + `djgpp.mak`. The errno tables a cross build can't generate are committed in
  `thirdparty/watt32/` (`tools/gen_watt_errno.sh` regenerates them by running Watt-32's `util/errnos.c`
  in DOSBox-X). Watt-32's `gethostid()` is in network byte order.
- DOSBox-X: `dosbox.conf` has an NE2000 on the slirp backend (the host is 10.0.2.2; UDP 27651 forwarded
  for hosting); `run.sh --djgpp` fetches the Crynwr packet driver (`tools/fetch_pktdrv.sh`, FreeDOS 1.2
  repository) and loads `NE2000.COM 0x60 3 0x300` before the game; `WATTCP.CFG` = DHCP.
- `UDPTEST` (`tools/udptest.c`, native targets): `listen PORT` / `send HOST PORT TEXT` / `bcast PORT TEXT`.
- **Verified**: DOS (DOSBox-X, DHCP 10.0.2.15) → Linux listener and back; Windows (Wine) → Linux and back;
  Linux broadcast received by a Linux listener.

## Phase 3: protocol, in-game host, LAN, lobby (in progress)
- `notes/protocol.md` (v1), `netproto.c` (buffers, CRC32, reliable channel), `netauth.c` (in-game frame
  authority), `netclient.c` (connection, LAN discovery), `netgame.c` online mode (MATCH, shop exchange,
  owner's RACE_SETUP, READY/GO, frames, INPUT, HASH, EVENT, ai_mask, intermission), `netui.c` (main-menu
  NETWORK item: host, LAN list, join by address with NET.CFG, lobby). `tools/nettest.c`: protocol test.
- Test switch `SLICKS_NETAUTO=host:N | join | join:ADDRESS`.
- Fixes found with DOS: a RACE_SETUP right behind the last SHOP_DONE was dropped by the shop wait loop;
  READY now comes after the track is loaded (`net_race_ready`); FRAMES are acknowledged (INPUT `have`)
  and resent from there, with a 512-frame history; the authority paces the slowest machine (INPUT
  `done`, at most 4 frames lead) and dt = timer ticks elapsed in real time (like the original on a slow
  PC); 15 s timeout (a DOS machine doesn't poll while loading); the network is polled at most once per
  ms (Watt-32 is expensive per call); a held Esc no longer leaves the session; status text restored.
- `tools/net2test.sh [host|djgpp|mingw] [OUTDIR]`: Linux host + client, screenshots, hash comparison.
- **Verified**: Linux host with a Linux (1354 frames), DOS/DOSBox-X (289, paced by the slower DOS
  machine) and Windows/Wine (1343) client: identical frame hashes.
- Master server client (Internet games): NETWORK → INTERNET GAMES lists the master's games (and
  "CREATE A GAME ON THE SERVER"); MASTER SERVER sets its address (NET.CFG line 2; default
  slicks.miffe.org; `SLICKS_MASTER=host[:port]` overrides). In-game hosts also REGISTER there and punch on
  INTRODUCE; clients punch, HELLO directly and fall back to RELAY after 3 s (`SLICKS_FORCE_RELAY` tests
  it). Relaying is inside NetConn (relay_id/relay_via), relayed peers have the address {0, token}. The
  client uses one socket for the master and the game (its NAT mapping is the introduced one).
- Track CRCs: the track list stores names without ".SS" – the CRC paths now append it.
- **Verified** (Go server on 127.0.0.1:27700): server-hosted game Linux+Linux (1358 frames) and
  Linux+DOS (287), in-game host listed on the master + direct join (1351) and forced relay (1354), all
  with identical frame hashes.

## Phase 5: web client (done)
- `web/net.js` (Emscripten JS library): RTCPeerConnection to the page's origin (`POST api/rtc`,
  non-trickle), channels `ctl` (reliable, ordered) and `game` (unordered, no retransmits); messages
  queued for C. `plat_net.c` (__EMSCRIPTEN__): one virtual socket, every packet to the server (REL/ACK
  and lobby requests on `ctl`, the rest on `game`), received packets come "from" the last destination.
- The browser can create and own games on the server (CREATE A GAME ON THE SERVER) and join any listed
  game; in-game hosts are reached through the server's RELAY. It can't be an in-game host itself (no
  incoming connections in a browser) or use the LAN; the NETWORK menu shows only INTERNET GAMES.
- `tools/netwebtest.sh`: local Go server + Linux player creating a game + Chromium player joining.
- **Verified**: Linux + browser race, 1246 identical frame hashes.
- Status line restore: x_get_pbm takes the width in pixels.

## Phase 6: robustness (done)
- Full match: F9 (owner) ends a race → results → intermission (owner: ENTER next race / F10 end; the
  others wait) → shop → next race. Verified (`SCENARIO=match`, 2406 identical frames over two races).
- Leaving: Esc + Y in a race → the others continue, the slot becomes a computer driver (ai_mask); the
  leaver gets a locally made END frame (not logged as a hash) and returns to the menu. Verified
  (`SCENARIO=leave`).
- The lobby shows CHAT lines (e.g. the master server's reason for rejecting a match).
- Known limits: no rejoin; save game is local only; car changes between races (original intermission)
  aren't offered online; a peer silent for 15 s (e.g. a crashed machine) stalls the race until it is
  dropped.

  server/README.md).
