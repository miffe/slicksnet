/*
 * profiles.c - player profiles (parallel 100-entry arrays), SLICKS.PLR loading,
 * race player setup and the players menu (segment 1fcc).
 */
#include "slicks.h"

#define PLR_MAGIC           0x97
#define BUILTIN_PROFILES    3       /* 0 = <NONE>, 1 = COMPUTER, 2 = DEFAULT */
#define PROFILE_CODE_BIAS   0x28
#define MIN_LEVEL           10
#define DEFAULT_LEVEL       100

/* ---- globals owned by this module ---- */
byte g_profile_colors[100][6] = {           /* DS:0159 two RGB (6-bit) car colours per profile */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x14, 0x08, 0x2d, 0x28, 0x30, 0x3c},
    {0x20, 0x00, 0x00, 0x3f, 0x2d, 0x00}
};
i16 g_profile_count;                        /* DS:2f09 */
char g_profile_names[100][21];              /* DS:2f0b */
byte g_profile_flags[100];                  /* DS:373f */
byte g_profile_level[100];                  /* DS:37a3 */
byte g_profile_car[100];                    /* DS:3807 */
ProfileStats g_profile_stats[100];          /* DS:386b */
i16 g_car_count;                            /* DS:4512 number of car types (was g_4512, an i16) */

/* 1fcc:13d5 - copy all profile data from slot src to slot dst. strcpy (not a fixed-size copy)
 * on purpose: the bytes after the NUL end up in SLICKS.PLR. Callers never pass dst == src. */
#pragma GCC diagnostic push
#ifndef __clang__
#pragma GCC diagnostic ignored "-Wrestrict"    /* GCC only */
#endif
void profile_copy(i16 dst, i16 src)
{
    i16 i;

    strcpy(g_profile_names[dst], g_profile_names[src]);
    strcpy(g_profile_code[dst], g_profile_code[src]);
    g_profile_43bf[dst] = g_profile_43bf[src];
    for (i = 0; i < 10; i++)
        ((i16 *)&g_profile_stats[dst])[i] = ((i16 *)&g_profile_stats[src])[i];
    for (i = 0; i < 6; i++)
        g_profile_colors[dst][i] = g_profile_colors[src][i];
    g_profile_flags[dst] = g_profile_flags[src];
    g_profile_car[dst] = g_profile_car[src];
}
#pragma GCC diagnostic pop

/* 1fcc:1499 - next profile in direction dir that is shared or not used by any slot (index if none) */
i16 profile_find_next(i16 index, signed char dir)
{
    i16 p;
    char used;
    i16 slot;

    p = index;
    do {
        p += dir;
        if (p < 0 || p >= g_profile_count)
            return index;
        if (g_profile_flags[p] & PROFILE_SHARED)
            return p;
        used = 0;
        for (slot = 0; slot < 4; slot++)
            if (g_slot_profile[slot] == p)
                used = 1;
    } while (used);
    return p;
}

/* 1fcc:2f0d - set up the three built-in profiles */
void profiles_init_defaults(void)
{
    strcpy(g_profile_names[0], "<NONE>");
    strcpy(g_profile_names[1], "COMPUTER");
    g_profile_flags[0] = 7;
    g_profile_flags[1] = 7;
    g_profile_car[1] = (byte)(g_car_count + 1);     /* random car in every race */
    g_profile_level[1] = DEFAULT_LEVEL;
    strcpy(g_profile_names[2], "DEFAULT");
    g_profile_flags[2] = 6;
    g_profile_car[2] = (byte)g_car_count;           /* random car */
    g_profile_level[2] = DEFAULT_LEVEL;
}

