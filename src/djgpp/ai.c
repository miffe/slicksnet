/*
 * ai.c - computer-player brain: waypoint following, recovery spots, pit stops,
 * unsticking and fire decisions (original segment 1413).
 */
#include "slicks.h"

#pragma GCC diagnostic ignored "-Wchar-subscripts"   /* char subscripts: plain char is signed, as in the original */

/* Track tables owned by the track module (track.h) */
#define ROUTE_COUNT        g_4e09                     /* DS:4e09 number of AI waypoints */
#define ROUTE_X1(i)        ((uint)g_4e0b[i])          /* DS:4e0b waypoint trigger rect (compared unsigned) */
#define ROUTE_Y1(i)        ((uint)g_5063[i])          /* DS:5063 */
#define ROUTE_X2(i)        ((uint)g_52bb[i])          /* DS:52bb */
#define ROUTE_Y2(i)        ((uint)g_5513[i])          /* DS:5513 */
#define ROUTE_TX(i)        (g_576b[i])                /* DS:576b waypoint steering target */
#define ROUTE_TY(i)        (g_59c3[i])                /* DS:59c3 */
#define LOS_WAYPOINT(i)    ((signed char)g_2ea4[i])   /* DS:2ea4 waypoint with line of sight ... */
#define LOS_PIT(i)         ((signed char)g_2ec2[i])   /* DS:2ec2 ... to this pit object */
#define PIT_X(i)           (g_2ee0[i])                /* DS:2ee0 pit object x */

#define AI_FAST_SPEED       700L
#define AI_SLOW_SPEED       300L
#define AI_CRUISE_SPEED     7000L

/* ---- globals owned by this module ---------------------------------------------------- */
char g_2ea2;
i16 g_2ef4[10];
byte g_damage_objects;
volatile PlayerControls g_player_controls[4];
long g_player_x[4];
long g_player_y[4];
i16 g_6069;
i16 g_ai_spot_x[AI_MAX_SPOTS];
i16 g_ai_spot_y[AI_MAX_SPOTS];
long g_player_speed[4];
long g_race_clock;
i16 g_ai_last_px[4];
i16 g_ai_last_py[4];
i16 g_ai_stuck_timer[4];
i16 g_ai_waypoint[4];
i16 g_ai_target_x[4];
i16 g_ai_target_y[4];
i16 g_ai_reverse_timer[4];
i16 g_ai_timer2[4];
byte g_ai_state[4];
byte g_ai_630c[4];
byte g_ai_6310[4];
signed char g_ai_pit[4];

static byte s_ai_fire_counter[4];   /* DS:62c4 frames since last fire check */

/* jump timer of the excluded player; exclude_player 4 (missiles/mines pass check_player 5) reads
   past g_player_state[] in the original, i.e. DS:2992 = g_2988[5] */
static i16 excluded_jump_timer(char exclude_player)
{
    if (exclude_player >= 0 && exclude_player < 4)
        return g_player_state[exclude_player].jump_timer;
    return g_2988[5];
}

/* 1413:2c8c - index+1 of another active car on 'layer' within 5 pixels of (x,y), else 0 */
char find_player_near_point(i16 x, i16 y, char exclude_player, char layer)
{
    i16 p, dx, dy;

    for (p = 0; p < 4; p++) {
        /* note: the original tests the jump timer of exclude_player, not of p */
        if (exclude_player != p && g_player_layer[p] == (byte)layer &&
            excluded_jump_timer(exclude_player) == 0 && g_player_type[p] != 0) {
            dx = (i16)(g_player_x[p] / 100) - x;
            dy = (i16)(g_player_y[p] / 100) - y;
            if (dx > -5 && dx < 5 && dy > -5 && dy < 5)
                return (char)(p + 1);
        }
    }
    return 0;
}

