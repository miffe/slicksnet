/*
 * tuning.c - tuning shop (buy/sell car parts and weapons between races), part prices and
 * availability, AI upgrade buying, car performance from upgrades, per-player physics
 * coefficients (segment 1fcc).
 */
#include "slicks.h"

#define NUM_PARTS           13
#define NUM_PLAYERS         4
#define FIRST_WEAPON        5
#define PRICE_STEP_PCT      108     /* tuning parts get 8 % dearer per level */
#define MAX_PRICE           32000L
#define NUM_PERF_STATS      7

/* keyboard scancodes */
#define KEY_ESC     0x01
#define KEY_BKSP    0x0e
#define KEY_ENTER   0x1c
#define KEY_SPACE   0x39
#define KEY_F1      0x3b
#define KEY_F9      0x43
#define KEY_F10     0x44
#define KEY_SCROLL  0x46
#define KEY_UP      0x48
#define KEY_LEFT    0x4b
#define KEY_RIGHT   0x4d
#define KEY_DOWN    0x50
#define KEY_DEL     0x53

/* ---- globals owned by this module ---- */
char g_weapon_size[8] = {1, 1, 1, 3, 2, 4, 1, 3};  /* DS:00c7 (was g_00c7) capacity units per weapon */
byte g_registered;                          /* DS:05cf */
char g_part_names[NUM_PARTS][15] = {        /* DS:15e7 */
    "ENGINE", "TIRES", "STEERING", "SHIELD", "FUEL TANK", "MACHINE GUN", "SHOTGUN", "RIFLE",
    "MINE", "BACK GUN", "MISSILE", "FLAMER", "TIME BOMB"
};
byte g_part_flags[NUM_PARTS] = {1, 1, 1, 5, 9, 2, 2, 2, 2, 2, 2, 0x12, 0x12};   /* DS:16aa */
byte g_part_capacity[NUM_PARTS] = {1, 1, 1, 1, 1, 5, 5, 5, 1, 5, 1, 5, 1};      /* DS:16b7 */
i16 g_part_price[NUM_PARTS] = {300, 300, 200, 200, 200, 1000, 800, 300, 250, 500, 1500, 400, 300}; /* DS:16c4 */
char g_part_max_level[NUM_PARTS] = {20, 20, 20, 20, 20, 100, 50, 50, 10, 80, 10, 100, 10};  /* DS:16de */
i16 g_car_phys_4db9[4];                     /* DS:4db9 */
i16 g_car_phys_4dc1[4];                     /* DS:4dc1 */
i16 g_car_phys_4dc9[4];                     /* DS:4dc9 */
i16 g_car_phys_4dd1[4];                     /* DS:4dd1 */
i16 g_car_phys_4dd9[4];                     /* DS:4dd9 */
i16 g_car_phys_4de1[4];                     /* DS:4de1 */
i16 g_car_phys_4de9[4];                     /* DS:4de9 */
i16 g_car_phys_4df1[4];                     /* DS:4df1 */
i16 g_car_phys_4df9[4];                     /* DS:4df9 */
i16 g_car_phys_4e01[4];                     /* DS:4e01 */
i16 g_player_upgrades[NUM_PLAYERS][NUM_PARTS];  /* DS:6320 */

/* DS:0132 weapon capacity of each car type */
static char s_car_weapon_capacity[10] = {5, 6, 4, 3, 9, 5, 20, 10, 4, 3};
/* DS:010f ammo refill price of the weapons (parts 5..12) once owned */
static i16 s_refill_price[NUM_PARTS - FIRST_WEAPON] = {20, 30, 15, 250, 20, 500, 10, 200};

/* 1fcc:0037 - weapon capacity left on the player's car if `part` were bought too (>= 0) */
i16 car_free_weapon_capacity(char player, char part)
{
    i16 free_units;
    i16 i;
    char weapon;

    free_units = s_car_weapon_capacity[(int)(char)g_player_car[(int)player]];
    weapon = 0;
    for (i = 0; i < NUM_PARTS; i++) {
        if (g_part_flags[i] & PART_WEAPON) {
            if (g_player_upgrades[(int)player][i] > 0 || part == i)
                free_units -= g_weapon_size[(int)weapon];
            weapon++;
        }
    }
    if (free_units < 0)
        free_units = 0;
    return free_units;
}

