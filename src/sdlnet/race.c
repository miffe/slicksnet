/*
 * race.c - one race: setup and start lights (play_race), the in-race game loop
 * (race_main_loop: physics, input, weapons, collisions, laps, sound, rendering, keys)
 * and the between-races screen (intermission_menu). Original segment 1413.
 *
 * race_main_loop was one 16 KB function; it is split here into static helpers per phase.
 * Its stack locals live in file-static variables (prefix s_) that are (re)initialised at
 * the start of race_main_loop exactly as the original initialised them.
 */
#include "slicks.h"

#pragma GCC diagnostic ignored "-Wchar-subscripts"   /* char subscripts: plain char is signed, as in the original */

#define NUM_PROJECTILES     30      /* per player */
#define MAX_DT              45      /* max timer ticks simulated per frame */
#define SURF_FINISH_LINE    0x11
#define SURF_SPIN_PLATE     0x12
#define SURF_BRIDGE_EXIT    0x13
#define SURF_PIT            30

/* ---- globals owned by this module ---------------------------------------------------- */
byte g_fastest_lap_points = 1;
uchar g_03be;
i16 g_playlist_pos;
uchar g_0660;
uchar g_0661;
/* DS:0662 g_dir_dx[16] immediately followed by DS:0672 g_dir_dy[16], kept as one table so that
   direction 16 (heading == 0x4b00, possible after the spin plate) reads the same bytes as in the
   original: g_dir_dx[16] = g_dir_dy[0]; g_dir_dy[16] = DS:0682 (g_joy_poll_timer, assumed 0) */
const signed char g_dir_table[34] = {
    100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38, 0, 38, 71, 92,
    0, 38, 71, 92, 100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38,
    0, 0 };
uint g_2806[4];
char g_player_weapon[4];
char g_player_fire[4];
byte *g_281e;
byte *g_2836;
i16 g_rule_place_money;
i16 g_2986;
i16 g_2988[MAX_SPECIAL_BLOCKS];
i16 g_2a50[MAX_SPECIAL_BLOCKS];
char g_2ca8[MAX_SPECIAL_BLOCKS];
char g_player_type[4];
char g_finish_pos[4];
i16 g_player_laps[4];
i32 g_best_lap[4];
char g_num_players;
i16 g_race_laps;
i16 g_player_handling[4];
i16 g_player_max_power[4];
char g_player_sound_channel[4];
i16 g_4510;
byte g_player_4514[4];
char g_player_451c[4];
byte g_player_464e[4];
byte g_player_colliding[4];
byte g_player_hit_car[4];
byte g_player_4d53[4];
byte g_player_accelerating[4];
byte g_player_surface_eff[4];
byte g_player_surface[4];
byte g_player_surface_hi[4];
byte g_player_surface_lo[4];
i16 g_player_px[4];
i16 g_player_py[4];
i16 g_ai_timer[4];
i16 g_5d47;
i16 g_player_heading[4];
i32 g_player_vx[4];
i32 g_player_vy[4];
i16 g_car_perf[4][7];

/* private DS data */
static char s_block_sprite[MAX_SPECIAL_BLOCKS];     /* DS:2d70 sprite id of each special block */
static i16 s_last_free_px[4];                       /* DS:4db1 last position outside walls */
static byte s_last_free_py[4];                      /* DS:61fb */
/* per car type (DS:0562, 056c, 0576): engine sample index, engine pitch base and pitch factor */
static const signed char g_car_engine_sample[10] = { 17, 17, 21, 22, 19, 18, 20, 18, 23, 24 };
static const signed char g_car_sound_base[10] = { 22, 30, 15, 15, 20, 20, 33, 20, 20, 40 };
static const signed char g_car_sound_mul[10] = { 7, 9, 2, 3, 4, 4, 5, 3, 10, 7 };
static const signed char s_finish_points[5] = { 0, 3, 2, 1, 0 };  /* DS:03b8 by finishing position */
/* special block tables (DS:0146, 014b, 0150), x/y offset is loadgfx's g_special_block_offset */
static const signed char s_block_layer[5] = { 6, 1, 6, 4, 6 };
static const signed char s_block_dir[5] = { 0, 1, -1, 1, 0 };    /* >0 pushable, <0 reset at final lap */
static const signed char s_block_frame_of[9] = { 0, 0, 0, 2, 2, 2, 4, 4, 4 };
/* DS:0141..0158 as bytes (the block tables), used for the stale-index read in check_laps */
static const signed char s_ds_0141[24] = {
    0, -2, 0, -2, 0, 6, 1, 6, 4, 6, 0, 1, -1, 1, 0, 0, 0, 0, 2, 2, 2, 4, 4, 4 };

/* ---- race_main_loop state (stack locals of the original) ----------------------------- */
typedef struct Projectile {
    i16 sprite;         /* sprite id, <=0 = free slot */
    i16 x, y;           /* position * 16 */
    i16 vx, vy;         /* missile: vx = angle 0..111, vy = target player */
    i16 life;
    char weapon;
    byte layer;
} Projectile;

static Projectile s_proj[4][NUM_PROJECTILES];
static i16 s_dt;                    /* timer ticks this frame */
static byte s_col_spark, s_col_dust, s_col_smoke, s_col_bullet, s_col_water;
static i16 s_hud_timer[4];          /* frames until HUD bars are redrawn */
static i16 s_shadow_sprite[4];      /* airborne shadow sprite per car */
static i16 s_fire_cooldown[4];
static char s_fire_held[4];
static i16 s_smoke_count[4];        /* never initialised in the original */
static i32 s_total_ticks, s_frames;
static char s_first_finish, s_ctrl_down, s_race_over;
static i16 s_skill[4];
static char s_collided_with[4];     /* never initialised in the original */
static u32 s_last_ticks;
static i32 s_end_time;
static char s_coasting[4];
static i16 s_light_timer, s_light_dir, s_pit_tick, s_flicker;
static i16 s_tmp;                   /* the original's reused local [bp-0x3c], see check_laps */
static i16 s_step;                  /* the original's loop counter [bp-0x3a] (see move_car) */


/* byte of the original data segment at DS:0141+off (stale-index read, see check_laps) */
static signed char ds_byte_0141(i16 off)
{
    if (off >= 0 && off < 24)
        return s_ds_0141[off];
    if (off >= 24 && off < 24 + 600)
        return (signed char)((byte *)g_profile_colors)[off - 24];   /* DS:0159 follows */
    return 0;
}

/* v * (unsigned)coef >> 15 (the original's damping with a per-car coefficient) */
static i32 damp(i32 v, i16 coef)
{
    return (v * (i32)(uint)coef) >> 15;
}

/* 1413:23c5 - clear the per-player race state */
void reset_players_race_state(void)
{
    i16 p;
    char i;
    PlayerState *ps;

    for (p = 0; p < 4; p++) {
        ps = &g_player_state[p];
        for (i = 0; i < 4; i++)
            ps->damage[i] = 0;
        ps->impact = 0;
        ps->spin_dir = 0;
        ps->flags = 0;
        ps->unk_26 = 0;
        ps->engine_power = 0;
        ps->jump_timer = 0;
        ps->last_lap_time = 0;
        ps->checkpoint = 0;
        g_finish_pos[p] = -1;
        if (g_player_type[p] == 0)
            g_finish_pos[p] = 0;
        g_2806[p] = 350;
        g_player_px[p] = 0;
        g_player_py[p] = 0;
        g_player_vx[p] = 0;
        g_player_vy[p] = 0;
        g_ai_timer[p] = (i16)60000u;
        g_player_laps[p] = 0;
        g_player_4d53[p] = 0;
        g_player_hit_car[p] = 0;
        g_best_lap[p] = 30000;
        g_player_451c[p] = 0;
        g_player_handling[p] = 1000;
        g_player_colliding[p] = 0;
        g_player_accelerating[p] = 0;
        g_player_max_power[p] = 100;
        g_player_464e[p] = 0;
        ps->unk_34 = -1;
        ps->unk_35 = 0;
    }
    g_4510 = 5;
}

