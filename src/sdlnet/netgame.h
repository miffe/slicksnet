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
void net_race_sync(const char *track);      /* after the shop: synchronise the race setup + RNG */
void net_frame_begin(i16 *dt);              /* wait_frame: frame dt + controls of all humans */
void net_frame_end(char *race_over);        /* end of frame: events, hash */
void net_race_end(void);

/* race.c: hash of the simulation state (logged per frame) */
u32 race_state_hash(void);
u32 net_hash(u32 h, const void *p, u32 n);  /* FNV-1a */

/* main.c: full RNG state */
u32 rng_state_get(void);
void rng_state_set(u32 s);

#endif
