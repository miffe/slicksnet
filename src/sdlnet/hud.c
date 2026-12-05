/*
 * hud.c - in-race HUD (lap/position/time panel, ammo/fuel/damage bars) and the
 * pause popup with the game-speed dialog (original segment 1413).
 */
#include "slicks.h"

#pragma GCC diagnostic ignored "-Wchar-subscripts"   /* char subscripts: plain char is signed, as in the original */

#define HUD_X(p)        ((p) * 0x3c)    /* HUD panel x offset per player */
#define HUD_BAR_LEN     20              /* bar length in pixels */

/* ---- globals owned by this module ---------------------------------------------------- */
char g_0737;
byte *g_hud_bg_image[4];
byte *g_hud_bar_image[4];
char g_447a;
char g_447b;
char g_62c1;
char g_62c2;
char g_62c3;

/* 1413:3b1a - draw the ammo, fuel and damage bars of a player's HUD panel on both pages */
void draw_player_hud_bars(char player)
{
    i16 base, x2;
    signed char part;
    PlayerState *ps;

    if (g_player_type[player] == 0)
        return;
    if (g_0737 == 0) {
        g_62c1 = palette_find_nearest(15, 15, 25, g_palette_main);
        g_0737 = palette_find_nearest(33, 33, 70, g_palette_main);
        g_62c2 = palette_find_nearest(60, 20, 5, g_palette_main);
        g_62c3 = palette_find_nearest(50, 50, 15, g_palette_main);
    }
    base = HUD_X(player) + 100;

    if (g_rule_fuel != 0 || g_rule_damage != 0 || g_rule_weapons != 0) {
        x_rect_fill_clipped(base + 6, 0xbb, base + 0x1a, 0xbe, g_62c1, g_x_visible_page_offs);
        x_rect_fill_clipped(base + 6, 0xbb, base + 0x1a, 0xbe, g_62c1, g_x_hidden_page_offs);
    }

    if (g_rule_weapons != 0 && g_player_weapon[player] >= 0) {
        part = (signed char)WEAPON_PART(g_player_weapon[player]);
        x2 = base + (i16)(g_player_upgrades[player][part] * HUD_BAR_LEN) / g_part_max_level[part] + 6;
        x_rect_fill_clipped(base + 6, 0xbb, x2, 0xbc, g_0737, g_x_visible_page_offs);
        x2 = base + (i16)(g_player_upgrades[player][part] * HUD_BAR_LEN) / g_part_max_level[part] + 6;
        x_rect_fill_clipped(base + 6, 0xbb, x2, 0xbc, g_0737, g_x_hidden_page_offs);
        x_put_pbm(base - 10, 0xc0, g_hud_bar_image[player], g_x_hidden_page_offs);
        x_put_pbm(base - 10, 0xc0, g_hud_bar_image[player], g_x_visible_page_offs);
        x_put_masked_pbm(base - 9, 0xc0, g_sprites_63c0[part], g_x_visible_page_offs);
        x_put_masked_pbm(base - 9, 0xc0, g_sprites_63c0[part], g_x_hidden_page_offs);
    }

    if (g_rule_fuel != 0) {
        ps = &g_player_state[player];
        if (ps->flags & 1)          /* out of fuel: blinking full bar */
            x2 = (i16)((i32)(*g_bios_ticks & 1) * HUD_BAR_LEN);
        else
            x2 = (i16)((ps->fuel * (HUD_BAR_LEN * 2) / ps->fuel_capacity + 1) / 2);
        x2 += base + 6;
        x_rect_fill_clipped(base + 6, 0xbc, x2, 0xbd, g_62c3, g_x_visible_page_offs);
        x_rect_fill_clipped(base + 6, 0xbc, x2, 0xbd, g_62c3, g_x_hidden_page_offs);
    }

    if (g_rule_damage != 0 && g_player_state[player].damage[0] > 0) {
        x2 = g_player_state[player].damage[0] / 40;
        if (x2 > HUD_BAR_LEN)
            x2 = HUD_BAR_LEN;
        x_rect_fill_clipped(base + 6, 0xbd, base + x2 + 6, 0xbe, g_62c2, g_x_visible_page_offs);
        x_rect_fill_clipped(base + 6, 0xbd, base + x2 + 6, 0xbe, g_62c2, g_x_hidden_page_offs);
    }
}

/* 1413:3e7e - draw a player's HUD panel: lap counter (or finishing position), time, bars */
void draw_player_hud(char player)
{
    i16 time;

    if (g_player_type[player] == 0)
        return;
    x_put_pbm(HUD_X(player) + 0x5a, 0xba, g_hud_bg_image[player], g_x_visible_page_offs);
    x_put_pbm(HUD_X(player) + 0x5a, 0xba, g_hud_bg_image[player], g_x_hidden_page_offs);
    if (g_finish_pos[player] > 0) {
        font_set_color(g_447a, g_font_main, 0);
        font_print_int(HUD_X(player) + 99, 0xba, g_finish_pos[player], g_font_main, 2, g_x_visible_page_offs);
        font_print_int(HUD_X(player) + 99, 0xba, g_finish_pos[player], g_font_main, 2, g_x_hidden_page_offs);
        font_print(HUD_X(player) + 100, 0xba, ".", g_font_main, 0, g_x_visible_page_offs);
        font_print(HUD_X(player) + 100, 0xba, ".", g_font_main, 0, g_x_hidden_page_offs);
        time = (i16)g_best_lap[player];
    } else {
        font_set_color(g_447b, g_font_main, 0);
        font_print_int(HUD_X(player) + 0x65, 0xba, (g_player_laps[player] + 1) % 100, g_font_main, 2,
                       g_x_visible_page_offs);
        font_print_int(HUD_X(player) + 0x65, 0xba, (g_player_laps[player] + 1) % 100, g_font_main, 2,
                       g_x_hidden_page_offs);
        time = (i16)g_player_state[player].last_lap_time;
    }
    draw_time_value(HUD_X(player) + 0x6a, 0xbf, time, g_font_main, 1, 0);
    draw_player_hud_bars(player);
}