/* 1413:4258 - set the AI controls to drive towards waypoint (or the player's target if <0) */
void ai_steer_to_target(char player, i16 waypoint)
{
    i16 tx, ty, dx, dy;
    i16 dir_target, drift, turn, dist;
    volatile PlayerControls *ctl = &g_player_controls[player];

    if (waypoint < 0) {
        tx = g_ai_target_x[player];
        ty = g_ai_target_y[player];
    } else {
        tx = ROUTE_TX(waypoint);
        ty = ROUTE_TY(waypoint);
    }
    dx = tx - g_player_px[player];
    dy = ty - g_player_py[player];
    dir_target = (signed char)direction16_from_vector(dx, dy);
    dist = dx + dy;

    /* drift: angle between the velocity vector and the target direction */
    drift = 0;
    if (g_player_speed[player] > AI_FAST_SPEED) {
        i16 vy = (i16)(g_player_vy[player] / (g_player_speed[player] / 10));
        i16 vx = (i16)(g_player_vx[player] / (g_player_speed[player] / 10));
        drift = (signed char)direction16_from_vector(vx, vy) - dir_target;
    }
    turn = g_player_heading[player] / 0x4b0 + 4 - dir_target;
    if (drift > 8)
        drift -= 16;
    if (drift < -8)
        drift += 16;
    if (turn > 8)
        turn -= 16;
    if (turn < -8)
        turn += 16;

    if (g_player_speed[player] > AI_FAST_SPEED && g_player_speed[player] < AI_SLOW_SPEED &&
        turn - drift > -5 && turn - drift < 5 && drift > -5 && drift < 5 &&
        dist > 5 && dist < 300 && drift != 0)
        turn = drift;   /* (dead code in the original too: speed can't be >700 and <300) */

    if (turn > 0) {
        ctl->left = 1;
        ctl->right = 0;
    }
    if (turn < 0) {
        ctl->left = 0;
        ctl->right = 1;
    }
    if (turn >= -1 && turn <= 1) {
        ctl->brake = 0;
        ctl->accel = 1;
    } else if (turn >= -5 && turn <= 5) {
        ctl->accel = 0;
        ctl->brake = 0;
    } else if (g_player_speed[player] > AI_FAST_SPEED) {
        ctl->accel = 0;
        ctl->brake = 1;
    } else {
        ctl->brake = 0;
        ctl->accel = 0;
    }
    if (drift == 0) {
        ctl->accel = 1;
        ctl->brake = 0;
    }
}

/* 1413:494c - nearest other active car (Manhattan distance in pixels) */
char find_nearest_opponent(char player)
{
    char p, best = 0;
    i16 dist, best_dist = 30000;

    for (p = 0; p < 4; p++) {
        if (p == player || g_player_type[p] == 0)
            continue;
        dist = (i16)long_abs((g_player_x[p] - g_player_x[player]) / 100);
        dist += (i16)long_abs((g_player_y[p] - g_player_y[player]) / 100);
        if (dist < best_dist) {
            best = p;
            best_dist = dist;
        }
    }
    return best;
}

/* 1413:4a5d - every 11th call: 1 = an opponent is in the line of fire of the current weapon,
   2 = current weapon is out of ammo, 0 = don't fire */
char ai_target_in_line_of_fire(char player)
{
    long x, y;
    i16 step_x, step_y, range, step, p;
    signed char weapon;

    if (s_ai_fire_counter[player]++ <= 10)
        return 0;
    s_ai_fire_counter[player] = 0;

    x = g_player_x[player];
    y = g_player_y[player];
    step_x = g_dir_dx[g_player_heading[player] / 0x4b0] * 3;
    step_y = g_dir_dy[g_player_heading[player] / 0x4b0] * 3;
    weapon = g_player_weapon[player];
    if (g_player_upgrades[player][WEAPON_PART(weapon)] < 2)
        return 2;
    /* weapon -1 (no ammo left): the original read DS:00ee, the high byte of
       g_weapon_lifetime[7] (200) = 0 */
    range = weapon >= 0 ? g_weapon_ai_range[weapon] : 0;
    if (range < 0) {
        step_x = -step_x;
        step_y = -step_y;
        range = -range;
    }
    for (step = 0; step < range; step++) {
        x += step_x;
        y += step_y;
        for (p = 0; p < 4; p++) {
            if (player == p || g_player_type[p] == 0)
                continue;
            if ((i16)long_abs((x - g_player_x[p]) >> 7) < 7 &&
                (i16)long_abs((y - g_player_y[p]) >> 7) < 7) {
                if (g_player_type[p] < 0)   /* human target: fire often */
                    return ((uint)g_race_clock & 1) == 0 ? 1 : 0;
                return ((uint)g_race_clock & 0xf) == 0 ? 1 : 0;
            }
        }
    }
    return 0;
}