/* 1fcc:393c - load the user profiles from SLICKS.PLR (after the 3 built-ins) */
void load_profiles(void)
{
    FILE *fp;
    i16 i;
    i16 j;

    g_profile_count = BUILTIN_PROFILES;
    fp = fopen("SLICKS.PLR", "rb");
    /* the original called fgetc/fclose on a NULL FILE* when the file is missing */
    if (fp != NULL) {
        if (fgetc(fp) == PLR_MAGIC) {
            g_profile_count += fread_word_be(fp);
            for (i = BUILTIN_PROFILES; i < g_profile_count; i++) {
                for (j = 0; j < 21; j++)
                    g_profile_names[i][j] = (char)fgetc(fp);
                for (j = 0; j < 9; j++)
                    ((i16 *)&g_profile_stats[i])[j] = fread_word_be(fp);
                fgetc(fp);
                g_profile_level[i] = (byte)fgetc(fp);
                for (j = 0; j < 9; j++)
                    g_profile_code[i][j] = (char)fgetc(fp) - PROFILE_CODE_BIAS;
                g_profile_car[i] = (byte)fgetc(fp);
                g_profile_flags[i] = (byte)fgetc(fp);
                for (j = 0; j < 6; j++)
                    g_profile_colors[i][j] = (byte)fgetc(fp);
            }
        }
        fclose(fp);
    }
    for (i = 0; i < g_profile_count; i++)
        if (g_profile_level[i] < MIN_LEVEL)
            g_profile_level[i] = DEFAULT_LEVEL;
}

/*
 * 1fcc:3ac0 - set up the 4 race players from the slot profiles: player type, colours, car
 * (car_mode 0 = keep current car, >0 = use profile car / random, <0 = random only for
 * "random in every track" profiles), load the car data, and build the human player table.
 */
void setup_race_players(char no_computer, signed char car_mode)
{
    i16 slot;
    i16 humans;
    i16 i;
    i16 profile;
    byte car;

    g_num_players = 0;
    humans = 0;
    for (slot = 0; slot < 4; slot++) {
        profile = g_slot_profile[slot];
        if (profile >= g_profile_count)
            profile = 0;
        g_player_type[slot] = 0;
        if (profile > 0) {
            g_player_type[slot] = -1;
            if (g_profile_flags[profile] & PROFILE_COMPUTER) {
                if (no_computer)
                    g_player_type[slot] = 0;
                else
                    g_player_type[slot] = 1;
            }
            car = g_profile_car[profile];
            for (i = 0; i < 6; i++)
                g_player_colors[slot][i] = g_profile_colors[profile][i];
            if ((i16)car >= g_car_count) {
                /* random car: car_count = once, car_count+1 = in every track */
                if (car_mode > 0 || (car_mode < 0 && (i16)car >= g_car_count + 1)) {
                    if (rnd(100) < 40)
                        g_player_car[slot] = 0;
                    else
                        g_player_car[slot] = (byte)rnd(g_car_count);
                }
            } else if (car_mode != 0 && (i16)car < g_car_count) {
                g_player_car[slot] = car;
            } else if ((signed char)g_player_car[slot] >= g_car_count) {
                g_player_car[slot] = 0;
            }
            load_player_car(slot, g_player_car[slot]);
            g_num_players++;
        }
        g_slot_profile[slot] = profile;
        if ((signed char)g_player_type[slot] < 0) {
            g_human_players[humans] = (byte)slot;
            humans++;
        } else {
            for (i = humans; i < 4; i++)
                g_human_players[i] = (byte)slot;
        }
    }
}

/* ------------------------------------------------------------------------------------------
 * Players menu and profile editor (not in the Ghidra function list)
 * ------------------------------------------------------------------------------------------ */

#define KEY_ESC     0x01
#define KEY_Y       0x15
#define KEY_ENTER   0x1c
#define KEY_CTRL    0x1d
#define KEY_A       0x1e
#define KEY_J       0x24
#define KEY_K       0x25
#define KEY_C       0x2e
#define KEY_SPACE   0x39
#define KEY_F1      0x3b
#define KEY_F2      0x3c
#define KEY_F9      0x43
#define KEY_F10     0x44
#define KEY_UP      0x48
#define KEY_LEFT    0x4b
#define KEY_RIGHT   0x4d
#define KEY_DOWN    0x50

#define MAX_PROFILES        100
#define ITEM_ADD            4
#define ITEM_MODIFY         5
#define ITEM_DELETE         6
#define ITEM_EXIT           7

#define EDIT_NAME           0
#define EDIT_TYPE           1
#define EDIT_CAR            2
#define EDIT_COLOR1         3
#define EDIT_COLOR2         4
#define EDIT_DONE           5