/* 1413:4095 - "game speed" dialog: adjust g_0580 (timer rate in 5% steps, 50..200) */
void dialog_adjust_value_0580(void)
{
    byte old_color, bg_color;
    i16 shown = 0;
    char done = 0;

    old_color = font_set_color(palette_find_nearest(50, 50, 20, g_cur_palette), g_font_main, 0);
    bg_color = palette_find_nearest(20, 10, 40, g_cur_palette);
    tint_screen_rect(0x50, 0x2d, 0x82, 0x50, 20, 10, 40, 80, g_cur_palette, g_x_visible_page_offs);
    font_print(0x72, 0x3c, "%", g_font_main, 0, g_x_visible_page_offs);
    g_065f = 1;     /* config changed */

    while (!done) {
        if (shown != (i16)g_0580) {
            x_rect_fill_clipped(0x5d, 0x3c, 0x71, 0x44, (signed char)bg_color, g_x_visible_page_offs);
            font_print_int(0x71, 0x3c, g_0580, g_font_main, 2, g_x_visible_page_offs);
            shown = g_0580;
        }
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        switch (kbd_get_key(2)) {
        case 0x01:  /* Esc */
        case 0x1c:  /* Enter */
        case 0x39:  /* Space */
        case 0x3b:  /* F1 */
            done = 1;
            break;
        case 0x47:  /* Home */
        case 0x4f:  /* End */
            g_0580 = 100;
            break;
        case 0x48:  /* Up */
            g_0580 += 5;
            break;
        case 0x50:  /* Down */
            g_0580 -= 5;
            break;
        case 0x4b:  /* Left */
            g_0580--;
            break;
        case 0x4d:  /* Right */
            g_0580++;
            break;
        }
        if ((i16)g_0580 < 50)
            g_0580 = 50;
        if ((i16)g_0580 > 200)
            g_0580 = 200;
    }
    g_last_scancode = 0x80;
    timer_set_rate(g_0580 * 5);
    font_set_color(old_color, g_font_main, 0);
}

/* 1413:4491 - pause popup with 'count' entries (language strings 9..): returns 1 to continue,
   -1 / -2 to quit (F9 / F10); the other items open their dialogs in place */
i16 popup_list_select(char selected, char count)
{
    byte old_color;
    byte *bg;
    signed char redraw;     /* -1 = all rows, n = rows n-1 and n, 0 = nothing */
    signed char result = 0;
    char i;

    opl_silence_channels();
    snd_pause();
    old_color = font_set_color(palette_find_nearest(55, 55, 35, g_cur_palette), g_font_main, 0);
    tint_screen_rect(0x28, 0x28, 0x8c, count * 10 + 0x37, 15, 15, 45, g_2050, g_cur_palette,
                     g_x_visible_page_offs);
    bg = malloc((count * 10 + 0x10) * 0x65 + 10);
    if (bg != NULL)
        x_get_pbm(0x28, 0x28, 100, (byte)(count * 10 + 0xf), bg, g_x_visible_page_offs);
    g_last_scancode = 0x80;
    redraw = -1;

    while (result == 0) {
        if (redraw != 0) {
            for (i = 0; i < count; i++) {
                if (redraw < 0 || i == redraw - 1 || i == redraw) {
                    if (bg != NULL)
                        x_put_pbm_region(0x28, 0x28, 0, i * 10 + 8, 100, 10, bg, g_x_visible_page_offs);
                    if (i == selected)
                        draw_bevel_panel(0x2d, i * 10 + 0x30, 0x5a, 9, 50, 10, 10, g_x_visible_page_offs);
                    font_print(0x5a, i * 10 + 0x32, g_lang_strings[9 + i], g_font_main, 1,
                               g_x_visible_page_offs);
                }
            }
            redraw = 0;
        }
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        switch (kbd_get_key(3)) {
        case 0x01:  /* Esc */
            result = POPUP_CONTINUE;
            break;
        case 0x43:  /* F9 */
            result = POPUP_QUIT_RACE;
            break;
        case 0x44:  /* F10 */
            result = POPUP_QUIT_GAME;
            break;
        case 0x48:  /* Up */
        case 0x64:
            if (selected > 0) {
                redraw = selected;
                selected--;
            }
            break;
        case 0x50:  /* Down */
        case 0x65:
            if (selected < count - 1) {
                selected++;
                redraw = selected;
            }
            break;
        case 0x1c:  /* Enter */
        case 0x1d:
        case 0x39:  /* Space */
        case 0x6c:
            switch (selected) {
            case 0:
                result = POPUP_CONTINUE;
                break;
            case 1:
                help_show("");
                break;
            case 2:
                keys_config_dialog(0x2d, 0x41);
                break;
            case 3:
                dialog_adjust_value_0580();
                x_put_pbm(0x28, 0x28, bg, g_x_visible_page_offs);
                redraw = -1;
                break;
            case 4:
                result = POPUP_QUIT_RACE;
                break;
            case 5:
                result = POPUP_QUIT_GAME;
                break;
            }
            break;
        }
    }
    free(bg);
    g_last_scancode = 0x80;
    copy_screen_page(g_x_hidden_page_offs, g_x_visible_page_offs);  /* restore the screen */
    font_set_color(old_color, g_font_main, 0);
    if (result > 0)
        snd_resume();
    return result;
}
