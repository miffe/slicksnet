/*
 * weapons.c - weapon tables, car damage, explosions and wall-hit response
 * (original segment 1413).
 */
#include "slicks.h"

#pragma GCC diagnostic ignored "-Wchar-subscripts"   /* char subscripts: plain char is signed, as in the original */


#define DAMAGE_MAX          999     /* cap of PlayerState.damage[] */
#define BLAST_RADIUS        50      /* explosion_blast: Manhattan distance in pixels */
#define WALL_BOUNCE_NUM     10      /* velocity * 10/16 after a wall hit */
#define WALL_BOUNCE_DEN     16
#define WALL_HIT_SOUND_SPEED 300L   /* speed above which a wall hit sets g_0661 */

/* ---- weapon property tables (read-only data from the original data segment) ---------- */
/*                                          MG   SHOT RIFLE MINE BACK MISS FLAME BOMB */
const i16         g_weapon_reload[NUM_WEAPONS]      = { 10,  70,  90, 175,  40, 190,   5, 180 };
const signed char g_weapon_sprite_off[NUM_WEAPONS]        = {  0,   0,   0,   1,   0,   2,   2,   2 };
const i16         g_weapon_damage[NUM_WEAPONS] = { 25,  15,  17, 211,  30, 100,  12, 120 };
const signed char g_weapon_push[NUM_WEAPONS]      = { 15,  17,  20,  30,  16,  25,   5,  45 };
const signed char g_weapon_shots[NUM_WEAPONS]       = {  1,   3,   1,   1,   1,   1,   1,   1 };
const signed char g_weapon_spread[NUM_WEAPONS]      = {  4,  10,   1,   0,   8,   0,   3,   0 };
const i16         g_weapon_lifetime[NUM_WEAPONS]    = { 50,  43,  85,  90,  45, 900,  40, 200 };
const signed char g_weapon_ai_range[NUM_WEAPONS]    = { 10,  10,  15,  -5, -10,   8,   7, -10 };
const signed char g_weapon_speed[NUM_WEAPONS]       = { 25,  15,  45,   0, -20,  12,   7,   0 };
const signed char g_weapon_hit_mode[NUM_WEAPONS]    = {  0,   0,   0,   1,   0,   1,   2,   1 };
const signed char g_weapon_muzzle[NUM_WEAPONS]      = {  1,   1,   1,   0,  -1,   0,   0,   0 };
const signed char g_weapon_sample[NUM_WEAPONS]      = { 10,  11,  12,  13,  14,  15,  15,  13 };
const signed char g_weapon_hit_sample[NUM_WEAPONS]         = { 16,  16,  16,  16,  16,  16,  16,  16 };

/* 1413:27d6 - absolute value of a long (the original took the long as two words) */
long apply_sign(long value)
{
    if (value < 0)
        value = -value;
    return value;
}

/* scale a velocity component after bouncing off a wall */
static long bounce(long v)
{
    return v * WALL_BOUNCE_NUM / WALL_BOUNCE_DEN;
}

/* 1413:2899 - car hit a wall at cell (cell_x,cell_y): reflect/damp velocity depending on which
   neighbour cells are solid, record the impact and snap the car to the cell centre */