/* 1fcc:2d99 - engine or tires upgraded above level 4 */
byte player_has_upgrade_over4(char player)
{
    i16 i;

    for (i = 0; i < 2; i++)
        if (g_player_upgrades[(int)player][i] > 4)
            return 1;
    return 0;
}

/*
 * 1fcc:2dc7 - price of the next unit of part for player: -1 = not for sale (no player, or
 * disabled by the rules), 0 = maxed out / registered only / no room for another weapon.
 */
i16 tuning_part_price(char player, char part)
{
    byte flags;
    i32 price;
    i16 level;

    if (g_player_type[(int)player] == 0)
        return -1;
    if (g_player_upgrades[(int)player][(int)part] >= g_part_max_level[(int)part])
        return 0;
    flags = g_part_flags[(int)part];
    if ((flags & PART_TUNING) && g_rule_tuning == 0)
        return -1;
    if ((flags & PART_WEAPON) && g_rule_weapons == 0)
        return -1;
    if ((flags & PART_NEEDS_DAMAGE) && g_rule_damage == 0)
        return -1;
    if ((flags & PART_NEEDS_FUEL) && g_rule_fuel == 0)
        return -1;
    if ((flags & PART_REGISTERED) && (char)g_registered == 0)
        return 0;
    if (flags & PART_TUNING) {
        price = g_part_price[(int)part];
        for (level = 0; level < g_player_upgrades[(int)player][(int)part]; level++) {
            price = price * PRICE_STEP_PCT / 100;
            if (price > MAX_PRICE)
                price = MAX_PRICE;
        }
        return (i16)price;
    }
    if (!(flags & PART_WEAPON))
        return -1;
    if (g_player_upgrades[(int)player][(int)part] != 0)
        return s_refill_price[part - FIRST_WEAPON];
    if ((char)car_free_weapon_capacity(player, part) > 0)
        return g_part_price[(int)part];
    return 0;
}

/* 1fcc:30d8 - per-player physics coefficients (base constants minus the car sprite offset) */
void init_player_offsets(char player)
{
    i16 ofs;

    ofs = g_car_sprite_offset[(int)player];
    g_car_phys_4dc9[(int)player] = 0x7dd4 - ofs;
    g_car_phys_4de9[(int)player] = 0x7ee9 - ofs;
    g_car_phys_4db9[(int)player] = 0x7c31 - ofs;
    g_car_phys_4dc1[(int)player] = (i16)0x8000 - ofs;
    g_car_phys_4df1[(int)player] = 0x7ffc - ofs;
    g_car_phys_4e01[(int)player] = -0x7ee8 - ofs;
    g_car_phys_4dd1[(int)player] = 0x7dc2 - ofs;
    g_car_phys_4df9[(int)player] = 0x7db5 - ofs;
    g_car_phys_4dd9[(int)player] = 0x7bd7 - ofs;
    g_car_phys_4de1[(int)player] = 0x7bdd - ofs;
}

/* 1fcc:41b3 - the n-th part that is for sale (judged for player 0), or -1 */
char tuning_nth_available_part(char n)
{
    i16 found;
    i16 part;

    found = 0;
    for (part = 0; part < NUM_PARTS; part++) {
        if (tuning_part_price(0, (char)part) >= 0) {
            if (found >= n)
                return (char)part;
            found++;
        }
    }
    return -1;
}

/* 1fcc:41ec - computer players buy random parts until they can't afford the cheapest one */
void ai_buy_upgrades(void)
{
    char player;
    uint cheapest;
    uint price;
    uint part;

    for (player = 0; player < NUM_PLAYERS; player++) {
        if (g_player_type[(int)player] <= 0)
            continue;
        do {
            cheapest = 0xffff;
            for (part = 0; part < NUM_PARTS; part++) {
                price = tuning_part_price(player, (char)part) / 10;
                if (price != 0 && price < cheapest)
                    cheapest = price;
            }
            if (cheapest == 0xffff)
                cheapest = 0;
            part = rnd(15);
            if (part > 12)
                part = 1;               /* tires are bought more often */
            price = tuning_part_price(player, (char)part) / 10;
            if (price != 0 && price <= (uint)g_player_money[(int)player]) {
                g_player_upgrades[(int)player][part]++;
                g_player_money[(int)player] -= price;
            }
        } while (cheapest <= (uint)g_player_money[(int)player] && cheapest != 0);
    }
}

