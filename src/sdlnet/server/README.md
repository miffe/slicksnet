# Slicks 'N' Slide master server

One Go binary: `/api`, STUN, lobby, NAT introduction/relay, frame authority for server-hosted games
and the WebRTC bridge for browsers. The web site (the game's Emscripten build, landing page and the
DOS/Windows downloads) is a plain directory served by the web server: `../dist_web.sh`.
Wire protocol: `../notes/protocol.md`.

## Build

```sh
./build.sh            # embeds the data CRCs, produces ./slicks-server
go vet ./... && go test ./...
```

`internal/web/embed/data.txt` is generated (gitignored): CRC32 of `SLICKS.000`, `SLICKS.DAT` and every
`data/*.SS` track. Without it `go build` still works and the server skips HELLO/MATCH data validation
(a warning is logged).

## Web site

```sh
../dist_web.sh                              # web build + DOS/Windows zips -> ../build/dist/www/
../dist_web.sh user@host:/srv/slicks/www/   # ... and rsync it there (--delete: also remove old files)
```
The directory holds `index.html` (landing page), `SLICKS.html/.js/.wasm/.data` (the game),
`downloads/slicksnet-{win64,dos}.zip`. Deploy the server binary and the site together: the game
validates its data against the server's checksums.

## Run

| flag | default | |
|---|---|---|
| `-http` | `:8080` | HTTP (site, `/api/games`, `POST /api/rtc`); plain HTTP, meant behind a reverse proxy |
| `-udp` | `:27651` | the single UDP port: game protocol (0x53), STUN (0x00-0x03) and WebRTC ICE/DTLS (0x14-0x3F) |
| `-name` | `Slicks master server` | name reported by the API |
| `-public-ip` | | public IPv4 **or host name** advertised in WebRTC ICE candidates when the host is behind NAT/port forward; a host name (e.g. dynamic DNS) is resolved at start and every `-public-ip-refresh` |
| `-public-ip-refresh` | `5m` | how often a `-public-ip` host name is resolved again (new browser connections use the new address) |
| `-version` | | print the build version (git commit + build date, set by `build.sh`) and exit; also in the startup log |
| `-www DIR` | | also serve a site directory (development/tests; in production nginx serves it) |
| `-v` | | debug logging |

SIGINT/SIGTERM shut down gracefully. `X-Forwarded-For` is used for logging only.

## Deployment behind nginx

nginx serves the site directory and passes `/api/` to the server. **UDP port 27651 must be
opened/forwarded directly to the server** (STUN, the game protocol and all WebRTC traffic use that one
port; nothing else). If the server is behind NAT, pass `-public-ip <public address>`.

```nginx
server {
    listen 443 ssl http2;
    server_name slicks.example.org;
    # ssl_certificate ...; ssl_certificate_key ...;

    root /srv/slicks/www;               # ../dist_web.sh output
    index index.html;
    types { application/wasm wasm; }    # (older mime.types lack it)
    # always revalidate: a cached SLICKS.js/.wasm from an older deployment would run old game code
    # against the new server; unchanged files still answer 304 (ETag / Last-Modified)
    add_header Cache-Control "no-cache";
    location /downloads/ { add_header Cache-Control "public, max-age=3600"; }

    location /api/ {
        proxy_pass http://127.0.0.1:8080;
        proxy_http_version 1.1;
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
        proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto $scheme;
        client_max_body_size 128k;   # SDP offers are small
    }
}
```
(`gzip on; gzip_types application/wasm application/octet-stream text/javascript;` in nginx shrinks the
download considerably; `.zip` files are already compressed.)

## systemd

```ini
# /etc/systemd/system/slicks-server.service
[Unit]
Description=Slicks 'N' Slide master server
After=network.target

[Service]
ExecStart=/opt/slicks/slicks-server -http 127.0.0.1:8080 -udp :27651 -name "My Slicks server" -public-ip slicks.miffe.org
DynamicUser=yes
Restart=on-failure
NoNewPrivileges=yes
ProtectSystem=strict
ProtectHome=yes

[Install]
WantedBy=multi-user.target
```

## Notes on protocol details the spec leaves open

- `GAMEINFO` is 38 bytes (the field list sums to 38; the spec's "36" is a typo). IPv4 addresses
  (`GAMEINFO.ip`, `INTRODUCE.ip`) are the 4 address bytes in network order (`a.b.c.d` on the wire as
  `a b c d`); ports are u16 LE.
- Game ids: server-hosted sessions use their session id (1..255); in-game hosts get ids from 256.
  `CONNECT` to a server-hosted game id answers `CREATED{session}` (0 = no such game).
  `CREATED` with session 0 = table full.
- `RELAY`: client -> server carries the host's game id. Server -> in-game host carries a per-client
  token (allocated by the server) instead; the host answers with the same token. Server -> client
  carries the game id again.
- Relayed owner messages (MATCH, RACE_SETUP, NEXT) and SHOP_DONE go to every peer, the sender included (the game waits for its own copy);
  CHAT goes to everybody. A rejected MATCH (unknown track / CRC) is answered to the owner with a CHAT
  "server: ...". When the owner of a server-hosted session leaves, the others receive REFUSE
  ("the host left").
- `LOBBY.state`: 0 lobby, 1 match in progress (after MATCH until NEXT(end) / END_MATCH race / owner
  leaving); joining is refused while a match runs. Slot `ready` = READY received for the current race.
- If the clock is slower than 70 ticks/s (`dt` would be 0) no frame is emitted for that clock step.