/* 1413:4eac - per-frame AI update for a computer player (dt = elapsed ticks) */
void ai_update_player(char player, char dt)
{
    i16 i, dist, best, best_dist;
    volatile PlayerControls *ctl;
    PlayerState *ps;

    if (g_ai_pit[player] == 0 && g_rule_weapons != 0)
        g_player_fire[player] = ai_target_in_line_of_fire(player);
    else
        g_player_fire[player] = 0;

    /* stuck detection */
    if (g_player_px[player] != g_ai_last_px[player] || g_player_py[player] != g_ai_last_py[player]) {
        g_ai_last_px[player] = g_player_px[player];
        g_ai_last_py[player] = g_player_py[player];
        g_ai_stuck_timer[player] = 150;
    } else if (g_ai_pit[player] < 2) {
        g_ai_stuck_timer[player] -= dt;
        if (g_ai_stuck_timer[player] < 0) {
            g_ai_state[player] = AI_UNSTICK;
            g_ai_reverse_timer[player] = 40;
            g_ai_stuck_timer[player] = 50;
            if (g_ai_pit[player] != 0)
                g_ai_pit[player] = -1;
        }
    } else {
        g_ai_stuck_timer[player] = 100;
    }

    /* no waypoint progress for too long */
    if (g_ai_state[player] == AI_FOLLOW_WAYPOINTS && g_ai_reverse_timer[player] < 0 &&
        (uint)g_ai_timer[player] < g_2806[player]) {
        g_ai_timer[player] = 32000;
        if (g_ai_6310[player] == 0) {
            g_ai_state[player] = AI_UNSTICK;
            g_ai_reverse_timer[player] = 350;
        } else {
            g_ai_state[player] = AI_GO_TO_TARGET;
            g_ai_reverse_timer[player] = 250;
        }
    }
    if (g_ai_state[player] == AI_GO_TO_TARGET && g_ai_reverse_timer[player] < 0 &&
        (uint)g_ai_timer[player] < g_2806[player]) {
        g_ai_state[player] = AI_UNSTICK;
        g_ai_reverse_timer[player] = 400;
    }

    if (g_ai_state[player] == AI_FOLLOW_WAYPOINTS) {
        i16 wp;
        ai_steer_to_target(player, g_ai_waypoint[player]);
        wp = g_ai_waypoint[player];
        if ((uint)g_player_px[player] >= ROUTE_X1(wp) && (uint)g_player_px[player] <= ROUTE_X2(wp) &&
            (uint)g_player_py[player] >= ROUTE_Y1(wp) && (uint)g_player_py[player] <= ROUTE_Y2(wp)) {
            /* waypoint reached */
            g_ai_reverse_timer[player] = 400;
            g_ai_6310[player] = 1;
            if (g_ai_pit[player] > 0) {
                g_ai_pit[player] = 0;
                g_2806[player] = 350;
            }
            if (g_ai_pit[player] < 0) {
                g_2806[player] = 50;
                if (g_2ea2 == 0) {
                    if (g_damage_objects) {
                        g_ai_pit[player] = 1;
                        g_ai_state[player] = AI_GO_TO_TARGET;
                        g_ai_target_x[player] = PIT_X(0);
                        g_ai_target_y[player] = g_2ef4[0];
                    }
                } else {
                    for (i = 0; i < g_2ea2; i++) {
                        if (g_ai_waypoint[player] == LOS_WAYPOINT(i)) {
                            g_ai_pit[player] = 1;
                            g_ai_state[player] = AI_GO_TO_TARGET;
                            g_ai_target_x[player] = PIT_X(LOS_PIT(i));
                            g_ai_target_y[player] = g_2ef4[LOS_PIT(i)];
                            break;
                        }
                    }
                }
            }
            g_ai_waypoint[player]++;
            if (g_ai_waypoint[player] >= ROUTE_COUNT)
                g_ai_waypoint[player] = 0;
            if (g_player_speed[player] < AI_CRUISE_SPEED)
                g_ai_reverse_timer[player] -= dt;
            else
                g_ai_reverse_timer[player] = 0;
        }
    }

    /* lost: head for the nearest recovery spot */
    if (g_ai_state[player] == AI_GO_TO_TARGET && g_ai_target_x[player] < 0) {
        if (g_6069 > 0) {
            best = 0;
            best_dist = 30000;
            for (i = 1; i < g_6069; i++) {
                dist = (i16)apply_sign((long)g_ai_spot_x[i] - g_player_x[player] / 100 - 4);
                dist += (i16)apply_sign((long)g_ai_spot_y[i] - g_player_y[player] / 100 - 4);
                if (dist < best_dist) {
                    best_dist = dist;
                    best = i;
                }
            }
            g_ai_target_x[player] = g_ai_spot_x[best];
            g_ai_target_y[player] = g_ai_spot_y[best];
        } else {
            g_ai_reverse_timer[player] = 400;
            g_ai_state[player] = AI_UNSTICK;
        }
    }

    if (g_ai_state[player] == AI_GO_TO_TARGET) {
        ai_steer_to_target(player, -1);
        if (g_ai_pit[player] > 0) {
            /* driving into the pit */
            dist = (i16)long_abs((long)(uint)(g_player_px[player] - g_ai_target_x[player]));
            dist += (i16)long_abs((long)(uint)(g_player_py[player] - g_ai_target_y[player]));
            if (dist < 10)
                g_ai_pit[player] = 2;
            if (dist < 80) {
                ctl = &g_player_controls[player];
                if (g_player_speed[player] > AI_FAST_SPEED ||
                    (dist < 20 && g_player_speed[player] > 200) ||
                    (dist < 9 && g_player_speed[player] > 80))
                    ctl->accel = 0;
                else
                    ctl->accel = 1;
                ctl->brake = 0;
            }
            ps = &g_player_state[player];
            if (ps->damage[0] < 10 &&
                (g_rule_fuel == 0 || ps->fuel * 10 >= ps->fuel_capacity * 9)) {
                /* repaired and refuelled */
                g_ai_reverse_timer[player] = 400;
                g_ai_state[player] = AI_FOLLOW_WAYPOINTS;
                g_ai_6310[player] = 0;
                g_ai_target_x[player] = -1;
                g_ai_pit[player] = 0;
            }
        } else {
            if ((uint)g_player_px[player] >= (uint)(g_ai_target_x[player] - 4) &&
                (uint)g_player_px[player] <= (uint)(g_ai_target_x[player] + 4) &&
                (uint)g_player_py[player] >= (uint)(g_ai_target_y[player] - 4) &&
                (uint)g_player_py[player] <= (uint)(g_ai_target_y[player] + 4)) {
                g_ai_reverse_timer[player] = 400;
                g_ai_state[player] = AI_FOLLOW_WAYPOINTS;
                g_ai_6310[player] = 0;
                g_ai_target_x[player] = -1;
            }
            if (g_player_speed[player] < AI_CRUISE_SPEED)
                g_ai_reverse_timer[player] -= dt;
            else
                g_ai_reverse_timer[player] = 0;
        }
    }

    if (g_ai_state[player] == AI_UNSTICK) {
        ctl = &g_player_controls[player];
        ctl->left = 0;
        ctl->right = 0;
        if ((signed char)g_ai_630c[player] <= 0)
            ctl->left = 1;
        else
            ctl->right = 1;
        if (g_ai_timer2[player] <= 0) {
            g_ai_630c[player] = (byte)rnd(2);
            g_ai_timer2[player] = 50;
        }
        g_ai_timer2[player] -= dt;
        ctl->accel = 1;
        ctl->brake = 0;
        g_ai_reverse_timer[player] -= dt;
        if (g_ai_reverse_timer[player] < 0) {
            g_ai_reverse_timer[player] = 300;
            g_ai_state[player] = AI_FOLLOW_WAYPOINTS;
            g_ai_timer2[player] = 0;
        }
    }

    /* decide whether a pit stop is needed */
    if (g_ai_pit[player] != 0)
        return;
    ps = &g_player_state[player];
    if (ps->damage[0] <= 500) {
        if (g_rule_fuel == 0)
            return;
        if (ps->fuel >= ps->fuel_capacity / 4)
            return;
        if (g_player_laps[player] >= g_race_laps - 1)
            return;
    }
    g_ai_pit[player] = -1;
}