/*
 * 1fcc:42c3 - draw the shop columns (one per present player: money, and per part row the
 * level, level bar and price). only_player / only_row (1-based, <0 = all) limit the redraw.
 * Returns the player index shown in column sel_col.
 */
char tuning_draw_columns(char sel_col, char sel_row, char only_player, char only_row, char rows,
                         char hl_color, char bar_color)
{
    char col;
    char sel_player;
    i16 player;
    i16 row;
    i16 y;
    i16 x;
    i16 price;
    char part;
    char bar;

    col = 0;
    sel_player = 0;     /* (uninitialised in the original when sel_col has no player) */
    for (player = 0; player < NUM_PLAYERS; player++) {
        if (g_slot_profile[player] == 0)
            continue;
        x = col * 40;
        if (only_player < 0 || only_player == player + 1) {
            y = 38 - ((char)g_num_players - col) * 7;
            x_put_pbm_region(0, 0, x + 85, y, 30, 7, g_track_height_map, g_x_visible_page_offs);
            font_print_int(x + 106, y, g_player_money[player], g_font_2, 2, g_x_visible_page_offs);
            for (row = 0; row < rows; row++) {
                if (only_row >= 0 && only_row != row + 1)
                    continue;
                part = tuning_nth_available_part((char)row);
                price = tuning_part_price((char)player, part);
                if (sel_row == row && col == sel_col) {
                    x_put_pbm_region(0, 0, x + 115, row * 10 + 38, 35, 5, g_track_height_map,
                                     g_x_visible_page_offs);
                    x_rect_fill_clipped(x + 115, row * 10 + 39, x + 150, row * 10 + 47, hl_color,
                                        g_x_visible_page_offs);
                } else {
                    x_put_pbm_region(0, 0, x + 114, row * 10 + 38, 37, 10, g_track_height_map,
                                     g_x_visible_page_offs);
                }
                if (g_player_upgrades[player][(int)part] > 0)
                    font_print_int(x + 138, row * 10 + 40, g_player_upgrades[player][(int)part],
                                   g_font_main, 1, g_x_visible_page_offs);
                bar = (char)(g_player_upgrades[player][(int)part] * 8 / g_part_max_level[(int)part]);
                x_rect_fill_clipped(x + 115, row * 10 + 47 - bar, x + 118, row * 10 + 47, bar_color,
                                    g_x_visible_page_offs);
                if (price > 0) {
                    if ((g_part_flags[(int)part] & PART_WEAPON) &&
                        g_player_upgrades[player][(int)part] > 0)
                        price *= g_part_capacity[(int)part];   /* refill: price per full load */
                    font_print_int(x + 114, row * 10 + 38, price / 10, g_font_2, 0,
                                   g_x_visible_page_offs);
                }
            }
        }
        if (col == sel_col)
            sel_player = (char)player;
        col++;
    }
    /* the ">>" (exit) item below the parts */
    x_put_pbm_region(0, 0, 115, rows * 10 + 42, 38, 11, g_track_height_map, g_x_visible_page_offs);
    if (sel_row >= rows)
        draw_bevel_panel(115, rows * 10 + 42, 35, 10, 50, 10, 10, g_x_visible_page_offs);
    font_print(133, rows * 10 + 44, ">>", g_font_main, 1, g_x_visible_page_offs);
    return sel_player;
}

/* 1fcc:460e - next human player from cur in direction dir (cur if none) */
char tuning_next_human(char cur, char dir)
{
    char p;

    p = cur;
    if (dir < 0) {
        do {
            if (--p < 0)
                return cur;
        } while (g_player_type[(int)p] >= 0 || !net_slot_local(p));    /* sdlnet: online - own humans */
    } else {
        do {
            if (++p > 3)
                return cur;
        } while (g_player_type[(int)p] >= 0 || !net_slot_local(p));
    }
    return p;
}