/* 1413:476b - dust/dirt particles thrown up by a car at (x,y) */
void spawn_dirt_particles(i16 x, i16 y, char color, char player, char long_life)
{
    i16 spread, dx, dy, id;
    byte surf;
    i16 vx, vy, life;
    Sprite *spr;

    if (g_player_speed[player] <= 200)
        return;
    spread = (i16)(g_player_speed[player] / 120);
    dx = x + rnd(spread) - spread / 2;
    dy = y + rnd(spread) - spread / 2;
    if (dx < 0 || dx >= 320 || dy < 0 || dy >= 200)
        return;
    surf = track_map_get(dx, dy, g_player_layer[player]);
    if (!(surf == 2 || surf == 15 || ((signed char)surf >= 0x16 && (signed char)surf <= 0x1a))) {
        id = sprite_create_pixel(color);
        if (id > 0) {
            sprite_set(id, dx, dy, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
            spr = &g_sprites[id];
            spr->depth = (byte)(g_player_layer[player] * 15);
            if (long_life == 0) {
                spr->active = 5;
                spr->lifetime = 3;
            } else {
                g_sprites[id].lifetime = rnd(20) + 30;
            }
            g_sprites[id].layer = 0;
        }
    }
    if (g_player_speed[player] > 250) {
        id = sprite_create_pixel(color);
        life = rnd(10) + 15;
        vy = rnd(23) - 11;
        vx = rnd(23) - 11;
        sprite_set(id, x, y, vx, vy, 0, 0, 0, 0, life, (char)(g_player_layer[player] * 15), 1, 3);
        g_sprites[id].layer = 5;
    }
}

/* ======================================================================================
 * race_main_loop phases
 * ====================================================================================== */

/* set up cars, weapons and AI state before the first frame */
static void race_init(void)
{
    i16 p, i;

    s_dt = 0;
    s_hud_timer[0] = 0; s_hud_timer[1] = 15; s_hud_timer[2] = 30; s_hud_timer[3] = 45;
    s_col_spark  = palette_find_nearest(55, 55, 10, g_cur_palette);
    s_col_dust   = palette_find_nearest(45, 45, 45, g_cur_palette);
    s_col_smoke  = palette_find_nearest(30, 30, 30, g_cur_palette);
    s_col_bullet = palette_find_nearest(64, 64, 50, g_cur_palette);
    s_col_water  = palette_find_nearest(48, 48, 60, g_cur_palette);
    for (p = 0; p < 4; p++)
        s_shadow_sprite[p] = -1;
    s_total_ticks = 0;
    s_frames = 0;
    s_first_finish = 0;
    s_ctrl_down = 0;
    s_race_over = 0;
    s_last_ticks = 0;
    s_end_time = 0;
    s_light_timer = 120;
    s_light_dir = 1;
    s_pit_tick = 0;
    s_flicker = 0;
    timer_set_rate(g_0580 * 5);

    for (p = 0; p < 4; p++) {
        if (g_player_type[p] != 0) {
            s_shadow_sprite[p] = sprite_create(g_car_sprites[p][16]);
            sprite_set(s_shadow_sprite[p], -40, 0, 0, 0, 0, 0, 0, 0, 1, 0, 3, 3);
            g_sprites[s_shadow_sprite[p]].layer = 1;
            s_skill[p] = g_profile_level[g_slot_profile[p]];
            if (g_player_type[p] > 0)
                s_skill[p] = s_skill[p] * 7 / 5;
        }
        for (i = 0; i < NUM_PROJECTILES; i++)
            s_proj[p][i].sprite = 0;
        s_fire_cooldown[p] = 0;
        g_player_fire[p] = 0;
        g_player_weapon[p] = next_weapon_with_ammo((char)p, -1);
        if (g_player_type[p] > 0)
            g_player_weapon[p] = next_weapon_with_ammo((char)p, (char)rnd(6));
        g_ai_pit[p] = 0;
        g_player_state[p].lap_start_time = 0;
        g_ai_reverse_timer[p] = 400;
        g_ai_timer2[p] = 0;
        g_ai_6310[p] = 1;
        g_ai_target_x[p] = -1;
        g_ai_waypoint[p] = 0;
        g_ai_state[p] = AI_FOLLOW_WAYPOINTS;
        g_ai_stuck_timer[p] = 700;
        calc_player_car_stats((char)p);
        init_player_offsets((char)p);
    }
    g_race_clock = 0;
    g_timer_ticks = 0;
    if (g_net_lockstep) {
        /* sdlnet: state the original carried over from the previous race (or never initialised)
         * must be identical on every machine of a lockstep race */
        memset(s_fire_held, 0, sizeof s_fire_held);
        memset(s_smoke_count, 0, sizeof s_smoke_count);
        memset(s_collided_with, 0, sizeof s_collided_with);
        memset(s_coasting, 0, sizeof s_coasting);
        s_tmp = 0;
        s_step = 0;
    }
}

/* sdlnet: hash of the simulation state, compared between machines / platforms (netgame.c) */
u32 race_state_hash(void)
{
    u32 h = 2166136261u, r = rng_state_get();
    i16 p;

    h = net_hash(h, &r, sizeof r);
    h = net_hash(h, &g_race_clock, sizeof g_race_clock);
    h = net_hash(h, g_player_state, sizeof g_player_state);
    h = net_hash(h, g_player_x, sizeof g_player_x);
    h = net_hash(h, g_player_y, sizeof g_player_y);
    h = net_hash(h, g_player_vx, sizeof g_player_vx);
    h = net_hash(h, g_player_vy, sizeof g_player_vy);
    h = net_hash(h, g_player_speed, sizeof g_player_speed);
    h = net_hash(h, g_player_heading, sizeof g_player_heading);
    h = net_hash(h, g_player_laps, sizeof g_player_laps);
    h = net_hash(h, g_finish_pos, sizeof g_finish_pos);
    h = net_hash(h, g_best_lap, sizeof g_best_lap);
    h = net_hash(h, g_player_weapon, sizeof g_player_weapon);
    h = net_hash(h, g_player_money, sizeof g_player_money);
    h = net_hash(h, g_player_points, sizeof g_player_points);
    h = net_hash(h, g_player_upgrades, sizeof g_player_upgrades);
    h = net_hash(h, g_2988, sizeof g_2988);
    h = net_hash(h, g_2a50, sizeof g_2a50);
    h = net_hash(h, &g_4510, sizeof g_4510);
    h = net_hash(h, &g_sprite_count, sizeof g_sprite_count);
    for (p = 0; p < 4; p++) {
        h = net_hash(h, (const void *)&g_player_controls[p], sizeof(PlayerControls));
        h = net_hash(h, s_proj[p], sizeof s_proj[p]);
    }
    return h;
}

/* wait for the next timer tick and compute the frame time */
static void wait_frame(void)
{
    while (g_timer_ticks == s_last_ticks)
        plat_idle();                /* port: the timer IRQ runs inside plat_poll() */
    if (s_dt == 0)
        s_dt = 1;
    else
        s_dt = (i16)(uint)g_timer_ticks - (i16)(uint)s_last_ticks;
    if (s_dt > MAX_DT)
        s_dt = MAX_DT;
    s_last_ticks = g_timer_ticks;
    net_frame_begin(&s_dt);         /* sdlnet: lockstep - dt and all humans' controls from the frame */
    g_race_clock += s_dt;
    if (s_total_ticks < 3000000L) {
        s_total_ticks += s_dt;
        s_frames++;
    }
}

/* start lights (palette entries 199..203) */
static void update_start_lights(void)
{
    i16 i;

    s_light_timer -= s_dt;
    if (s_light_timer >= 0)
        return;
    g_4510 += s_light_dir;
    if (g_4510 < 0 || g_4510 > 5) {
        s_light_timer = rnd(150) + 100;
        if (g_4510 < 0)
            g_4510 = 0;
        else
            g_4510 = 5;
        s_light_dir = -s_light_dir;
    } else {
        s_light_timer = 10;
        for (i = 0; i < g_4510; i++)
            vga_set_palette_entry((uchar)(i + 199), 63, (uchar)((g_4510 - i) * 2 + 51),
                                  (uchar)(51 - (g_4510 - i) * 10));
        for (i = g_4510; i < 5; i++)
            vga_set_palette_entry((uchar)(i + 199), 35, 35, 35);
    }
}

/* move pushable special blocks and let cars push them */
static void update_special_blocks(void)
{
    i16 i, p, nx, ny, type;
    byte surf;

    for (i = 0; i < g_2986; i++) {
        type = g_2ca8[i];
        s_tmp = type;
        if (s_block_dir[type] <= 0)
            continue;
        nx = g_2988[i] + g_2b18[i];
        ny = g_2a50[i] + g_2be0[i];
        surf = track_map_get(nx / 16, ny / 16, 0);
        if (surf == 0)
            g_2d0c[i] = 1;
        else if (surf == SURF_BRIDGE_EXIT)
            g_2d0c[i] = 0;
        if (trace_line_collision(g_2988[i] >> 4, g_2a50[i] >> 4, nx >> 4, ny >> 4,
                                 &g_2988[i], &g_2a50[i], 16, 0, -1, g_2d0c[i]) == 0) {
            g_2988[i] = nx;
            g_2a50[i] = ny;
        }
        sprite_set(s_block_sprite[i], g_2988[i] / 16 + g_special_block_offset[type],
                   g_2a50[i] / 16 + g_special_block_offset[type], 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
        g_sprites[s_block_sprite[i]].layer = s_block_layer[type];
        g_sprites[s_block_sprite[i]].depth = (byte)(g_2d0c[i] * 15);
        g_2b18[i] = (i16)(g_2b18[i] * 10) / 11;
        g_2be0[i] = (i16)(g_2be0[i] * 10) / 11;
        for (p = 0; p < 4; p++) {
            i16 ddx, ddy;
            if (g_player_layer[p] != g_2d0c[i])
                continue;
            ddx = (i16)long_abs(g_player_x[p] / 100 - (i32)(g_2988[i] / 16));
            ddy = (i16)long_abs(g_player_y[p] / 100 - (i32)(g_2a50[i] / 16));
            if (ddx < 4 && ddy < 4 && g_player_speed[p] > 300) {
                g_2b18[i] = (i16)(g_player_vx[p] / 100);
                g_2be0[i] = (i16)(g_player_vy[p] / 100);
                g_player_vx[p] = (g_player_vx[p] * 0x7cc9L) >> 15;
                g_player_vy[p] = (g_player_vy[p] * 0x7cc9L) >> 15;
            }
        }
    }
}

/* create the projectiles of one shot of player p */
static void fire_weapon(i16 p)
{
    i16 shot, i, slot, k;
    signed char w = g_player_weapon[p];
    signed char spread;
    Projectile *pr;

    if (g_weapon_muzzle[w] != 0) {
        signed char muzzle = g_weapon_muzzle[w];
        i16 id = sprite_create(g_281e);
        if (id > 0) {
            Sprite *spr = &g_sprites[id];
            spr->x_fp = g_player_px[p] << 6;
            spr->y_fp = g_player_py[p] << 6;
            spr->vx = muzzle * g_dir_dx[g_player_heading[p] / HEADING_STEP] * 2;
            spr->vy = muzzle * g_dir_dy[g_player_heading[p] / HEADING_STEP] * 2;
            spr->layer = 5;
            spr->lifetime = 4;
        }
    }
    snd_play_sample(SAMPLE(g_weapon_sample[w]), 2, 14);
    if (g_player_upgrades[p][WEAPON_PART(w)] <= 1)
        return;

    for (shot = 0; shot < g_weapon_shots[g_player_weapon[p]]; shot++) {
        slot = 0;
        for (i = 0; i < NUM_PROJECTILES; i++)
            if (s_proj[p][i].sprite <= 0)
                slot = i;
        s_tmp = slot;
        if (slot <= 0)
            continue;               /* slot 0 is never used */
        pr = &s_proj[p][slot];
        w = g_player_weapon[p];
        if ((uint)(i16)w < NUM_WEAPONS) {
            switch (w) {
            case WEAPON_MINE:
                pr->sprite = sprite_create(g_sprite_2816);
                break;
            case WEAPON_TIME_BOMB:
                pr->sprite = sprite_create(g_sprite_281a);
                break;
            case WEAPON_MISSILE:
                pr->sprite = sprite_create_anim((void **)g_sprites_283a, 8);
                for (k = 1; k < 8; k++)
                    sprite_add_frame(pr->sprite, g_sprites_283a[k]);
                break;
            case WEAPON_FLAMER:
                pr->sprite = sprite_create(g_sprite_2822);
                break;
            default:
                pr->sprite = sprite_create_pixel(s_col_bullet);
                break;
            }
        }
        pr->x = (i16)(g_player_x[p] / 100) << 4;
        pr->y = (i16)(g_player_y[p] / 100) << 4;
        pr->life = g_weapon_lifetime[g_player_weapon[p]];
        pr->weapon = g_player_weapon[p];
        pr->layer = g_player_layer[p];
        if (g_player_weapon[p] == WEAPON_MISSILE) {
            pr->vx = (g_player_heading[p] / HEADING_STEP) * 7;
            pr->vy = find_nearest_opponent((char)p);
        } else {
            spread = g_weapon_spread[g_player_weapon[p]];
            pr->vx = g_dir_dx[g_player_heading[p] / HEADING_STEP] * g_weapon_speed[g_player_weapon[p]] / 30;
            pr->vx += rnd(spread) - spread / 2;
            pr->vy = g_dir_dy[g_player_heading[p] / HEADING_STEP] * g_weapon_speed[g_player_weapon[p]] / 30;
            pr->vy += rnd(spread) - spread / 2;
        }
        s_fire_cooldown[p] = g_weapon_reload[g_player_weapon[p]];
    }
    if (g_0130 == 0)        /* -wpns: unlimited ammo */
        g_player_upgrades[p][WEAPON_PART(g_player_weapon[p])]--;
    if (g_player_upgrades[p][WEAPON_PART(g_player_weapon[p])] < 2)
        g_player_fire[p] = 2;
}

/* controls: accelerate, brake, fire, steer (only while on the ground and racing) */
static void handle_controls(i16 p)
{
    PlayerState *ps = &g_player_state[p];
    volatile PlayerControls *ctl = &g_player_controls[p];
    i16 k, turn;

    if (ctl->accel) {
        ps->fuel -= (i32)(s_dt * 2);
        ps->engine_power += (i32)(s_dt * 160);
        if (ps->engine_power / 100 > (i32)g_player_max_power[p])
            ps->engine_power = (i32)(i16)(g_player_max_power[p] * 100);
        if ((ps->flags & 1) && ps->engine_power > 3000)
            ps->engine_power = 3000;
        g_player_accelerating[p] = 1;
        s_coasting[p] = 0;
    }
    if (g_rule_weapons != 0 && g_player_type[p] < 0) {
        if (ctl->brake) {
            if (g_player_weapon[p] < 0)
                g_player_fire[p] = 0;
            else
                g_player_fire[p] = 1;
        }
        if ((ctl->left && ctl->right) || ctl->fire) {
            if (s_fire_held[p] == 0)
                g_player_fire[p] = 2;
            s_fire_held[p] = 1;
        } else {
            s_fire_held[p] = 0;
        }
    }
    if (ctl->brake && g_player_fire[p] == 0) {
        s_coasting[p] = 0;
        if (g_player_accelerating[p] == 1) {
            for (k = 0; k < s_dt; k++) {
                g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4df9[p]);
                g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4df9[p]);
            }
            ps->engine_power = 0;
            if (g_player_speed[p] < 100 && g_car_stat_48c7[p] != 0)
                g_player_accelerating[p] = 0;
        } else if (ps->damage[0] < 999) {
            ps->engine_power = (i32)(i16)(-g_player_max_power[p] * 33);     /* reverse */
        }
    }
    if (g_player_fire[p] == 1 && g_player_weapon[p] >= 0 && s_fire_cooldown[p] <= 0 &&
        g_race_clock > 250)
        fire_weapon(p);
    if (g_player_fire[p] == 2) {
        g_player_weapon[p] = next_weapon_with_ammo((char)p, g_player_weapon[p]);
        ctl->brake = 0;
        if (g_player_weapon[p] >= 0)
            s_fire_cooldown[p] = g_weapon_reload[g_player_weapon[p]];
        s_hud_timer[p] = 0;
    }
    g_player_fire[p] = 0;

    turn = (i16)(g_player_handling[p] / 10 * s_skill[p]) / 155;
    turn = (i16)(turn * (80 - ps->damage[3] / 25)) / 100;
    turn = (i16)(turn * g_car_perf[p][6]) / 50;
    if (ctl->left)
        g_player_heading[p] -= turn * s_dt;
    if (ctl->right)
        g_player_heading[p] += turn * s_dt;
}