static char s_select_menu[] = "SELECT";                     /* modified by list_select_dialog */
static char s_modify_menu[] = "MODIFY,REMOVE,CANCEL";

/* 2c4a:000b (not in the function list; only used here) - show a PCX centred on the visible
 * page (black border when smaller than the screen) */
static char show_pcx(char *filename)
{
    byte *pic;
    i16 x;
    i16 y;

    pic = pcx_load_sprite(filename);
    if (pic == NULL)
        fatal_error("ShowPcx: load error");
    x = 160 - pic[0] * 2;
    y = 100 - pic[1] / 2;
    palette_fade(100, 0, 2, g_cur_palette);
    palette_fade(0, 0, 0, pic);         /* (as in the original: the picture pointer) */
    if (x != 0 || y != 0)
        x_rect_fill_clipped(0, 0, 320, 200, palette_find_nearest(0, 0, 0, g_cur_palette),
                            g_x_visible_page_offs);
    x_put_pbm(x, y, pic, g_x_visible_page_offs);
    free(pic);
    return 0;
}

/* 3018:0005 (not in the function list; only used here) - small RGB picker at x,y with three
 * blinking-cursor bars. Returns 0 (r,g,b updated), 1 cancelled, 2 out of memory. */
static char color_dialog(i16 x, i16 y, char *title, char *r, char *g, char *b, FontHeader *font)
{
    u32 last_tick = 0;    /* (uninitialised in the original) */
    byte *background;
    byte bar_color[3];
    byte bg_color;
    byte color;
    byte old_color;
    char rgb[3];
    char sel;
    char blink;
    char done;
    char level;
    i16 i;
    i16 bar_end;
    i16 key;

    background = malloc(0x9d9);
    if (background == NULL)
        return 2;
    x_get_pbm(x, y, 80, 30, background, g_x_visible_page_offs);
    tint_screen_rect(x, y + 2, x + 77, y + 30, 15, 15, 40, 75, g_cur_palette, g_x_visible_page_offs);
    old_color = font_set_color(palette_find_nearest(60, 50, 20, g_cur_palette), font, 0);
    font_print(x + 3, y, title, font, 0, g_x_visible_page_offs);
    font_set_color(old_color, font, 0);
    g_last_scancode = 0x80;
    sel = 0;
    rgb[0] = *r;
    rgb[1] = *g;
    rgb[2] = *b;
    bar_color[0] = palette_find_nearest(70, 20, 20, g_cur_palette);
    bar_color[1] = palette_find_nearest(20, 70, 20, g_cur_palette);
    bar_color[2] = palette_find_nearest(20, 20, 70, g_cur_palette);
    bg_color = palette_find_nearest(10, 10, 25, g_cur_palette);
    blink = 0;
    done = 0;
    while (!done) {
        for (i = 0; i < 3; i++) {
            bar_end = x + rgb[i] + 10;
            x_rect_fill_clipped(x + 10, y + i * 7 + 8, bar_end, y + i * 7 + 14, bar_color[i],
                                g_x_visible_page_offs);
            color = bg_color;
            if (i == sel) {
                level = blink > 30 ? (char)(90 - blink) : (char)(blink + 30);
                color = palette_find_nearest(level, level, level, g_cur_palette);
                if (BIOS_TICKS != last_tick) {
                    blink += 2;
                    last_tick = BIOS_TICKS;
                }
                if (blink > 60)
                    blink = 0;
            }
            x_rect_fill_clipped(bar_end, y + i * 7 + 8, x + 73, y + i * 7 + 14, color,
                                g_x_visible_page_offs);
        }
        x_rect_fill_clipped(x + 3, y + 8, x + 7, y + 28,
                            palette_find_nearest(rgb[0], rgb[1], rgb[2], g_cur_palette),
                            g_x_visible_page_offs);
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        key = kbd_get_key(3);
        if (key == KEY_UP && sel > 0)
            sel--;
        if (key == KEY_DOWN && sel < 2)
            sel++;
        if (key == KEY_LEFT) {
            rgb[(int)sel] -= 3;
            if (rgb[(int)sel] < 0)
                rgb[(int)sel] = 0;
        }
        if (key == KEY_RIGHT) {
            rgb[(int)sel] += 3;
            if (rgb[(int)sel] > 63)
                rgb[(int)sel] = 63;
        }
        if (key == KEY_ESC)
            done = -1;
        if (key == KEY_SPACE || key == KEY_ENTER)
            done = 1;
    }
    x_put_pbm(x, y, background, g_x_visible_page_offs);
    free(background);
    g_last_scancode = 0x80;
    if (done < 0)
        return 1;
    *r = rgb[0];
    *g = rgb[1];
    *b = rgb[2];
    return 0;
}