/* 1fcc:4655 - the tuning shop between races. Returns nonzero when left normally
 * (F10 = end the championship: playlist position set to the end). */
char tuning_shop(void)
{
    uchar remap[256];
    char image_name[11];
    char saved_05ce;
    char row;
    char rows;
    byte hl_color;
    byte bar_color;
    char cur;
    char only_row;
    char only_player;
    char done;
    char part;
    char shop_player;
    char n;
    char col;
    i16 i;
    i16 p;
    i16 y;
    i32 price;
    Image16 *img;

    saved_05ce = (char)g_05ce;
    g_05ce = 1;
    sprite_load("/tuning.@I", (void **)&g_track_height_map, SPR_SEQUENTIAL);
    x_put_pbm(0, 0, g_track_height_map, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(55, 55, 30, g_palette_tune), g_font_main, 0);
    font_set_color(palette_find_nearest(60, 60, 20, g_palette_tune), g_font_2, 0);
    font_print(3, 193, "\x1b\x1a\x18\x19: SELECT  ENTER: BUY  BACKSPACE: SELL  ESC: EXIT  F10: END GAME",
               g_font_2, 0, g_x_visible_page_offs);
    font_print_int(284, 3, g_playlist_pos + 1, g_font_main, 2, g_x_visible_page_offs);
    font_print_int(293, 3, g_settings.playlist_count, g_font_main, 0, g_x_visible_page_offs);
    font_print(286, 3, "/", g_font_main, 0, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(59, 59, 42, g_palette_tune), g_font_main, 0);
    build_tint_remap(g_palette_tune, remap, 10, 10, 30, 50);
    row = 0;
    rows = 0;
    hl_color = palette_find_nearest(50, 10, 10, g_palette_tune);
    bar_color = palette_find_nearest(70, 70, 10, g_palette_tune);

    /* part rows: name, picture, greyed cells for all players */
    for (i = 0; i < 100; i++) {
        part = tuning_nth_available_part((char)i);
        if (part < 0)
            continue;
        font_print(97, row * 10 + 40, g_part_names[(int)part], g_font_main, 2, g_x_visible_page_offs);
        if ((g_part_flags[(int)part] & PART_REGISTERED) && (char)g_registered == 0) {
            remap_screen_rect(62, row * 10 + 38, 76, row * 10 + 43, remap, g_x_visible_page_offs);
            font_print(75, row * 10 + 38, "REGISTER!", g_font_2, 6, g_x_visible_page_offs);
        }
        strcpy(image_name, "/vir__.@16");
        image_name[4] = (char)(part / 10 + '0');
        image_name[5] = (char)(part % 10 + '0');
        g_cur_palette = g_palette_tune;
        img = load_image16(image_name, 2);
        put_image16(98, row * 10 + 40, img, g_x_visible_page_offs);
        free(img);
        for (n = 0; n < (char)g_num_players; n++)
            remap_screen_rect(n * 40 + 115, row * 10 + 39, n * 40 + 150, row * 10 + 47, remap,
                              g_x_visible_page_offs);
        row++;
        rows++;
    }

    /* column headers: car picture and player name */
    font_set_color(palette_find_nearest(40, 40, 75, g_palette_tune), g_font_2, 0);
    col = 0;
    for (p = 0; p < NUM_PLAYERS; p++) {
        if (g_slot_profile[p] <= 0)
            continue;
        y = 38 - ((char)g_num_players - col) * 7;
        remap_screen_rect(col * 40 + 115, y, col * 40 + 117, 40, remap, g_x_visible_page_offs);
        put_image16(col * 40 + 106, y, g_car_images16[(int)(char)g_player_car[p]],
                    g_x_visible_page_offs);
        font_print(col * 40 + 115, y, g_profile_names[g_slot_profile[p]], g_font_main, 0,
                   g_x_visible_page_offs);
        col++;
    }
    row = 0;
    palette_fade(0, 100, 3, g_palette_tune);
    x_get_pbm(0, 0, 320, 200, g_track_height_map, g_x_visible_page_offs);
    ai_buy_upgrades();

    cur = tuning_next_human(-1, 1);
    only_row = -1;
    only_player = -1;
    done = 0;
    shop_player = 0;
    part = 0;
    while (!done) {
        if (only_row != 0 || only_player != 0) {
            shop_player = tuning_draw_columns(cur, row, only_player, only_row, rows, hl_color,
                                              bar_color);
            part = tuning_nth_available_part(row);
            only_row = 0;
            only_player = 0;
            done = 1;                   /* nothing to do without human players */
            for (p = 0; p < NUM_PLAYERS; p++)
                if (g_player_type[p] < 0 && net_slot_local(p))
                    done = 0;
        }
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        switch (kbd_get_key(2)) {
        case KEY_F1:
            help_show("tuning");
            break;
        case KEY_F10:
            g_playlist_pos = g_settings.playlist_count;
            done = 1;
            break;
        case KEY_ESC:
        case KEY_F9:
            done = 1;
            break;
        case KEY_LEFT:
            if (cur > 0) {
                only_player = -1;
                only_row = row + 1;
                cur = tuning_next_human(cur, -1);
            }
            break;
        case KEY_RIGHT:
            if (cur < (char)g_num_players - 1) {
                cur = tuning_next_human(cur, 1);
                only_row = row + 1;
                only_player = -1;
            }
            break;
        case KEY_UP:
            if (row > 0) {
                row--;
                only_row = -1;
                only_player = cur + 1;
            }
            break;
        case KEY_DOWN:
            if (row < rows) {
                row++;
                only_row = -1;
                only_player = cur + 1;
            }
            break;
        case KEY_ENTER:
        case KEY_SPACE:
            if (row >= rows) {
                done = 1;               /* ">>" */
                break;
            }
            /* buy up to capacity units (a new weapon: just the weapon itself) */
            for (n = 0; n < (char)g_part_capacity[(int)part]; n++) {
                price = tuning_part_price(shop_player, part) / 10;
                if (price > 0 && (i32)g_player_money[(int)shop_player] >= price) {
                    g_player_money[(int)shop_player] -= (i16)price;
                    g_player_upgrades[(int)shop_player][(int)part]++;
                    only_row = -1;
                    only_player = cur + 1;
                    if ((g_part_flags[(int)part] & PART_WEAPON) &&
                        g_player_upgrades[(int)shop_player][(int)part] == 1)
                        break;
                }
            }
            break;
        case KEY_BKSP:
        case KEY_DEL:
            /* sell one unit for half the (new) price */
            if (g_player_upgrades[(int)shop_player][(int)part] > 0 && row < rows) {
                g_player_upgrades[(int)shop_player][(int)part]--;
                g_player_money[(int)shop_player] += tuning_part_price(shop_player, part) / 20;
                only_row = -1;
                only_player = cur + 1;
            }
            break;
        case KEY_SCROLL:
            take_screenshot("TUNING");
            break;
        }
    }
    sprite_free_all();
    g_068a = 3;
    g_05ce = saved_05ce;
    return done;
}