/* engine thrust along the heading: engine * dir * 200 / (perf0*perf3*(damage/70+10)*k) */
static i32 thrust(i16 p, i16 dir, i32 k)
{
    PlayerState *ps = &g_player_state[p];
    i32 div;

    div = (i32)g_car_perf[p][0] * (i32)g_car_perf[p][3];
    div = div * (i32)(ps->damage[0] / 70 + 10);
    div = k * div;
    return ps->engine_power * (i32)dir * 200L / div;
}

/* one sub-step of car physics: velocity update and movement with wall collision */
static void move_car(i16 p)
{
    PlayerState *ps = &g_player_state[p];
    i16 dir = g_player_heading[p] / HEADING_STEP;
    i32 nx, ny, base;

    base = (i32)g_car_perf[p][1] + 0x8000L;
    if (ps->jump_timer > 0) {                       /* airborne: drag only */
        g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4df1[p]);
        g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4df1[p]);
    } else if (s_coasting[p]) {                     /* no throttle: engine winds down */
        ps->engine_power = damp(ps->engine_power, g_car_phys_4de1[p]);
        if (ps->jump_timer == 0) {
            g_player_vx[p] = thrust(p, g_dir_dx[dir], 23) +
                             g_player_vx[p] * (i32)(uint)g_car_phys_4dd9[p] / base;
            g_player_vy[p] = thrust(p, g_dir_dy[dir], 23) +
                             g_player_vy[p] * (i32)(uint)g_car_phys_4dd9[p] / base;
        }
    } else {                                        /* accelerating or braking */
        g_player_vx[p] = thrust(p, g_dir_dx[dir], 38) +
                         g_player_vx[p] * (i32)(uint)g_car_phys_4dd1[p] / base;
        g_player_vy[p] = thrust(p, g_dir_dy[dir], 38) +
                         g_player_vy[p] * (i32)(uint)g_car_phys_4dd1[p] / base;
    }

    nx = g_player_x[p] + g_player_vx[p] * (i32)g_profile_level[g_slot_profile[p]] / 2000L;
    ny = g_player_y[p] + g_player_vy[p] * (i32)g_profile_level[g_slot_profile[p]] / 2000L;
    /* original bug kept: the wall-hit position is written into the sub-step loop counter */
    if (trace_line_collision((i16)(g_player_x[p] / 100), (i16)(g_player_y[p] / 100),
                             (i16)(nx / 100), (i16)(ny / 100), &s_step, &s_step, 1, 0,
                             (signed char)p, 0) == 0) {
        g_player_x[p] = nx;
        g_player_y[p] = ny;
    } else {
        g_player_hit_car[p] = 1;
    }

    if (g_player_x[p] < 300) {
        g_player_x[p] = 300;
        goto damp_x;
    }
    if (g_player_x[p] > 31700) {
        g_player_x[p] = 31700;
damp_x:
        g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4dc9[p]);
        g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4dc9[p]);
    }
    if (g_player_y[p] < 300) {
        g_player_y[p] = 300;
        goto damp_y;
    }
    if (g_player_y[p] > 17900) {
        g_player_y[p] = 17900;
damp_y:
        g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4dc9[p]);
        g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4dc9[p]);
    }
}

/* fuel, input, AI, controls and physics of all cars */
static void update_cars(void)
{
    i16 p;
    PlayerState *ps;

    for (p = 0; p < 4; p++) {
        if (g_player_type[p] == 0)
            continue;
        ps = &g_player_state[p];
        ps->fuel -= (i32)(s_dt * 2);
        if (ps->fuel < 0) {
            ps->fuel = 0;
            if (g_damage_objects && g_rule_fuel != 0)
                ps->flags |= 1;
        }
        read_player_joystick((signed char)p, (signed char)s_dt);
        if (g_player_type[p] > 0)
            ai_update_player((char)p, (char)s_dt);
        s_coasting[p] = 1;
        if (s_end_time != 0) {
            g_player_controls[p].accel = 0;
            g_player_controls[p].brake = 0;
            if (g_race_clock > s_end_time)
                s_race_over = 1;
        }
        if (ps->jump_timer == 0 && s_end_time == 0)
            handle_controls(p);

        if (ps->spin_dir != 0 && g_player_speed[p] > 30)
            g_player_heading[p] += (i16)(ps->spin_dir * s_dt * ps->damage[2]) / 70;   /* wraps at 16 bits */
        if (g_player_heading[p] < 0)
            g_player_heading[p] += HEADING_FULL;
        if (g_player_heading[p] >= HEADING_FULL)
            g_player_heading[p] -= HEADING_FULL;

        for (s_step = 0; s_step < s_dt; s_step++)
            move_car(p);
    }
}

/* palette entry 183 flicker (and an unreachable blink of entry 54..55 kept from the original) */
static void update_flicker(void)
{
    i16 blink = 0;
    char phase = 0;
    uchar r, g;

    if (blink-- < 0) {          /* never true: the original reset these locals every frame */
        vga_set_palette_entry((uchar)(phase + 0x36), 35, 22, 22);
        phase = (char)(1 - phase);
        blink = 100;
    }
    s_flicker--;
    if (s_flicker < 0) {
        s_flicker = 1;
        g = (uchar)(rnd(33) + 30);
        r = (uchar)(rnd(33) + 30);
        vga_set_palette_entry(0xb7, r, g, 10);
    }
}

/* projectile i of player p reached the end / hit something */
static void projectile_impact(i16 p, i16 i, signed char hit)
{
    Projectile *pr = &s_proj[p][i];
    signed char w = pr->weapon;
    i16 k, victim;

    g_sprites[pr->sprite].lifetime = 1;
    if (hit > 0) {
        snd_play_sample(SAMPLE(g_weapon_hit_sample[w]), 2, 16);
        spawn_explosion_sprites(pr->x >> 4, pr->y >> 4, 1);
    }
    if (g_weapon_hit_mode[w] == 0 || g_weapon_hit_mode[w] == 2) {
        i16 vx, vy;
        s_tmp = sprite_create_pixel(g_weapon_hit_mode[w] != 0 ? s_col_spark : s_col_dust);
        vy = rnd(60) - 30;
        vx = rnd(60) - 30;
        sprite_set(s_tmp, pr->x >> 4, pr->y >> 4, vx, vy, 0, 0, 0, 0, 0, 0, 1, 3);
        g_sprites[s_tmp].lifetime = 25;
    } else {
        spawn_explosion_sprites(pr->x >> 4, pr->y >> 4, 5);
    }
    pr->sprite = 0;
    if (hit <= 0)
        return;

    /* a car was hit: push and damage it */
    victim = hit - 1;
    if (w == WEAPON_MINE) {
        pr->vx = rnd(1500) - 750;
        pr->vy = rnd(1500) - 750;
    }
    if (w == WEAPON_MISSILE) {
        pr->vy = g_dir_dy[pr->vx / 7] * 10;
        pr->vx = g_dir_dx[pr->vx / 7] * 10;
    }
    g_player_vx[victim] += (i32)((i16)(g_weapon_push[w] * pr->vx) / (i16)g_car_mass[victim]);
    g_player_vy[victim] += (i32)((i16)(g_weapon_push[w] * pr->vy) / (i16)g_car_mass[victim]);
    damage_player((char)victim, (i32)g_weapon_damage[w]);
    for (k = 0; k < 4; k++) {
        i16 vx, vy;
        s_tmp = sprite_create_pixel(s_col_spark);
        vy = rnd(30) - 15;
        vx = rnd(30) - 15;
        sprite_set(s_tmp, pr->x >> 4, pr->y >> 4, vx, vy, 0, 0, 0, 0, 0, 0, 1, 3);
        g_sprites[s_tmp].depth = (byte)(pr->layer * 15);
        g_sprites[s_tmp].lifetime = 25;
    }
}

