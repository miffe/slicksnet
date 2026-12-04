/* race.h - one race: setup, in-race game loop, intermission (original segment 1413). */
#ifndef RACE_H
#define RACE_H

#define MAX_SPECIAL_BLOCKS  100
#define HEADING_STEP        0x4b0   /* heading / HEADING_STEP = direction 0..15 */
#define HEADING_FULL        0x4b00

/* sample table access (loadgfx's g_44e6[]); the old race globals g_44e7/g_44ed/g_44ee/g_44ef/
   g_44ff were elements of it: SAMPLE(1), SAMPLE(7), SAMPLE(8), SAMPLE(9), SAMPLE(25) */
#define SAMPLE(i)           (g_44e6[i])

/* globals owned by race.c (DS offset in original) */
extern byte g_fastest_lap_points; /* DS:03bd championship points for the fastest lap (1) */
extern uchar g_03be; /* DS:03be demo mode: 0 normal, 1 (init_default_settings) any key exits, 0xff attract demo */
extern i16 g_playlist_pos; /* DS:05c8 */
extern uchar g_0660; /* DS:0660 jump sound pending */
extern uchar g_0661; /* DS:0661 wall hit at speed (cleared when the crash sound is played) */
extern const signed char g_dir_table[34]; /* DS:0662 g_dir_dx[16] + DS:0672 g_dir_dy[16] (+2 following bytes) */
#define g_dir_dx (g_dir_table)      /* DS:0662 direction vector x*100 per heading/0x4b0 */
#define g_dir_dy (g_dir_table + 16) /* DS:0672 direction vector y*100 */
extern uint g_2806[4]; /* DS:2806 AI: g_ai_timer threshold (350 normal, 50 while heading for the pit) */
extern char g_player_weapon[4]; /* DS:280e current weapon slot (-1 none) */
extern char g_player_fire[4]; /* DS:2812 fire request: 0 none, 1 fire, 2 next weapon */
extern byte *g_281e; /* DS:281e muzzle flash image (was g_281e+g_2820), loaded by load_game_graphics */
extern byte *g_2836; /* DS:2836 'weapons' start banner image (was g_2836+g_2838) */
extern i16 g_rule_place_money; /* DS:2890 */
extern i16 g_2986; /* DS:2986 number of special (pushable/animated) blocks */
extern i16 g_2988[MAX_SPECIAL_BLOCKS]; /* DS:2988 special block x*16 */
extern i16 g_2a50[MAX_SPECIAL_BLOCKS]; /* DS:2a50 special block y*16 */
extern char g_2ca8[MAX_SPECIAL_BLOCKS]; /* DS:2ca8 special block type 0..4 */
extern char g_player_type[4]; /* DS:4427 -1 human, 1 computer, 0 none */
extern char g_finish_pos[4]; /* DS:442f finishing position (-1/0 while racing) */
extern i16 g_player_laps[4]; /* DS:445f completed laps */
extern long g_best_lap[4]; /* DS:4467 best lap time (init 30000) */
extern char g_num_players; /* DS:4477 */
extern i16 g_race_laps; /* DS:4478 (set to 0 when the first car finishes) */
extern i16 g_player_handling[4]; /* DS:44d6 surface-dependent from car stats */
extern i16 g_player_max_power[4]; /* DS:44de engine power cap /100 */
extern char g_player_sound_channel[4]; /* DS:450c engine sound channel */
extern i16 g_4510; /* DS:4510 start light state 0..5 (gates below it are solid) */
extern byte g_player_4514[4]; /* DS:4514 on surface 18 (spin plate) already */
extern char g_player_451c[4]; /* DS:451c spin direction on surface 18 */
extern byte g_player_464e[4]; /* DS:464e car can collide with walls (set when not inside a wall) */
extern byte g_player_colliding[4]; /* DS:4652 car-car collision in progress */
extern byte g_player_hit_car[4]; /* DS:4d4f hit something this frame */
extern byte g_player_4d53[4]; /* DS:4d53 hit something last frame */
extern byte g_player_accelerating[4]; /* DS:4d57 */
extern byte g_player_surface_eff[4]; /* DS:4d5b surface used for physics (0 while airborne) */
extern byte g_player_surface[4]; /* DS:4d5f */
extern byte g_player_surface_hi[4]; /* DS:4d63 */
extern byte g_player_surface_lo[4]; /* DS:4d67 */
extern i16 g_player_px[4]; /* DS:4d99 pixel x */
extern i16 g_player_py[4]; /* DS:4da1 pixel y */
extern i16 g_ai_timer[4]; /* DS:4da9 init 60000 */
extern i16 g_5d47; /* DS:5d47 number of lap checkpoints */
extern i16 g_player_heading[4]; /* DS:61ff angle, /0x4b0 = 16 directions */
extern long g_player_vx[4]; /* DS:6211 */
extern long g_player_vy[4]; /* DS:6221 */
extern i16 g_car_perf[4][7]; /* DS:6388 computed by calc_player_car_stats */

/* functions (original address) */
void reset_players_race_state(void); /* 1413:23c5 */
void race_main_loop(void); /* 1413:5502 */
void change_cars_dialog(i16 x, i16 y, char force); /* 1413:9c0c (not in the Ghidra function list) */
char intermission_menu(i16 best_time); /* 1413:969d */
i16 play_race(char * track_name, i16 track_index); /* 1413:9f82 */

/* 1413:476b (not in the Ghidra function list): dirt/dust particles behind a car */
void spawn_dirt_particles(i16 x, i16 y, char color, char player, char long_life);

#endif
