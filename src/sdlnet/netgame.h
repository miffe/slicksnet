/* netgame.h - lockstep races (sdlnet).
 *
 * In a lockstep race every machine runs the full simulation and only inputs travel: each simulation
 * frame comes from a frame source as { dt, controls of every human slot, events }. Keyboard and
 * joystick input of local humans goes into g_net_local_ctl instead of g_player_controls, and the
 * frame source decides when it takes effect. The race starts from a "race setup" (settings, rules,
 * players, cars, money, upgrades, grid, RNG seed) that is identical everywhere.
 *
 * Frame sources so far (Phase 1, no network yet):
 *   SLICKS_NETREC=file   normal local play through the lockstep path; every race's setup and frames
 *                        are recorded to file
 *   SLICKS_NETPLAY=file  replays a recording (no menus, no shop) and exits afterwards
 *   SLICKS_NETHASH=file  writes "race frame hash" per simulation frame (with either of the above), to
 *                        compare platforms
 */
#ifndef NETGAME_H
#define NETGAME_H

/* packed controls of one human slot */
#define NET_CTL_ACCEL   0x01
#define NET_CTL_BRAKE   0x02
#define NET_CTL_LEFT    0x04
#define NET_CTL_RIGHT   0x08
#define NET_CTL_FIRE    0x10

/* frame events (applied at the end of the frame) */
#define NET_EV_END_RACE  0x01   /* race over (F9 / quit race) */
#define NET_EV_END_MATCH 0x02   /* rest of the playlist skipped (F10 / quit game) */

typedef struct NetFrame {
    byte dt;                    /* timer ticks simulated by this frame (1..MAX_DT) */
    byte ctl[4];                /* NET_CTL_* per slot (only human slots are used) */
    byte events;                /* NET_EV_* */
} NetFrame;

extern byte g_net_lockstep;                 /* a lockstep race is running */
extern volatile PlayerControls g_net_local_ctl[4];   /* local humans' input (by slot) */

void net_init(void);                        /* startup: environment (recording / replay) */
byte net_replay_active(void);
void net_replay_run(void);                  /* replay mode: run every recorded race, then exit */

/* play_race hooks */
byte net_skip_shop(void);                   /* nonzero: don't run the tuning shop / intermission */
void net_race_sync(const char *track, byte had_shop); /* after the shop: race setup + RNG */
void net_frame_begin(i16 *dt);              /* wait_frame: frame dt + controls of all humans */
void net_frame_end(char *race_over);        /* end of frame: events, hash */
void net_race_end(void);

/* ---- online games (netui.c drives the menus; see notes/protocol.md) ---- */
extern byte g_net_online;                   /* connected to a session */
extern byte g_net_abort;                    /* the match must end (connection lost, desync, left) */
byte net_is_owner(void);
byte net_slot_local(i16 slot);              /* the slot is one of this machine's humans */
void net_poll(void);                        /* plat_poll hook: network I/O (authority + client) */
int  net_start_host(void);                  /* start an in-game host and join it; 0 = ok */
int  net_join(u32 ip, u16 port);            /* join a host; 0 = started (wait for netclient_state) */
void net_leave(void);
int  net_local_players(byte players[4][30]);/* this machine's humans as protocol PLAYERs */
void net_send_match(void);                  /* owner: start the match with the local settings */
void net_match_run(const byte *match, u32 len); /* run a whole match (MATCH received) */
void net_race_ready(void);                  /* race loaded: READY, wait for GO */
void net_shop_begin(void);                  /* before the shop: identical RNG for the AI purchases */
void net_owner_event(byte events);          /* owner pressed F9/F10 during a race */
byte net_intermission(void);                /* after a race: 1 = end the match */
const char *net_status(void);               /* last error / abort reason */
const char *net_master_name(void);         /* SLICKS_MASTER / NET.CFG line 2 / slicks.miffe.org */
int  net_master_resolve(void);              /* 0 = the master server is known */
void net_master_reset(void);                /* its name changed */
int  net_create_server_game(void);          /* a game hosted on the master server; 0 = joining */
int  net_join_listed(u32 game_id, byte kind, u32 *ip, u16 *port);
void net_join_check_relay(void);            /* lobby: relay fallback for in-game hosts */
void net_menu(void);                        /* netui.c: the main menu's NETWORK item */
void net_auto(void);                        /* netui.c: SLICKS_NETAUTO test automation */

/* race.c: hash of the simulation state (logged per frame) */
u32 race_state_hash(void);
u32 net_hash(u32 h, const void *p, u32 n);  /* FNV-1a */

/* main.c: full RNG state */
u32 rng_state_get(void);
void rng_state_set(u32 s);

#endif