/* move, steer (missiles) and collide all projectiles */
static void update_projectiles(void)
{
    i16 p, i, nx, ny, diff, angle;
    signed char w, check, hit, target;
    Projectile *pr;
    Sprite *spr;

    for (p = 0; p < 4; p++) {
        if (s_fire_cooldown[p] > 0)
            s_fire_cooldown[p] -= s_dt;
        for (i = 0; i < NUM_PROJECTILES; i++) {
            pr = &s_proj[p][i];
            if (pr->sprite <= 0)
                continue;
            w = pr->weapon;
            sprite_set(pr->sprite, (pr->x >> 4) - g_weapon_sprite_off[w],
                       (pr->y >> 4) - g_weapon_sprite_off[w], 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
            g_sprites[pr->sprite].depth = (byte)(pr->layer * 15);

            if (w == WEAPON_MISSILE) {          /* homing */
                target = (signed char)pr->vy;
                diff = (signed char)direction16_from_vector(
                           (pr->x >> 4) - (i16)(g_player_x[target] / 100),
                           (pr->y >> 4) - (i16)(g_player_y[target] / 100));
                diff = (signed char)((signed char)(pr->vx / 7) - (signed char)diff + 4);
                if (diff < -8)
                    diff = (signed char)(diff + 16);
                if (diff > 8)
                    diff = (signed char)(diff - 16);
                if (diff != 0) {
                    if (diff < 0)
                        pr->vx--;
                    else
                        pr->vx++;
                    if (pr->vx >= 112)
                        pr->vx -= 112;
                    if (pr->vx < 0)
                        pr->vx += 112;
                }
                angle = (signed char)(pr->vx / 7);
                nx = pr->x + g_dir_dx[angle] / 7 * s_dt;
                ny = pr->y + g_dir_dy[angle] / 7 * s_dt;
                spr = &g_sprites[pr->sprite];
                spr->image = g_sprites_283a[angle / 2];
            } else {
                nx = pr->x + pr->vx * s_dt;
                ny = pr->y + pr->vy * s_dt;
            }

            check = (signed char)(p + 1);           /* don't hit the shooter */
            pr->life -= s_dt;
            if (w == WEAPON_MISSILE && pr->life < 800)
                check = 5;                          /* (player index 4 = nobody excluded) */
            if (pr->life <= 0) {
                pr->life = 0;
                if ((uint)(i16)w < NUM_WEAPONS) {
                    switch (w) {
                    case WEAPON_MINE:               /* mines stay and hit anyone */
                        check = 5;
                        break;
                    case WEAPON_TIME_BOMB:
                        explosion_blast(pr->x >> 4, pr->y >> 4, 500L, 400);
                        g_sprites[pr->sprite].lifetime = 1;
                        pr->sprite = 0;
                        spawn_explosion_sprites(pr->x >> 4, pr->y >> 4, 4);
                        break;
                    default:
                        g_sprites[pr->sprite].lifetime = 1;
                        pr->sprite = 0;
                        break;
                    }
                }
            }
            hit = trace_line_collision(pr->x >> 4, pr->y >> 4, nx >> 4, ny >> 4, &pr->x, &pr->y,
                                       16, check, -1, pr->layer);
            if (hit != 0 || pr->x < 0 || pr->x > 0x1400 || pr->y < 0 || pr->y > 0xb80)
                projectile_impact(p, i, hit);
            pr->x = nx;
            pr->y = ny;
        }
    }
}

/* skid marks, dust and splashes from both rear wheels */
static void emit_wheel_effects(i16 p)
{
    i16 k, mx, my, dir;
    signed char color;
    byte surf;
    volatile PlayerControls *ctl = &g_player_controls[p];
    PlayerState *ps = &g_player_state[p];

    for (k = 0; k < 2; k++) {
        color = 0;
        dir = g_player_heading[p] / HEADING_STEP;
        mx = g_player_px[p] + g_car_marker_x[p][k][dir];
        my = g_player_py[p] + g_car_marker_y[p][k][dir];
        if (g_car_marker_x[p][k][dir] < 0 || ps->jump_timer != 0)
            continue;
        surf = track_map_get(mx, my, g_player_layer[p]);
        switch (surf) {
        case 0: case 1: case 17: case 19: case 31:          /* asphalt: skid / wheelspin */
            if ((ctl->brake && g_player_speed[p] > (i32)(g_car_stat_48c3[p] * 2) && !ctl->accel) ||
                (ctl->accel && !(ps->flags & 1) &&
                 (i32)((i16)(g_car_stat_48c3[p] * (10 - ps->damage[0] / 100) * 10) / 10) > g_player_speed[p] &&
                 !ctl->brake)) {
                i16 id, life, vx, vy;
                color = (signed char)(rnd(3) + 0x46);
                id = sprite_create_pixel(s_col_dust);
                s_step = id;
                life = rnd(15) + 5;
                vy = rnd(22) - 11;
                vx = rnd(22) - 11;
                sprite_set(id, mx, my, vx, vy, 0, 0, 0, 0, life, (char)(g_player_layer[p] * 15), 1, 3);
                g_sprites[id].layer = 6;
                if (g_player_speed[p] > 100)
                    snd_play_sample(SAMPLE(2 + rnd(3)), 2, 10);
            }
            break;
        case 3: case 4:                                     /* sand */
            color = (signed char)(rnd(3) + 0x43);
            spawn_dirt_particles(mx, my, color, (char)p, 0);
            break;
        case 5: case 6: case 9: case 10: case 13: case 14:  /* grass / gravel */
            color = (signed char)(rnd(3) + 0x3d);
            spawn_dirt_particles(mx, my, color, (char)p, 0);
            break;
        case 11: case 12:                                   /* snow */
            spawn_dirt_particles(mx, my, (char)(rnd(3) + 0x40), (char)p, 1);
            break;
        case 7: case 8:                                     /* water */
            if (g_player_speed[p] > 300) {
                i16 id, vx, vy;
                id = sprite_create_pixel(s_col_water);
                s_step = id;
                vy = rnd(20) - 10;
                vx = rnd(20) - 10;
                sprite_set(id, mx, my, vx, vy, 0, 0, 0, 0, 20, (char)(g_player_layer[p] * 15), 1, 3);
                g_sprites[id].active = 2;
            }
            break;
        default:
            break;
        }
        if (color != 0) {                                   /* wheel track pixel */
            i16 id = sprite_create_pixel(color);
            s_step = id;
            sprite_set(id, mx, my, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
            g_sprites[id].active = 5;
            g_sprites[id].lifetime = 3;
            g_sprites[id].layer = 0;
            g_sprites[id].depth = (byte)(g_player_layer[p] * 15);
        }
    }
}

/* checkpoints, finish line, lap times and race positions */
static void check_laps(i16 p)
{
    PlayerState *ps = &g_player_state[p];
    i16 cp = ps->checkpoint, i, j;
    signed char pos, rank;
    char racing;

    if ((uint)(g_player_px[p] + 4) >= (uint)g_5d49[cp] && (uint)(g_player_px[p] + 4) <= (uint)g_5e11[cp] &&
        (uint)(g_player_py[p] + 4) >= (uint)g_5ed9[cp] && (uint)(g_player_py[p] + 4) <= (uint)g_5fa1[cp]) {
        ps->checkpoint++;
        if (g_player_laps[p] == g_race_laps - 1 && ps->checkpoint == g_5d47 && ++s_first_finish == 1) {
            /* first car on the last stretch: reset the 'reset' blocks. Original bug kept: the
               block type index is a stale local ([bp-0x3c]), not the block's own type. */
            for (i = 0; i < g_2986; i++) {
                if (s_block_dir[g_2ca8[i]] >= 0)
                    continue;
                sprite_set(s_block_sprite[i], g_2988[i] / 16 + ds_byte_0141(s_tmp),
                           g_2a50[i] / 16 + ds_byte_0141(s_tmp), 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
                g_sprites[s_block_sprite[i]].layer = ds_byte_0141(s_tmp + 5);
                g_sprites[s_block_sprite[i]].depth = (byte)(g_2d0c[i] * 15);
                g_sprites[s_block_sprite[i]].anim_delay = (char)(rnd(8) + 10);
            }
        }
    }

    g_player_surface_hi[p] = track_map_get(g_player_px[p] + 3, g_player_py[p] + 3, 1);
    g_player_surface_lo[p] = track_map_get(g_player_px[p] + 3, g_player_py[p] + 3, 0);
    if (g_player_layer[p] == 0 && g_player_surface_lo[p] == 0 && ps->jump_timer == 0 &&
        g_player_hit_car[p] == 0)
        g_player_layer[p] = 1;                      /* drove onto a bridge */
    g_player_surface[p] = g_player_layer[p] ? g_player_surface_hi[p] : g_player_surface_lo[p];
    if (g_player_surface[p] == SURF_BRIDGE_EXIT)
        g_player_layer[p] = 0;
    if (g_player_surface[p] != SURF_SPIN_PLATE)
        g_player_4514[p] = 0;
    if (ps->jump_timer == 0) {
        g_player_surface_eff[p] = g_player_surface[p];
    } else {
        g_player_surface_eff[p] = 0;
        g_player_464e[p] = 0;
        g_player_layer[p] = 0;
    }

    if ((g_player_surface[p] != SURF_FINISH_LINE && g_player_surface_lo[p] != SURF_FINISH_LINE) ||
        ps->checkpoint < g_5d47)
        return;

    /* lap completed */
    ps->checkpoint = 0;
    ps->last_lap_time = (g_race_clock - ps->lap_start_time) << 1;
    ps->lap_start_time = g_race_clock;
    g_player_laps[p]++;
    if (g_best_lap[p] > ps->last_lap_time)
        g_best_lap[p] = ps->last_lap_time;
    if (g_player_laps[p] == g_race_laps - 1)
        snd_play_sample(SAMPLE(8), 0, 0x13);        /* last lap */
    else if (g_player_laps[p] < g_race_laps)
        snd_play_sample(SAMPLE(25), 0, 0x12);
    if (g_player_laps[p] >= g_race_laps && g_finish_pos[p] <= 0) {
        /* finished: the others finish when they next cross the line */
        g_race_laps = 0;
        g_065f = 2;
        g_profile_stats[g_slot_profile[p]].races_finished++;
        pos = (signed char)-g_finish_pos[p];
        for (i = 0; i < 4; i++)
            for (j = 0; j < 4; j++)
                if (j != p && g_finish_pos[j] == pos)
                    pos++;
        g_finish_pos[p] = pos;
        if (pos == 1) {
            g_profile_stats[g_slot_profile[p]].race_wins++;
            snd_play_sample(SAMPLE(9), 2, 0x1e);
        }
        for (i = 0; i < 4; i++) {               /* re-rank the cars still racing */
            rank = 0;
            for (j = 0; j < 4; j++)
                if (i != j && g_player_laps[i] < g_player_laps[j])
                    rank++;
            g_finish_pos[i] -= rank;
        }
        racing = 0;
        for (j = 0; j < 4; j++)
            if (g_player_type[j] != 0 && g_finish_pos[j] < 0)
                racing = 1;
        if (!racing)
            s_end_time = g_race_clock + 230;
        pos = (signed char)(g_num_players - g_finish_pos[p]);
        ps->grid_slot = pos;
        g_player_points[p] += s_finish_points[g_finish_pos[p]];
        g_player_money[p] += pos * g_rule_place_money;
    }
    draw_player_hud((char)p);
}

/* car-car collisions of player p */
static void collide_cars(i16 p)
{
    i16 j;
    char any = 0;
    i32 nx, ny, r, dvx, dvy;

    if (g_rule_car_collisions != 0 && g_player_type[p] != 0) {
        for (j = 0; j < 4; j++) {
            if (g_player_type[j] == 0 || g_player_layer[p] != g_player_layer[j])
                continue;
            r = (i32)(i16)(g_car_radius[p] * 50);
            nx = g_player_x[p] + g_player_vx[p] * 10 / (g_player_speed[p] + 1);
            if (nx > g_player_x[j] + r || nx < g_player_x[j] - r)
                continue;
            ny = g_player_y[p] + g_player_vy[p] * 10 / (g_player_speed[p] + 1);
            if (ny > g_player_y[j] + r || ny < g_player_y[j] - r)
                continue;
            if (j == p)
                continue;
            if (g_player_colliding[p] == 0) {
                dvx = g_player_vx[p] - g_player_vx[j];
                dvy = g_player_vy[p] - g_player_vy[j];
                g_player_vx[p] -= dvx * (i32)((i16)(g_car_mass[j] * 100) / g_car_mass[p]) / 100;
                g_player_vy[p] -= dvy * (i32)((i16)(g_car_mass[j] * 100) / g_car_mass[p]) / 100;
                g_player_vx[j] += dvx * (i32)((i16)(g_car_mass[p] * 100) / g_car_mass[j]) / 100;
                g_player_vy[j] += dvy * (i32)((i16)(g_car_mass[p] * 100) / g_car_mass[j]) / 100;
                g_player_hit_car[p] = 1;
                g_player_hit_car[j] = 1;
                g_player_state[j].impact = (apply_sign(dvx) + apply_sign(dvy)) * (i32)g_car_mass[p]
                                           / 2 / (i32)g_car_mass[j] / 5;
                g_player_state[p].impact = (apply_sign(dvx) + apply_sign(dvy)) * (i32)g_car_mass[j]
                                           / 2 / (i32)g_car_mass[p] / 5;
            }
            g_player_colliding[p] = 1;
            g_player_colliding[j] = 1;
            s_collided_with[p] = (char)j;
            any = 1;
        }
    }
    if (!any)
        g_player_colliding[p] = 0;
}

/* surface-dependent grip, power and special surfaces */
static void apply_surface(i16 p)
{
    PlayerState *ps = &g_player_state[p];
    i16 k;

    g_player_handling[p] = g_car_handling[p] * 10;
    g_player_max_power[p] = g_car_power[p];
    switch (g_player_surface_eff[p]) {
    case 30:                                        /* pit: repair and refuel */
        if (g_player_speed[p] < 300) {
            s_pit_tick += s_dt;
            if (s_pit_tick >= 5) {
                s_pit_tick -= 5;
                for (k = 0; k < 4; k++) {
                    ps->damage[k] -= 8;
                    if (ps->damage[k] < 0 || g_rule_damage == 0)
                        ps->damage[k] = 0;
                }
            }
            draw_player_hud_bars((char)p);
            ps->flags &= ~1;
            ps->fuel += (i32)(s_dt * 60);
            if (ps->fuel >= ps->fuel_capacity)
                ps->fuel = ps->fuel_capacity - 1;
        }
        break;
    case 27:
        if (g_player_464e[p] != 0) {
            g_player_vx[p] /= 2;
            g_player_vy[p] /= 2;
            g_player_464e[p] = 0;
            g_player_4d53[p] = 1;
        }
        break;
    case 3: case 4:
        if (g_player_surface_eff[p] == 3) {
            g_player_handling[p] = (i16)(g_car_stat_4883[p] * 80) / 10;
            g_player_max_power[p] = (i16)(g_car_stat_487f[p] * 80) / 100;
        } else {
            g_player_handling[p] = (i16)(g_car_stat_4883[p] * 100) / 10;
            g_player_max_power[p] = (i16)(g_car_stat_487f[p] * 120) / 100;
        }
        for (k = 0; k < s_dt; k++) {
            g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4dc9[p]);
            g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4dc9[p]);
        }
        break;
    case 5: case 6:
        if (g_player_surface_eff[p] == 5) {
            g_player_handling[p] = (i16)(g_car_stat_488f[p] * 70) / 10;
            g_player_max_power[p] = (i16)(g_car_stat_488b[p] * 75) / 100;
        } else {
            g_player_handling[p] = (i16)(g_car_handling[p] * 95) / 10;
            g_player_max_power[p] = (i16)(g_car_power[p] * 120) / 100;
        }
        for (k = 0; k < s_dt; k++) {
            g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4de9[p]);
            g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4de9[p]);
        }
        break;
    case 7: case 8:
        for (k = 0; k < s_dt; k++) {
            g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4e01[p]);
            g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4e01[p]);
            g_player_handling[p] = (i16)(g_car_stat_489b[p] * 140) / 10;
            g_player_max_power[p] = (i16)(g_car_stat_4897[p] * 30) / 100;
        }
        break;
    case 18:                                        /* spin plate */
        if (g_car_stat_48cb[p] == 0)
            break;
        g_player_handling[p] = (i16)(g_car_stat_48b3[p] * 200) / 10;
        g_player_max_power[p] = (i16)(g_car_stat_48af[p] * 100) / 100;
        if (g_player_4514[p] == 0)
            g_player_451c[p] = (char)(rnd(2) * 2 - 1);
        g_player_heading[p] += (i16)(g_player_speed[p] * (i32)g_player_451c[p] / 10 * (i32)s_dt);
        if (g_player_heading[p] < 0)
            g_player_heading[p] += HEADING_FULL;
        if (g_player_heading[p] > HEADING_FULL)
            g_player_heading[p] -= HEADING_FULL;
        for (k = 0; k < s_dt; k++) {
            g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4dc1[p]);
            g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4dc1[p]);
        }
        g_player_4514[p] = 1;
        break;
    case 13:                                        /* ramp */
        if (g_player_speed[p] > 350) {
            ps->unk_26 = (i16)(g_player_speed[p] / 20 * (i32)g_car_stat_48bb[p]);
            g_0660 = 1;
        }
        break;
    case 14:                                        /* bump: jump and slow down */
        if (g_player_speed[p] > 350) {
            ps->unk_26 = (i16)(g_player_speed[p] / 30 * (i32)g_car_stat_48bb[p]);
            g_0660 = 1;
            g_player_vx[p] /= 2;
            g_player_vy[p] /= 2;
        }
        break;
    case 11: case 12:
        for (k = 0; k < s_dt; k++) {
            g_player_vx[p] = damp(g_player_vx[p], g_car_phys_4db9[p]);
            g_player_vy[p] = damp(g_player_vy[p], g_car_phys_4db9[p]);
            g_player_handling[p] = (i16)(g_car_stat_48a7[p] * 60) / 10;
            g_player_max_power[p] = (i16)(g_car_stat_48a3[p] * 65) / 100;
        }
        break;
    default:
        break;
    }
}

