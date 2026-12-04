/* ai.h - computer-player steering and targeting (original segment 1413). */
#ifndef AI_H
#define AI_H

#define AI_MAX_SPOTS 100

/* AI state machine values (g_ai_state) */
#define AI_FOLLOW_WAYPOINTS 0
#define AI_GO_TO_TARGET     1
#define AI_UNSTICK          2

/* globals owned by ai.c (DS offset in original) */
extern char g_2ea2; /* DS:2ea2 number of line-of-sight (waypoint -> pit object) pairs in g_2ea4/g_2ec2 (precompute_line_of_sight) */
extern i16 g_2ef4[10]; /* DS:2ef4 pit/repair object y (x is track's g_2ee0), filled by load_track */
extern byte g_damage_objects; /* DS:2f08 0 if track has no damage/fuel objects usable */
extern volatile PlayerControls g_player_controls[4]; /* DS:4d27 written by keyboard_to_controls inside the INT 9 handler */
extern long g_player_x[4]; /* DS:4d6f x*100 */
extern long g_player_y[4]; /* DS:4d7f y*100 */
extern i16 g_6069; /* DS:6069 number of AI recovery spots + 1 (entry 0 unused), filled by load_track */
extern i16 g_ai_spot_x[AI_MAX_SPOTS]; /* DS:606b recovery spot x (index 1..g_6069-1); replaces g_606d/g_606f */
extern i16 g_ai_spot_y[AI_MAX_SPOTS]; /* DS:6133 recovery spot y; replaces g_6135 */
extern long g_player_speed[4]; /* DS:6231 */
extern long g_race_clock; /* DS:6241 */
extern i16 g_ai_last_px[4]; /* DS:62c8 stuck detection */
extern i16 g_ai_last_py[4]; /* DS:62d0 */
extern i16 g_ai_stuck_timer[4]; /* DS:62d8 */
extern i16 g_ai_waypoint[4]; /* DS:62e0 */
extern i16 g_ai_target_x[4]; /* DS:62e8 (-1 = choose nearest recovery spot) */
extern i16 g_ai_target_y[4]; /* DS:62f0 */
extern i16 g_ai_reverse_timer[4]; /* DS:62f8 */
extern i16 g_ai_timer2[4]; /* DS:6300 */
extern byte g_ai_state[4]; /* DS:6308 0 follow waypoints, 1 go to target, 2 reverse/unstick */
extern byte g_ai_630c[4]; /* DS:630c unstick steering direction (random 0/1) */
extern byte g_ai_6310[4]; /* DS:6310 1 = waypoint reached recently (go to recovery spot instead of unstick) */
extern signed char g_ai_pit[4]; /* DS:6314 0 none, -1 wants pit, 1 driving to pit, 2 in pit */

/* functions (original address) */
char find_player_near_point(i16 x, i16 y, char exclude_player, char layer); /* 1413:2c8c */
void ai_steer_to_target(char player, i16 waypoint); /* 1413:4258 */
char find_nearest_opponent(char player); /* 1413:494c */
char ai_target_in_line_of_fire(char player); /* 1413:4a5d */
void ai_update_player(char player, char dt); /* 1413:4eac */

#endif