void player_wall_hit_snap(i16 cell_x, i16 cell_y, char player)
{
    char left, up, right, down;
    long old_vx;
    long *vx, *vy;
    PlayerState *ps;

    if (player < 0)
        return;
    if (!g_0661 && g_player_speed[player] > WALL_HIT_SOUND_SPEED)
        g_0661 = 1;

    left  = (char)is_track_solid(cell_x - 1, cell_y, player, 0);
    up    = (char)is_track_solid(cell_x, cell_y - 1, player, 0);
    right = (char)is_track_solid(cell_x + 1, cell_y, player, 0);
    down  = (char)is_track_solid(cell_x, cell_y + 1, player, 0);

    vx = &g_player_vx[player];
    vy = &g_player_vy[player];
    ps = &g_player_state[player];

    if (left && right) {                            /* walls left and right */
        *vx = bounce(*vx);
        *vy = bounce(-*vy);
        ps->impact = g_player_speed[player] / 3;
    } else if (up && down) {                        /* walls above and below */
        *vx = bounce(-*vx);
        *vy = bounce(*vy);
        ps->impact = g_player_speed[player] / 3;
    } else if ((left && up) || (right && down)) {   /* diagonal corner: swap and negate */
        old_vx = *vx;
        *vx = bounce(-*vy);
        *vy = bounce(-old_vx);
        ps->impact = g_player_speed[player] / 3;
    } else if ((up && right) || (left && down)) {   /* other diagonal corner: swap */
        old_vx = *vx;
        *vx = bounce(*vy);
        *vy = bounce(old_vx);
        ps->impact = g_player_speed[player] / 3;
    } else if (up || down) {                        /* horizontal wall */
        *vx = bounce(*vx);
        *vy = bounce(-*vy);
        ps->impact = apply_sign(*vy) / 2;
    } else if (left || right) {                     /* vertical wall */
        *vx = bounce(-*vx);
        *vy = bounce(*vy);
        ps->impact = apply_sign(*vx) / 2;
    } else {                                        /* isolated pixel: reverse */
        *vx = bounce(-*vx);
        *vy = bounce(-*vy);
        ps->impact = g_player_speed[player] / 3;
    }

    /* 16-bit int arithmetic, then widened */
    g_player_x[player] = (long)(i16)(cell_x * 100 + 50);
    g_player_y[player] = (long)(i16)(cell_y * 100 + 50);
}

/* 1413:4a0a - next weapon slot after 'current' (wrapping) that still has ammo, or -1 */
char next_weapon_with_ammo(char player, char current)
{
    char w;

    if (current > NUM_WEAPONS - 1)
        current = 0;
    for (w = current + 1; w < NUM_WEAPONS; w++)
        if (g_player_upgrades[player][WEAPON_PART(w)] > 1)
            return w;
    for (w = 0; w <= current; w++)
        if (g_player_upgrades[player][WEAPON_PART(w)] > 1)
            return w;
    return -1;
}

/* 1413:4bf6 - add damage (scaled by damage rule, armour and car stat) to all 4 damage values */
void damage_player(char player, long amount)
{
    long dmg;
    PlayerState *ps;
    int i;

    if (amount <= 0 || g_rule_damage == 0 || !g_damage_objects)
        return;

    dmg = amount * (long)g_rule_damage / (long)g_car_armour[player];
    dmg = dmg * (long)g_car_perf[player][5] / 100L / 2L;

    ps = &g_player_state[player];
    if (ps->spin_dir == 0)
        ps->spin_dir = (char)(rnd(2) * 2 - 1);
    for (i = 0; i < 4; i++) {
        ps->damage[i] += (i16)dmg;
        if (ps->damage[i] > DAMAGE_MAX)
            ps->damage[i] = DAMAGE_MAX;
    }
}

/* 1413:4ce4 - spawn 'count' explosion sprites at (x,y): one big centred, the rest smoke puffs */
void spawn_explosion_sprites(i16 x, i16 y, char count)
{
    char i;
    char lifetime;
    char vx, vy;
    i16 id;
    Sprite *spr;

    for (i = 0; i < count; i++) {
        if (i == 0) {
            id = sprite_create_anim((void **)g_sprites_2866, 4);
            lifetime = 30;
            vx = vy = 0;
        } else {
            id = sprite_create_anim((void **)g_sprites_285a, 3);
            lifetime = 45;
            vx = (char)(rnd(30) - 15);
            vy = (char)(rnd(30) - 15);
        }
        if (id != 0) {
            sprite_set(id, x, y, vx, vy, 0, 0, 0, 0, 0, 0, 1, 3);
            spr = &g_sprites[id];
            spr->lifetime = lifetime;
            spr->anim_delay = 7;
        }
    }
}

/* 1413:4d9d - explosion at (x,y): push and damage every car within BLAST_RADIUS */
void explosion_blast(i16 x, i16 y, long force, i16 damage)
{
    char p;
    i16 dx, dy, dist;

    for (p = 0; p < 4; p++) {
        if (g_player_type[p] == 0)
            continue;
        dx = (i16)(g_player_x[p] / 100) - x;
        dy = (i16)(g_player_y[p] / 100) - y;
        dist = (i16)long_abs((long)dx) + (i16)long_abs((long)dy);
        if (dist > BLAST_RADIUS)
            continue;
        if (dist < 1)
            dist = 1;
        g_player_vx[p] += force * dx / dist;
        g_player_vy[p] += force * dy / dist;
        damage_player(p, (long)(damage / dist));
    }
}