/* wall state, impact damage, smoke, crash sparks/sounds, jumps, AI timer */
static void car_aftermath(i16 p)
{
    PlayerState *ps = &g_player_state[p];
    i16 k, count, life;
    signed char vdiv, spread;

    if (g_player_hit_car[p] == 0 && g_player_4d53[p] == 0 && ps->jump_timer == 0) {
        if (g_player_464e[p] == 0) {
            g_player_464e[p] = 1;
            if (is_track_solid((i16)(g_player_x[p] / 100), (i16)(g_player_y[p] / 100), (signed char)p, 0))
                g_player_464e[p] = 0;
        }
        s_last_free_px[p] = (i16)(g_player_x[p] / 100);
        s_last_free_py[p] = (byte)(g_player_y[p] / 100);
    }
    damage_player((char)p, (ps->impact - 300) / 4);
    ps->impact = 0;

    if (ps->damage[0] > 400) {                      /* smoking wreck */
        s_tmp = ps->damage[0] - 400;
        s_smoke_count[p]++;
        if (s_smoke_count[p] > 30 / s_tmp) {
            i16 vx, vy;
            s_smoke_count[p] = 0;
            s_tmp = sprite_create_pixel(s_col_smoke);
            vy = rnd(15) - 7;
            vx = rnd(15) - 7;
            sprite_set(s_tmp, g_player_px[p] + 3, g_player_py[p] + 3, vx, vy, 0, 0, 0, 0, 30,
                       (char)(g_player_layer[p] * 15), 1, 3);
            g_sprites[s_tmp].layer = 7;
        }
    }

    if (g_player_hit_car[p] && !g_player_4d53[p]) {        /* new crash */
        snd_play_sample(SAMPLE(5 + g_player_colliding[p]), 2, 14);
        g_0661 = 0;
        if (s_collided_with[p] != 0) {
            vdiv = 60;
            spread = 12;
            s_collided_with[p] = 0;
            count = 3;
            life = 35;
        } else {
            vdiv = (signed char)0x82;               /* (-126, as in the original) */
            spread = 7;
            count = 7;
            life = 50;
        }
        for (k = 0; k < count; k++) {
            i16 vx, vy;
            if (rnd(3) == 0)
                s_tmp = p * 5 + 3;
            else
                s_tmp = (signed char)s_col_spark;
            s_tmp = sprite_create_pixel((byte)s_tmp);
            vy = (i16)(g_player_vy[p] / vdiv) + rnd(spread * 2) - spread;
            vx = (i16)(g_player_vx[p] / vdiv) + rnd(spread * 2) - spread;
            sprite_set(s_tmp, (i16)(g_player_x[p] / 100), (i16)(g_player_y[p] / 100), vx, vy,
                       0, 0, 0, 0, life, (char)(g_player_layer[p] * 15), 1, 3);
        }
    }

    if (g_0660) {
        g_0660 = 0;
        snd_play_sample(SAMPLE(7), 2, 12);
    }
    if (ps->unk_26 == 0 && ps->jump_timer > 0) {    /* landing */
        ps->jump_timer -= s_dt * 266;
        if (ps->jump_timer < 0)
            ps->jump_timer = 0;
    }
    if (ps->jump_timer < ps->unk_26)                /* rising */
        ps->jump_timer += s_dt * 266;
    if (ps->jump_timer >= ps->unk_26)
        ps->unk_26 = 0;

    if (g_player_type[p] > 0) {
        if (g_player_hit_car[p] == 0) {
            if ((uint)g_ai_timer[p] < 60000u)
                g_ai_timer[p] += s_dt;
        } else if (g_player_colliding[p] == 0) {
            g_ai_timer[p] = 0;
        }
    }
    g_player_4d53[p] = g_player_hit_car[p];
    g_player_hit_car[p] = 0;
}