/* 1fcc:0db7 (not in the function list) - put profile into slot; a non-shared profile already
 * used by another slot is swapped with this slot's old profile */
void slot_assign_profile(char slot, i16 profile)
{
    i16 other;

    if (!(g_profile_flags[profile] & PROFILE_SHARED)) {
        for (other = 0; other < 4; other++) {
            if (other != slot && g_slot_profile[other] == profile && g_slot_profile[other] > 0)
                g_slot_profile[other] = g_slot_profile[(int)slot];
        }
    }
    g_slot_profile[(int)slot] = profile;
}

/* 1fcc:1399 (not in the function list) - profile list popup at x,y; returns the
 * list_select_dialog result */
i16 select_profile_dialog(i16 sel, i16 x, i16 y)
{
    return list_select_dialog(x, y, x + 150, y + 100, s_select_menu, g_profile_names[0], 21,
                              g_profile_count, sel, g_font_main, 1);
}

/* 1fcc:0e12 (not in the function list) - edit profile (NAME, TYPE, CAR, COLOR1, COLOR2, DONE);
 * is_new initialises it first. Returns 0 if stored (DONE with a name), 1 if cancelled. */
char profile_edit_dialog(i16 profile, char is_new)
{
    char name[21];
    char labels[6][8];
    char types[2][9];
    byte old_color;
    byte label_color;
    byte value_color;
    char sel;
    char redraw;
    char done;
    char i;
    char car;
    i16 max_level;

    old_color = font_set_color(1, g_font_main, 0);
    if (is_new) {
        name[0] = 0;
        for (i = 0; i < 10; i++)
            ((i16 *)&g_profile_stats[profile])[(int)i] = 0;
        for (i = 0; i < 6; i++)
            g_profile_colors[profile][(int)i] = (byte)rnd(64);
        g_profile_flags[profile] = 0;
        g_profile_code[profile][0] = 0;
        g_profile_level[profile] = 100;
    } else {
        strcpy(name, g_profile_names[profile]);
    }
    label_color = palette_find_nearest(60, 60, 40, g_cur_palette);
    value_color = palette_find_nearest(50, 50, 30, g_cur_palette);
    memcpy(labels, "NAME\0\0\0\0TYPE\0\0\0\0CAR\0\0\0\0\0COLOR1\0\0COLOR2\0\0DONE\0\0\0", 48);
    memcpy(types, "HUMAN\0\0\0\0COMPUTER", 18);
    sel = EDIT_NAME;
    redraw = 1;
    done = 0;

    while (!done) {
        /* level 50..100 (150 for computer players or with -ejvb) */
        if (g_profile_level[profile] < 50)
            g_profile_level[profile] = 50;
        max_level = 100;
        if ((g_profile_flags[profile] & PROFILE_COMPUTER) || g_012f)
            max_level = 150;
        if ((i16)g_profile_level[profile] > max_level)
            g_profile_level[profile] = (byte)max_level;

        if (redraw) {
            font_set_color(label_color, g_font_main, 0);
            for (i = 0; i < 6; i++) {
                x_put_pbm_region(0, 0, 120, i * 12 + 100, 200, 12, g_track_height_map,
                                 g_x_visible_page_offs);
                if (i == sel)
                    draw_bevel_panel(120, i * 12 + 100, 50, 11, 50, 10, 10, g_x_visible_page_offs);
                font_print(145, i * 12 + 103, labels[(int)i], g_font_main, 1, g_x_visible_page_offs);
            }
            font_set_color(value_color, g_font_main, 0);
            font_print(180, 103, name, g_font_main, 0, g_x_visible_page_offs);
            font_print(180, 115, types[g_profile_flags[profile] & PROFILE_COMPUTER], g_font_main, 0,
                       g_x_visible_page_offs);
            font_print(266, 115, "%", g_font_main, 0, g_x_visible_page_offs);
            font_print_int(264, 115, g_profile_level[profile], g_font_main, 2, g_x_visible_page_offs);
            car = (char)g_profile_car[profile];
            if (car == g_car_count || car < 0)
                font_print(180, 127, "RANDOM", g_font_main, 0, g_x_visible_page_offs);
            else if (car == g_car_count + 1)
                font_print(180, 127, "RANDOM IN EVERY TRACK", g_font_main, 0, g_x_visible_page_offs);
            else if (car > g_car_count)
                font_print(180, 127, "SELECT ALWAYS", g_font_main, 0, g_x_visible_page_offs);
            else
                put_image16(180, 126, g_car_images16[(int)car], g_x_visible_page_offs);
            x_rect_fill_clipped(180, 138, 191, 149,
                                palette_find_nearest(g_profile_colors[profile][0],
                                                     g_profile_colors[profile][1],
                                                     g_profile_colors[profile][2], g_cur_palette),
                                g_x_visible_page_offs);
            x_rect_fill_clipped(180, 149, 191, 160,
                                palette_find_nearest(g_profile_colors[profile][3],
                                                     g_profile_colors[profile][4],
                                                     g_profile_colors[profile][5], g_cur_palette),
                                g_x_visible_page_offs);
            redraw = 0;
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        switch (kbd_get_key(3)) {
        case KEY_ESC:
        case KEY_F9:
        case KEY_F10:
            done = -1;
            break;
        case KEY_F2:
            done = 1;
            break;
        case KEY_UP:
            if (sel > 0) {
                sel--;
                redraw = 1;
            }
            break;
        case KEY_DOWN:
            if (sel < EDIT_DONE) {
                sel++;
                redraw = 1;
            }
            break;
        case KEY_LEFT:
            if (sel == EDIT_TYPE) {
                g_profile_level[profile]--;
                redraw = 1;
            } else if (sel == EDIT_CAR) {
                if ((char)g_profile_car[profile] > 0)
                    g_profile_car[profile]--;
                redraw = 2;
            }
            break;
        case KEY_RIGHT:
            if (sel == EDIT_TYPE) {
                g_profile_level[profile]++;
                redraw = 1;
            } else if (sel == EDIT_CAR) {
                if ((char)g_profile_car[profile] < g_car_count + 1)
                    g_profile_car[profile]++;
                redraw = 2;
            }
            break;
        case KEY_ENTER:
        case KEY_CTRL:
        case KEY_SPACE:
            redraw = -1;
            switch (sel) {
            case EDIT_NAME:
                text_input_dialog(170, 85, "NAME", name, 20, g_font_main, 0x203);
                break;
            case EDIT_TYPE:
                g_profile_flags[profile] ^= PROFILE_COMPUTER;
                break;
            case EDIT_CAR:
                if ((char)g_profile_car[profile] > g_car_count + 1)
                    g_profile_car[profile] = 0;
                else
                    g_profile_car[profile]++;
                break;
            case EDIT_COLOR1:
            case EDIT_COLOR2:
                color_dialog(160, sel * 15 + 100, "COLOR",
                             (char *)&g_profile_colors[profile][(sel - EDIT_COLOR1) * 3],
                             (char *)&g_profile_colors[profile][(sel - EDIT_COLOR1) * 3 + 1],
                             (char *)&g_profile_colors[profile][(sel - EDIT_COLOR1) * 3 + 2],
                             g_font_main);
                break;
            case EDIT_DONE:
                done = 1;
                break;
            }
            break;
        }
    }
    font_set_color(old_color, g_font_main, 0);
    if (done > 0 && name[0] != 0) {
        strcpy(g_profile_names[profile], name);
        if (is_new) {
            g_profile_43bf[profile] = 1;
            g_profile_code[profile][0] = 0;
        }
        return 0;
    }
    return 1;
}

/* 1fcc:14ed (not in the function list) - PLAYERS menu: the 4 player slots (profile, computer
 * icon, car), ADD PLAYER / MODIFY / DELETE / EXIT */
char players_menu(void)
{
    uchar saved_palette[768];
    uchar remap[256];
    char labels[4][11];
    Image16 *computer_icon;
    char sel;
    char redraw;
    char done;
    byte old_color;
    i16 i;
    i16 x;
    i16 car;
    i16 result;
    i16 key;

    show_pcx("/players.pcx");
    memmove(saved_palette, g_palette_buf, 768);
    build_tint_remap(g_palette_buf, remap, 15, 15, 45, 50);
    computer_icon = load_image16("/computer.@16", 3);
    remap_screen_rect(0, 0, 80, 11, remap, g_x_visible_page_offs);
    remap_screen_rect(0, 11, 80, 12, remap, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(60, 60, 70, g_cur_palette), g_font_3, 0);
    font_set_color(palette_find_nearest(50, 50, 70, g_cur_palette), g_font_main, 0);
    font_print(77, 1, g_lang_strings[3], g_font_3, 2, g_x_visible_page_offs);
    tint_screen_rect(0, 191, 320, 200, 20, 20, 30, g_2050, g_cur_palette, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(45, 55, 45, g_cur_palette), g_font_2, 0);
    font_print(1, 193, "\x18\x19\x1b\x1a,ENTER: SELECT  C: CAR  ESC: EXIT", g_font_2, 0,
               g_x_visible_page_offs);
    for (i = 0; i < 4; i++)
        remap_screen_rect(48, i * 16 + 29, 225, i * 16 + 40, remap, g_x_visible_page_offs);
    remap_screen_rect(50, 105, 120, 157, remap, g_x_visible_page_offs);
    copy_screen_page(g_x_visible_page_offs, g_x_hidden_page_offs);
    x_get_pbm(0, 0, 320, 200, g_track_height_map, g_x_visible_page_offs);
    palette_fade(0, 100, 2, g_cur_palette);
    font_set_color(palette_find_nearest(60, 60, 70, g_cur_palette), g_font_3, 0);
    sel = 0;
    redraw = 1;
    done = 0;

    while (!done) {
        setup_race_players(0, 0);
        if (redraw) {
            x_put_pbm_region(0, 0, 40, 28, 190, 72, g_track_height_map, g_x_hidden_page_offs);
            x_put_pbm_region(0, 0, 35, 105, 100, (char)150, g_track_height_map, g_x_hidden_page_offs);
            if (sel < ITEM_ADD)
                draw_bevel_panel(43, sel * 16 + 28, 167, 11, 50, 10, 10, g_x_hidden_page_offs);
            else
                draw_bevel_panel(52, (sel - 4) * 12 + 107, 65, 11, 50, 10, 10, g_x_hidden_page_offs);
            for (i = 0; i < 4; i++) {
                if (g_slot_profile[i] <= 0)
                    continue;
                x = 50;
                if (g_player_type[i] > 0) {
                    put_image16(49, i * 16 + 29, computer_icon, g_x_hidden_page_offs);
                    x = 65;
                }
                font_print(x, i * 16 + 30, g_profile_names[g_slot_profile[i]], g_font_3, 0,
                           g_x_hidden_page_offs);
                car = (char)g_profile_car[g_slot_profile[i]];
                if (car < g_car_count)
                    put_image16(215, i * 16 + 31, g_car_images16[car], g_x_hidden_page_offs);
                else if (car == g_car_count)
                    font_print(215, i * 16 + 30, "?", g_font_3, 0, g_x_hidden_page_offs);
                else if (car == g_car_count + 1)
                    font_print(215, i * 16 + 30, " ", g_font_3, 0, g_x_hidden_page_offs);
            }
            memcpy(labels, "ADD PLAYER\0MODIFY\0\0\0\0\0DELETE\0\0\0\0\0EXIT\0\0\0\0\0\0", 44);
            for (i = 0; i < 4; i++)
                font_print(85, i * 12 + 110, labels[i], g_font_main, 1, g_x_hidden_page_offs);
            x_page_flip(0, 0);
            redraw = 0;
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        key = kbd_get_key(2);
        switch (key) {
        case KEY_ESC:
        case KEY_F9:
        case KEY_F10:
            done = 1;
            break;
        case KEY_A:
        case KEY_C:
            /* cycle the car of the selected slot's profile (0..car_count+1).
             * The original did this for sel 4..7 too, reading past g_slot_profile. */
            if (sel < ITEM_ADD) {
                if ((char)g_profile_car[g_slot_profile[(int)sel]] > g_car_count)
                    g_profile_car[g_slot_profile[(int)sel]] = 0;
                else
                    g_profile_car[g_slot_profile[(int)sel]]++;
            }
            redraw = 1;
            break;
        case KEY_F1:
            help_show("plr_menu");
            break;
        case KEY_ENTER:
        case KEY_CTRL:
        case KEY_SPACE:
            play_menu_click();
            if (sel < ITEM_ADD) {
                g_065f = 1;
                slot_assign_profile(sel, select_profile_dialog(g_slot_profile[(int)sel], 160,
                                                               sel * 16 + 30));
            } else if (sel == ITEM_ADD && g_profile_count < MAX_PROFILES) {
                g_065f = 1;
                if (profile_edit_dialog(g_profile_count, 1) == 0)
                    g_profile_count++;
            } else if (sel == ITEM_MODIFY || sel == ITEM_DELETE) {
                g_065f = 1;
                result = list_select_dialog(120, 90, 270, 190, s_modify_menu, g_profile_names[0], 21,
                                            g_profile_count, ITEM_ADD - sel, g_font_main, 0);
                if (result > 1 && result < 0x1000) {
                    /* MODIFY (built-in profiles can't be edited) */
                    if (!(g_profile_flags[result] & PROFILE_BUILTIN))
                        profile_edit_dialog(result, 0);
                } else if (result > 0x1000 && result < 0x1fa4) {
                    /* REMOVE */
                    result &= 0xfff;
                    tint_screen_rect(90, 80, 230, 110, 55, TINT_GREY, TINT_GREY, g_2050,
                                     g_cur_palette, g_x_visible_page_offs);
                    old_color = font_set_color(palette_find_nearest(0, 0, 20, g_cur_palette),
                                               g_font_main, 0);
                    font_print(160, 84, g_profile_names[result], g_font_main, 1,
                               g_x_visible_page_offs);
                    font_print(160, 94, "DELETE PLAYER? (Y/N)", g_font_main, 1,
                               g_x_visible_page_offs);
                    key = kbd_wait_key(0);
                    if (key == KEY_Y || key == KEY_K || key == KEY_J) {
                        g_profile_count--;
                        for (i = 0; i < 4; i++) {
                            if (g_slot_profile[i] == result)
                                g_slot_profile[i] = 0;
                            else if (g_slot_profile[i] >= result)
                                g_slot_profile[i]--;
                        }
                        for (i = result; i < g_profile_count; i++)
                            profile_copy(i, i + 1);
                    }
                    font_set_color(old_color, g_font_main, 0);
                }
            } else if (sel == ITEM_EXIT) {
                done = 1;
            }
            x_put_pbm(0, 0, g_track_height_map, g_x_visible_page_offs);
            x_put_pbm(0, 0, g_track_height_map, g_x_hidden_page_offs);
            redraw = 1;
            break;
        case KEY_UP:
            if (sel > 0) {
                sel--;
                redraw = 1;
            }
            break;
        case KEY_DOWN:
            if (sel < ITEM_EXIT) {
                sel++;
                redraw = 1;
            }
            break;
        case KEY_LEFT:
        case KEY_RIGHT:
            if (sel < ITEM_ADD) {
                g_slot_profile[(int)sel] = profile_find_next(g_slot_profile[(int)sel],
                                                             key == KEY_LEFT ? -1 : 1);
                redraw = 1;
                g_065f = 1;
            }
            break;
        }
    }
    palette_fade(100, 0, 2, g_cur_palette);
    free(computer_icon);
    return 0;
}