/* 1fcc:58dc - car performance values for player from the tuning levels (interpolated table) */
void calc_player_car_stats(char player)
{
    /* DS:17cf: upgrade part driving each of the 7 values */
    static char stat_part[NUM_PERF_STATS] = {1, 1, 0, 0, 0, 3, 1};
    /* DS:17d6: value at levels 0,4,8,12,16,20 (+1 pad: level 20 reads one past a row with
     * weight 0, the original read the next local/row) */
    static i16 stat_table[NUM_PERF_STATS * 6 + 1] = {
         99, 103, 107, 111, 115, 118,
         72,  18,   4, -10, -26, -40,
        110, 100,  93,  86,  80,  75,
        103,  99,  95,  91,  87,  84,
         90, 100, 110, 118, 125, 125,
        110, 100,  80,  60,  45,  30,
        100, 104, 108, 112, 116, 120,
        0
    };
    i16 stat;
    i16 level;
    i16 frac;
    i16 idx;

    for (stat = 0; stat < NUM_PERF_STATS; stat++) {
        level = g_player_upgrades[(int)player][(int)stat_part[stat]];
        idx = stat * 6 + level / 4;
        frac = level % 4;
        g_car_perf[(int)player][stat] = (stat_table[idx] * (4 - frac) + stat_table[idx + 1] * frac) / 4;
    }
}