/* per-car work after movement: HUD, wheels, sound, laps, collisions, surfaces */
static void update_car_state(void)
{
    i16 p;

    for (p = 0; p < 4; p++) {
        if (g_player_type[p] == 0)
            continue;
        g_player_px[p] = (i16)(g_player_x[p] / 100) - 3;
        g_player_py[p] = (i16)(g_player_y[p] / 100) - 3;
        g_player_speed[p] = (apply_sign(g_player_vx[p]) + apply_sign(g_player_vy[p])) / 2;

        s_hud_timer[p] -= s_dt;
        if ((g_rule_fuel != 0 || g_rule_damage != 0 || g_rule_weapons != 0) && s_hud_timer[p] < 0 &&
            g_damage_objects) {
            draw_player_hud_bars((char)p);
            s_hud_timer[p] = 50;
        }
        if (g_player_accelerating[p] != 0)
            emit_wheel_effects(p);
        if (g_player_type[p] != 0) {                /* engine sound */
            i16 car = (signed char)g_player_car[p];
            snd_set_channel_pan(g_player_sound_channel[p], (char)(g_player_x[p] / 100 / 4 - 40));
            snd_set_channel_freq(g_player_sound_channel[p],
                                 (uint)((i16)(g_player_speed[p] * (i32)g_car_sound_mul[car]) +
                                        g_car_sound_base[car] * 100));
        }
        check_laps(p);
        collide_cars(p);
        apply_surface(p);
        car_aftermath(p);
    }
}

/* place the car sprites and the airborne shadows */
static void draw_cars(void)
{
    i16 p, dir, shown;
    PlayerState *ps;

    for (p = 0; p < 4; p++) {
        ps = &g_player_state[p];
        dir = g_player_heading[p] / HEADING_STEP;
        if (ps->unk_34 < 0 || g_player_type[p] < 0)
            ps->unk_34 = (char)dir;
        shown = dir;
        if (ps->unk_34 != dir) {                    /* AI cars turn the sprite smoothly */
            shown = ps->unk_34;
            ps->unk_35 += (byte)s_dt;
        }
        sprite_set(ps->sprite_id, g_player_px[p], g_player_py[p], 0, 0, 0, 0, 0, (byte)shown, 0,
                   (char)(g_player_layer[p] * 15), 1, 3);
        if ((signed char)ps->unk_35 > 5) {
            ps->unk_34 = (char)dir;
            ps->unk_35 = 0;
        }
        g_sprites[ps->sprite_id].layer = g_player_layer[p] ? 3 : 4;
        if (ps->jump_timer > 500) {
            sprite_set(s_shadow_sprite[p], g_player_px[p], g_player_py[p] + ps->jump_timer / 500,
                       0, 0, 0, 0, 0x21, 0, 3, 0, 3, 3);
            g_sprites[s_shadow_sprite[p]].layer = 0;
        }
    }
}

/* keyboard: pause popup, screenshots, debug views, quick exit; demo mode exit */
static void handle_keys(void)
{
    i16 key = g_last_scancode;
    i16 x, y;
    i16 res;
    char sel;

    if (net_replay_active()) {      /* sdlnet: a replay only follows the recording (Esc quits) */
        if (key == 0x01)
            exit(0);
        return;
    }
    if (g_net_online) {             /* sdlnet: no pause/menus; Esc leaves, F9/F10 (owner) end */
        if (key == 0x01) {
            g_last_scancode = 0x80;
            if (message_popup("LEAVE THE NETWORK GAME? (Y/N)", 160, 90, g_font_main, 0) == 0x15)  /* Y */
                net_leave();
        } else if ((key == 0x43 || key == 0x44) && net_is_owner()) {
            g_last_scancode = 0x80;
            net_owner_event(key == 0x43 ? NET_EV_END_RACE : NET_EV_END_RACE | NET_EV_END_MATCH);
        }
        return;
    }
    if (g_03be != 0 && key < 0x80) {
        if (key == 0x57 || key == 0x58) {           /* F11/F12 in demo: show the track maps */
            char layer = (char)(key - 0x57);
            for (x = 0; x < 320; x++)
                for (y = 0; y < 190; y++)
                    x_put_pix(x, y, track_map_get(x, y, layer), g_x_visible_page_offs);
        } else if ((signed char)g_03be >= 0) {
            exit(75);
        } else {
            s_race_over = 1;
            return;
        }
    }
    switch (key) {
    case 0x01:  /* Esc */
    case 0x3b:  /* F1 */
    case 0x3c:  /* F2 */
    case 0x43:  /* F9 */
    case 0x44:  /* F10 */
        sel = 0;
        if (key == 0x43)
            sel = 4;
        if (key == 0x44)
            sel = 5;
        {
            int pad_mode = plat_pad_keys(PAD_KEYS_MENU);    /* sdlnet: pads work the pause menu */
            res = (signed char)popup_list_select(sel, 6);
            plat_pad_keys(pad_mode);
        }
        s_dt = 0;
        if (res < 0) {
            s_race_over = 1;
            if (res == -2)
                g_playlist_pos = g_settings.playlist_count;
        }
        break;
    case 0x1d:  /* Ctrl down */
        s_ctrl_down = 1;
        break;
    case 0x9d:  /* Ctrl up */
        s_ctrl_down = 0;
        break;
    case 0x3d:  /* F3: debug plot of the sound DMA buffer */
        /* (the original read 0000:0000 when no SB buffer exists; a NULL read faults in DPMI) */
        if (g_sb_dma_buf[0] != NULL)
            for (x = 0; x < 320; x++)
                x_put_pix(x, ((byte *)g_sb_dma_buf[0])[x] / 2, (byte)g_race_clock, g_x_visible_page_offs);
        break;
    case 0x46:  /* Scroll Lock: screenshot */
        take_screenshot("GAME__");
        g_last_scancode = 0;
        s_dt = 0;
        break;
    case 0x58:  /* F12: pause (Ctrl-F12: quick exit) */
        opl_silence_channels();
        nosound();
        if (s_ctrl_down) {
            save_config();
            fatal_error("[Quick exit (Ctlr-F12) pressed]");
        }
        palette_fade(100, 0, 4, g_palette_main);
        while (g_last_scancode < 0x80)
            plat_idle();
        while (g_last_scancode > 0x7f)
            plat_idle();
        while (g_last_scancode < 0x80)
            plat_idle();
        palette_fade(0, 100, 12, g_palette_main);
        s_dt = 0;
        break;
    }
}

/* 1413:5502 - the in-race game loop; returns when the race is over or quit */
void race_main_loop(void)
{
    /* sdlnet: pads drive (only Start = Esc); in a demo race any key ends it, so they stay keys */
    int pad_mode = plat_pad_keys(g_03be != 0 ? PAD_KEYS_MENU : PAD_KEYS_RACE);

    race_init();
    do {
        wait_frame();
        update_start_lights();
        update_special_blocks();
        update_cars();
        update_flicker();
        update_projectiles();
        update_car_state();
        draw_cars();
        sprites_update_and_draw(0);
        handle_keys();
        net_frame_end(&s_race_over);    /* sdlnet: frame events, state hash */
    } while (!s_race_over);
    net_race_end();
    plat_pad_keys(pad_mode);
    timer_set_rate(500);
    shuffle_start_positions(1);
}

/* ======================================================================================
 * between races
 * ====================================================================================== */

/* 1413:9c0c - let the players change cars (forced random cars are assigned first) */
void change_cars_dialog(i16 x, i16 y, char force)
{
    char changed = force;
    char p, row, sel = 0, done = 0, sel_player = 0;
    byte *bg, *bg2;
    byte old_color;

    for (p = 0; p < 4; p++) {
        if (g_player_type[p] != 0 && (i16)(signed char)g_profile_car[g_slot_profile[p]] == g_car_count + 2) {
            if (rnd(100) < 40)
                g_player_car[p] = 0;
            else
                g_player_car[p] = (byte)rnd(g_car_count);
            changed = 1;
        }
    }
    if (!changed)
        return;
    bg = malloc(0x1f48);
    if (bg == NULL)
        return;
    x_get_pbm(x, y, 0x28, 100, bg, g_x_visible_page_offs);
    tint_screen_rect(x, y + 3, x + 0x28, y + g_num_players * 15 + 5, 15, 15, 50, 60, g_cur_palette,
                     g_x_visible_page_offs);
    old_color = font_set_color(palette_find_nearest(40, 40, 60, g_cur_palette), g_font_main, 0);
    font_print(x, y, "CARS", g_font_main, 0, g_x_visible_page_offs);
    bg2 = bg + 0xfa4;
    x_get_pbm(x, y, 0x28, 100, bg2, g_x_visible_page_offs);
    copy_screen_page(g_x_visible_page_offs, g_x_hidden_page_offs);
    g_last_scancode = 0x80;

    while (!done) {
        row = 0;
        setup_race_players(0, 0);
        for (p = 0; p < 4; p++) {
            if (g_player_type[p] == 0)
                continue;
            x_put_pbm_region(x, y, 0, row * 15 + 6, 0x28, 0x14, bg2, g_x_hidden_page_offs);
            if (row == sel) {
                draw_bevel_panel(x + 2, y + row * 15 + 6, 0x24, 0xc, 50, 10, 10, g_x_hidden_page_offs);
                sel_player = p;
            }
            put_image16(x + 0xf, y + row * 15 + 8, g_car_images16[(signed char)g_player_car[p]],
                        g_x_hidden_page_offs);
            row++;
        }
        x_page_flip(0, 0);
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        switch (kbd_get_key(2)) {
        case 0x01: case 0x1c: case 0x43: case 0x44:
            done = 1;
            break;
        case 0x39: case 0x4d:   /* Space / Right: next car */
            g_player_car[sel_player]++;
            if ((signed char)g_player_car[sel_player] >= g_car_count)
                g_player_car[sel_player] = 0;
            break;
        case 0x4b:              /* Left: previous car */
            g_player_car[sel_player]--;
            if ((signed char)g_player_car[sel_player] < 0)
                g_player_car[sel_player] = (byte)(g_car_count - 1);
            break;
        case 0x48:              /* Up */
            if (sel > 0)
                sel--;
            break;
        case 0x50:              /* Down */
            if (sel < g_num_players - 1)
                sel++;
            break;
        }
    }
    x_put_pbm(x, y, bg, g_x_visible_page_offs);
    x_put_pbm(x, y, bg, g_x_hidden_page_offs);
    free(bg);
    font_set_color(old_color, g_font_main, 0);
    g_last_scancode = 0x80;
}

/* 1413:969d - between-races screen: standings, next track and the menu.
   Returns 0 to continue the match, nonzero (-1) to end it. */
char intermission_menu(i16 best_time)
{
    static const char items[2][12] = { "CHANGE CARS", "SAVE GAME" };
    byte *menu_bg, *cars_bg;
    uchar remap[256];
    char p, row, i, first;
    signed char sel = 2, redraw_menu = -1, redraw_cars = -1, done = 0;
    const char *text;

    music_load_play("/intermed.wav", (uchar)g_settings.music_volume.value);
    menu_bg = malloc(0xbda);
    build_tint_remap(g_palette_main, remap, 30, 30, 55, 82);
    remap_screen_rect(0x50, 0x3c, 0x113, g_num_players * 10 + 0x78, remap, g_x_visible_page_offs);
    g_font_shadow_color = palette_find_nearest(5, 5, 15, g_cur_palette);
    if (menu_bg != NULL)
        x_get_pbm(0x7d, g_num_players * 10 + 0x4d, 0x46, 0x2a, menu_bg, g_x_visible_page_offs);
    cars_bg = malloc(0x1e4);
    if (cars_bg != NULL)
        x_get_pbm(0x5f, 0x4d, 8, 0x28, cars_bg, g_x_visible_page_offs);

    row = 0;
    for (p = 0; p < 4; p++) {
        if (g_player_type[p] == 0)
            continue;
        font_set_color((char)(p * 5 + 4), g_font_main, 0);
        font_print_int(0xf9, row * 10 + 0x4d, g_player_points[p], g_font_main, 6, g_x_visible_page_offs);
        font_print(0x69, row * 10 + 0x4d, g_profile_names[g_slot_profile[p]], g_font_main, 4,
                   g_x_visible_page_offs);
        if (g_best_lap[p] == (i32)(uint)best_time)    /* high word 0 and low word equal */
            put_image16(0xfd, row * 10 + 0x4d, g_image16_4490, g_x_visible_page_offs);
        row++;
    }
    remap_screen_rect(0x14, 0x1e, 0x5f, 0x55, remap, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(40, 40, 50, g_cur_palette), g_font_main, 0);
    font_print(0x3a, 0x4d, file_list_entry(g_track_names, g_playlist[g_playlist_pos + 1]), g_font_main, 1,
               g_x_visible_page_offs);
    font_set_color(palette_find_nearest(50, 50, 30, g_cur_palette), g_font_main, 0);
    font_print(0xfa, 0x41, "/", g_font_main, 0, g_x_visible_page_offs);
    font_print_int(0xf8, 0x40, g_playlist_pos + 1, g_font_main, 6, g_x_visible_page_offs);
    font_print_int(0xfe, 0x40, g_settings.playlist_count, g_font_main, 4, g_x_visible_page_offs);
    draw_track_preview(file_list_entry(g_track_names, g_playlist[g_playlist_pos + 1]), 0x19, 0x23);

    while (!done) {
        if (redraw_cars) {
            if (cars_bg != NULL)
                x_put_pbm(0x5f, 0x4d, cars_bg, g_x_visible_page_offs);
            redraw_cars = 0;
            row = 0;
            for (p = 0; p < 4; p++)
                if (g_player_type[p] != 0)
                    put_image16(0x5f, row++ * 10 + 0x4d, g_car_images16[(signed char)g_player_car[p]],
                                g_x_visible_page_offs);
        }
        first = (char)(1 - (char)g_rule_2892);
        if (redraw_menu) {
            if (menu_bg != NULL)
                x_put_pbm(0x7d, g_num_players * 10 + 0x4d, menu_bg, g_x_visible_page_offs);
            for (i = first; i < 4; i++) {
                if (i == sel)
                    draw_bevel_panel(0x7d, g_num_players * 10 + i * 10 + 0x4d, 0x46, 0xb, 50, 10, 10,
                                     g_x_visible_page_offs);
                text = (i < 2) ? items[i] : g_lang_strings[11 + i];
                font_print(0xa0, g_num_players * 10 + i * 10 + 0x50, text, g_font_main, 1,
                           g_x_visible_page_offs);
            }
            redraw_menu = 0;
        }
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        switch (kbd_get_key(3)) {
        case 0x01:  /* Esc */
        case 0x43:  /* F9 */
            done = 1;
            break;
        case 0x44:  /* F10 */
            done = 2;
            break;
        case 0x3c:  /* F2: change cars */
            sel = 0;
            redraw_menu = 1;
            /* fall through */
        case 0x1c: case 0x1d: case 0x39:
            if (sel == 0) {
                change_cars_dialog(0xd2, 0x47, 1);
                redraw_cars = 1;
            } else if (sel == 1) {
                menu_save_game();
            } else if (sel == 2) {
                done = 1;
            } else if (sel == 3) {
                done = 2;
            }
            break;
        case 0x48:  /* Up */
            if (sel > first) {
                sel--;
                redraw_menu = 1;
            }
            break;
        case 0x50:  /* Down */
            if (sel < 3) {
                sel++;
                redraw_menu = 1;
            }
            break;
        }
    }
    music_stop();
    free(menu_bg);
    free(cars_bg);
    g_last_scancode = 0x80;
    return (char)(1 - done);
}

/* swap the visible and hidden page offsets */
static void swap_pages(void)
{
    uint t = g_x_visible_page_offs;
    g_x_visible_page_offs = g_x_hidden_page_offs;
    g_x_hidden_page_offs = t;
}

/* create the sprites of the special blocks of the loaded track */
static void create_block_sprites(void)
{
    i16 i, k, id;
    char type;

    for (i = 0; i < g_2986; i++) {
        type = g_2ca8[i];
        id = sprite_create(g_special_object_images[type]);
        s_block_sprite[i] = (char)id;
        for (k = 0; k < 9; k++)
            if (s_block_frame_of[k] == type)
                sprite_add_frame(id, g_special_object_images[k + 5]);
        sprite_set(id, g_2988[i] / 16 + g_special_block_offset[type],
                   g_2a50[i] / 16 + g_special_block_offset[type], 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
        if (s_block_dir[type] < 0)
            sprite_set(id, -1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
        g_sprites[id].layer = s_block_layer[type];
        g_sprites[id].anim_delay = (char)(rnd(8) + 10);
    }
}

/* award money/points, TOP10 entries; returns the best lap of the race */
static i16 score_race(i16 track_index, const i16 *saved_type)
{
    i16 p, i, best = 29999;
    char shown = 0, record = 0, pos;
    char path[64];

    for (p = 0; p < 4; p++)
        g_player_type[p] = (char)saved_type[p];
    for (p = 0; p < 4; p++)
        if ((i32)best > g_best_lap[p])
            best = (i16)g_best_lap[p];
    for (p = 0; p < 4; p++) {
        g_player_money[p] += g_rule_race_money;
        if ((i32)best == g_best_lap[p]) {             /* fastest lap bonus */
            g_player_points[p] += (signed char)g_fastest_lap_points;
            g_player_money[p] += g_rule_place_money;
        }
    }
    for (p = 0; p < 4; p++) {
        g_finish_pos[p] = 0;
        if (g_player_type[p] == 0 || g_profile_level[g_slot_profile[p]] > 100 ||
            g_best_lap[p] >= 30000)
            continue;
        shown = 1;
        if (player_has_upgrade_over4((char)p))
            continue;
        pos = 0;
        for (i = 1; i < 11; i++) {
            if ((i32)g_top10[i].time > g_best_lap[p] || g_top10[i].time == 0) {
                g_finish_pos[p] = (char)i;
                pos = (char)i;
                g_top10_race_count++;
                break;
            }
        }
        if (g_finish_pos[p] != 0)
            for (i = 0; i < p; i++)
                if (g_finish_pos[i] > 0 && g_finish_pos[p] < g_finish_pos[i])
                    g_finish_pos[i]++;
        if (pos == 0)
            continue;
        for (i = 9; i >= pos; i--)
            memcpy(&g_top10[i + 1], &g_top10[i], sizeof(Top10Entry));
        for (i = 0; i < 20; i++)
            g_top10[pos].name[i] = g_profile_names[g_slot_profile[p]][i];
        g_top10[pos].time = (i16)g_best_lap[p];
        g_top10[pos].day = (char)g_date_day;
        g_top10[pos].month = (char)g_date_month;
        g_top10[pos].year = g_date_year;
        g_top10[pos].car_plus1 = (char)(g_player_car[p] + 1);
        g_top10[pos].player_type_plus2 = g_player_type[p] + 2;
        record = -1;
        shown = 1;
    }
    if (shown) {
        copy_screen_page(g_x_visible_page_offs, g_x_hidden_page_offs);
        swap_pages();
        tint_screen_rect(0x23, 0x4b, 0x10e, 0xb4, 10, 10, 30, 75, g_cur_palette, g_x_visible_page_offs);
        draw_top10_list(0x28, 0x37);
        swap_pages();
        x_page_flip(0, 0);
        if (!net_replay_active())   /* sdlnet: a replay doesn't wait for keys */
            wait_key_or_joystick();
        x_page_flip(0, 0);
    }
    if (record) {
        strcpy(path, g_track_dir);
        strcat(path, file_list_entry(g_track_names, track_index));
        strcat(path, ".SS");
        top10_save(path);
    }
    return best;
}

/* 1413:9f82 - run one race on track_name (index track_index in the track list) */
i16 play_race(char * track_name, i16 track_index)
{
    char p, upgrades_available = 0;
    i16 i, res, best;
    i16 saved_type[4];
    byte *img_lights, *img_light2, *img_light3, *img_flag;
    i16 lx, ly, id;
    signed char ldir, key;

    sprite_free_all();
    for (p = 0; p < 4; p++) {
        g_hud_bar_image[p] = malloc(0xcc);
        g_hud_bg_image[p] = malloc(0x568);
        if (g_hud_bg_image[p] == NULL)
            fatal_error("OoM [plr_bg]");
        for (i = 0; i < 13; i++)
            if (tuning_part_price(p, (char)i) > 0)
                upgrades_available = 1;
    }
    if (upgrades_available && !net_skip_shop()) {
        net_shop_begin();           /* sdlnet: online - identical RNG for the AI purchases */
        palette_fade(90, 0, 2, g_cur_palette);
        tuning_shop();
    }
    net_race_sync(track_name, upgrades_available); /* sdlnet: identical race setup + RNG on every machine */
    for (p = 0; p < 4; p++) {
        PlayerState *ps = &g_player_state[p];
        i32 cap = (i32)g_car_fuel_tank[p] * (i32)g_rule_fuel / 10;
        cap = cap * ((i32)g_player_upgrades[p][2] + 46);
        ps->fuel_capacity = cap * 72 / 100;
        ps->fuel = ps->fuel_capacity - 1;
        saved_type[p] = g_player_type[p];
        ps->sprite_id = 0;
        if (g_player_type[p] != 0)
            ps->sprite_id = sprite_create_anim((void **)g_car_sprites[p], 16);
    }
    reset_players_race_state();

    if (*track_name != 0 && g_playlist_pos < g_settings.playlist_count) {
        g_track_surface_hi_map = malloc(0xfe84);
        if (g_track_surface_hi_map == NULL)
            fatal_error("Out of memory [buffer10]");
        res = (signed char)load_track(track_name);
        if (res != 0) {
            x_rect_fill_clipped(0x19, 0x50, 0x127, 0x78, 0, g_x_visible_page_offs);
            font_print(0xa0, 0x55, track_name, g_font_main, 1, g_x_visible_page_offs);
            if (res == 2) {
                font_print(0xa0, 0x5f, "SORRY BUT OLD TRACKS ARE NOT COMPATIBLE", g_font_main, 1,
                           g_x_visible_page_offs);
                font_print(0xa0, 0x69, "WITH THE UNREGISTERED VERSION.", g_font_main, 1,
                           g_x_visible_page_offs);
            } else {
                font_print(0xa0, 0x5f, "TRACK IS IN THE WRONG FORMAT", g_font_main, 1,
                           g_x_visible_page_offs);
                font_print(0xa0, 0x69, "CONVERT OLD TRACKS WITH SSHELP (SSHELP -C)", g_font_main, 1,
                           g_x_visible_page_offs);
            }
            kbd_wait_key(0);
            fatal_error(track_name);
        }
        for (p = 0; p < 4; p++)
            sprite_set(g_player_state[p].sprite_id, (i16)(g_player_x[p] / 100) - 3,
                       (i16)(g_player_y[p] / 100) - 3, 0, 0, 0, 0, 0,
                       (byte)(g_player_heading[p] / HEADING_STEP), 0, 0, 1, 3);
        create_block_sprites();
        xms_put_image(g_4d95, 0, 0xb8, 0, 0, 0, 0, g_x_visible_page_offs);
        if ((signed char)g_03be <= 0)
            draw_track_name_and_record();
        g_447a = palette_find_nearest(60, 60, 35, g_palette_main);
        g_447b = palette_find_nearest(50, 50, 70, g_palette_main);
        build_player_color_gradients();
        for (p = 0; p < 4; p++) {
            if (g_player_type[p] != 0) {
                x_get_pbm(p * 0x3c + 0x5a, 0xba, 0x32, 0x16, g_hud_bg_image[p], g_x_visible_page_offs);
                x_get_pbm(p * 0x3c + 0x5a, 0xc0, 0x10, 8, g_hud_bar_image[p], g_x_visible_page_offs);
            }
            draw_player_hud(p);
        }
        g_sprite_depth_map = g_track_height_map;
        g_sprite_zmode = 1;
        sprite_init_screen();
        sprite_load("/lahto1.@I", (void **)&img_lights, 3);
        sprite_load("/", (void **)&img_light2, 3);
        sprite_load("/", (void **)&img_light3, 3);
        sprite_load("/", (void **)&img_flag, 3);

        /* start lights next to grid position 1 */
        lx = (i16)(g_player_x[1] / 100) + 30;
        ly = (i16)(g_player_y[1] / 100) - 30;
        if (lx > 240)
            lx = (i16)(g_player_x[1] / 100) - 90;
        if (ly < 20)
            ly = 20;
        id = sprite_create(img_flag);
        ldir = 20;
        if (lx < 130)
            ldir = -20;
        sprite_set(id, lx, ly, 0, 0, ldir, 0, 0, 0, 0, 0, 1, 3);
        g_sprites[id].lifetime = 30;
        g_sprites[id].layer = 10;
        if (g_rule_weapons != 0) {
            id = sprite_create(g_2836);
            sprite_set(id, 15, 15, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3);
            g_sprites[id].lifetime = 200;
            g_sprites[id].vx = -4;
        }
        sprites_update_and_draw(0);
        x_put_masked_pbm(lx, ly, img_lights, g_x_visible_page_offs);
        palette_fade(0, 100, 3, g_palette_main);

        if (g_num_players > 0) {
            if (g_03be == 0 && !net_replay_active() && !g_net_online)
                key = (signed char)wait_key_or_joystick();
            else
                key = 0x44;
            if (key != 0x01 && key != 0x43 && key != 0x44 && key != 0x3b) {
                x_put_masked_pbm(lx, ly, img_light2, g_x_visible_page_offs);
                snd_play_sample(SAMPLE(1), 0, 0x46);
                delay_ms(400);
                x_put_masked_pbm(lx, ly, img_light3, g_x_visible_page_offs);
                snd_play_sample(SAMPLE(1), 0, 0x46);
                delay_ms(500);
                snd_play_sample(SAMPLE(1), 0, 0x50);
                snd_set_channel_freq(snd_play_sample(SAMPLE(1), 0, 0x46), 13000);
            }
            free(img_lights);
            free(img_light2);
            free(img_light3);
            if (g_last_scancode == 1)
                g_last_scancode = 0x43;
            for (i = 0; i < 4; i++) {
                g_player_controls[i].accel = 0;
                g_player_controls[i].brake = 0;
                g_player_controls[i].left = 0;
                g_player_controls[i].right = 0;
                g_player_controls[i].fire = 0;
            }
            g_sprite_clip_height = 0xb8;
            for (i = 0; i < 4; i++) {
                if (g_player_type[i] != 0)
                    g_player_sound_channel[i] =
                        snd_play_sample(SAMPLE(g_car_engine_sample[(signed char)g_player_car[i]]), 1, 100);
                else
                    g_player_sound_channel[i] = 0;
            }
            g_race_laps = g_settings.laps.value;
            net_race_ready();       /* sdlnet: online - wait until every machine has loaded */
            if (!g_net_abort)
                race_main_loop();
            palette_fade(100, 100, 0, g_palette_main);
            sprite_free_all();
            free(img_flag);
            snd_stop_all();
            nosound();
        }
        free(g_track_surface_hi_map);
    }

    opl_silence_channels();
    for (p = 0; p < 4; p++) {
        free(g_hud_bg_image[p]);
        free(g_hud_bar_image[p]);
    }
    if (g_03be != 0) {
        reset_players_race_state();
        xms_put_image(g_447c, 0, 0, 0, 0, 0, 0, g_x_visible_page_offs);
        return 0;
    }

    best = score_race(track_index, saved_type);
    if (g_net_online) {             /* sdlnet: the owner decides; the players stay as they are */
        if (!g_net_abort && g_playlist_pos < g_settings.playlist_count - 1 && net_intermission())
            g_playlist_pos = g_settings.playlist_count;
        if (g_net_abort)
            g_playlist_pos = g_settings.playlist_count;
        if (g_playlist_pos >= g_settings.playlist_count - 1 && !g_net_abort) {
            palette_fade(100, 0, 2, g_cur_palette);
            for (p = 0; p < 4; p++) {
                if (g_player_points[p] != 0) {
                    show_race_results(g_player_points);
                    break;
                }
            }
        }
        reset_players_race_state();
        return 0;
    }
    setup_race_players(0, -1);
    if (net_skip_shop()) {          /* sdlnet replay: no intermission / results screens */
        reset_players_race_state();
        return 0;
    }
    if (g_playlist_pos < g_settings.playlist_count - 1 && intermission_menu(best) != 0)
        g_playlist_pos = g_settings.playlist_count;
    if (g_playlist_pos >= g_settings.playlist_count - 1) {
        palette_fade(100, 0, 2, g_cur_palette);
        for (p = 0; p < 4; p++) {
            if (g_player_points[p] != 0) {
                show_race_results(g_player_points);
                break;
            }
        }
        xms_put_image(g_447c, 0, 0, 0, 0, 0, 0, g_x_visible_page_offs);
    }
    reset_players_race_state();
    return 0;
}
