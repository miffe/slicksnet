/*
 * mainmenu.c - main menu (init/draw/loop, attract-mode demo), car images, race results,
 * time/track-name drawing, loading progress, wait for key/joystick (segment 1fcc).
 */
#include "slicks.h"

#define MENU_ITEMS          8       /* sdlnet: + NETWORK */
#define ITEM_START          0
#define ITEM_PLAYERS        1
#define ITEM_TRACKS         2
#define ITEM_OPTIONS        3
#define ITEM_LOAD           4
#define ITEM_HELP           5
#define ITEM_EXIT           6
#define ITEM_NETWORK        7       /* sdlnet */

/* sdlnet: on-screen order of the items (NETWORK after OPTIONS); the item ids stay the original ones,
 * which also index the language strings */
static const signed char s_menu_order[MENU_ITEMS] = { ITEM_START, ITEM_PLAYERS, ITEM_TRACKS, ITEM_OPTIONS,
                                                      ITEM_NETWORK, ITEM_LOAD, ITEM_HELP, ITEM_EXIT };
#define MENU_STEP           12      /* sdlnet: 13 in the original; 8 items must fit the panel */

#define RESULT_EXIT         (-1)
#define RESULT_START        99      /* start the race without computer players' car reshuffle */
#define DEMO_IDLE_MS        2000L
#define KEY_IDLE            0x58    /* pseudo key: no input for DEMO_IDLE_MS (same code as F12) */
#define MAX_CARS            16

#define KEY_ESC     0x01
#define KEY_ENTER   0x1c
#define KEY_CTRL    0x1d
#define KEY_SPACE   0x39
#define KEY_F1      0x3b
#define KEY_F9      0x43
#define KEY_F10     0x44
#define KEY_UP      0x48
#define KEY_LEFT    0x4b
#define KEY_RIGHT   0x4d
#define KEY_DOWN    0x50

#define JOY_PORT            0x201
#define JOY_BUTTONS_MASK    0xf0

/* ---- globals owned by this module ---- */
uchar g_05c4;                       /* DS:05c4 demo mode ("-D"): wait_key_or_joystick times out */
i16 g_menu_glow;                    /* DS:1795 (was g_1795) REGISTERED text glow counter 0..2000 */
uchar g_1797;                       /* DS:1797 redraw counter for the track/mode area of the menu */
uchar g_1798;                       /* DS:1798 set after the title help was shown */
uchar g_1799;                       /* DS:1799 attract demo running: restore settings on return */
i16 g_load_progress;                /* DS:179a (was g_179a) last drawn loading bar width */
Image16 *g_car_images16[MAX_CARS];  /* DS:4827 */
uchar g_63f4;                       /* DS:63f4 menu highlight pulse phase */
i16 g_demo_saved_track;             /* DS:63f5 (was g_63f5) playlist[0] saved by the demo */
GameSettings g_settings_backup;     /* DS:63f7 */
i16 g_demo_saved_slots[4];          /* DS:6461 (was g_6461/g_6463) slot profiles saved by the demo */

/* 1413:0372 (not in the function list; all callers are in segment 1fcc) - menu click sound */
void play_menu_click(void)
{
    snd_play_sample(g_44e6[SAMPLE_MENU_CLICK], 0, 1);
}

/* 1fcc:2291 - draw the main menu background (from XMS) on both pages and start the music */
void mainmenu_init(void)
{
    xms_get_image(g_track_height_map, g_447c);
    x_put_pbm(0, 0, g_track_height_map, g_x_hidden_page_offs);
    x_put_pbm(0, 0, g_track_height_map, g_x_visible_page_offs);
    music_load_play("/mainmenu.wav", (uchar)g_settings.music_volume.value);
}

/* 1fcc:22e6 - draw the main menu with item `selected` highlighted, then flip pages */
void mainmenu_draw(char selected)
{
    i16 i;
    i16 n;
    byte normal_color;
    char pulse;
    Image16 *icon;
    i16 glow;

    for (i = 0; i < 4; i++)
        g_player_points[i] = 0;
    normal_color = palette_find_nearest(55, 15, 10, g_cur_palette);
    g_63f4 += 4;
    pulse = (char)(g_63f4 / 4);
    if (pulse > 32)
        pulse = 63 - pulse;
    pulse = (char)palette_find_nearest(pulse + 30, pulse + 30, pulse + 20, g_cur_palette);
    g_font_shadow_color = palette_find_nearest(10, 10, 20, g_cur_palette);
    x_put_pbm_region(0, 0, 110, 77, 100, 97, g_track_height_map, g_x_hidden_page_offs);
    if (g_1797) {
        g_1797--;
        x_put_pbm_region(0, 0, 210, 80, 40, 51, g_track_height_map, g_x_hidden_page_offs);
    }
    for (i = 0; i < MENU_ITEMS; i++) {
        i16 id = s_menu_order[i];
        if (i == selected) {
            font_set_color(pulse, g_font_3, 0);
            draw_bevel_panel(120, i * MENU_STEP + 77, 81, MENU_STEP + 1, 50, 10, 10, g_x_hidden_page_offs);
        } else {
            font_set_color(normal_color, g_font_3, 0);
        }
        font_print(160, i * MENU_STEP + 79, id == ITEM_NETWORK ? "NETWORK" : g_lang_strings[id + 2], g_font_3, 5,
                   g_x_hidden_page_offs);
    }

    font_set_color(palette_find_nearest(70, 70, 15, g_cur_palette), g_font_main, 0);
    n = 0;
    for (i = 0; i < 4; i++) {
        icon = NULL;
        if (g_player_type[i] < 0)
            icon = g_image16_4484;          /* human */
        else if (g_player_type[i] > 0)
            icon = g_image16_4488;          /* computer */
        if (icon != NULL) {
            put_image16(n * 8 + 205, (n & 1) + 94, icon, g_x_hidden_page_offs);
            n++;
        }
    }
    font_print_int(219, 107, g_settings.playlist_count, g_font_main, 6, g_x_hidden_page_offs);
    font_print_int(222, 109, g_track_count, g_font_main, 4, g_x_hidden_page_offs);
    if (g_rule_tuning)
        put_image16(207, 116, g_image16_tune_ind, g_x_hidden_page_offs);
    if (g_rule_weapons)
        put_image16(208, 125, g_image16_282a, g_x_hidden_page_offs);
    if (g_settings.game_mode.value == 4)
        put_image16(202, 119, g_image16_282e, g_x_hidden_page_offs);

    if (++g_menu_glow > 2000)
        g_menu_glow = 0;
    glow = 20;
    if (g_menu_glow < 100)
        glow = g_menu_glow + 20;
    else if (g_menu_glow < 140)
        glow = 160 - g_menu_glow;
    font_set_color(palette_find_nearest((char)glow, 20, 20, g_cur_palette), g_font_main, 0);
    if (g_registered)
        font_print(310, 190, "REGISTERED", g_font_main, 2, g_x_visible_page_offs);
    x_page_flip(0, 0);
}

/* 1fcc:263c - count the car types (load_player_car until it fails) and load their pictures */
void load_car_images(void)
{
    i16 car;

    for (car = 0; car < MAX_CARS; car++) {
        if ((char)load_player_car(0, (char)car) != 0)
            break;
        g_car_count = car + 1;
    }
    g_car_images16[0] = load_image16("/carimage16", 0);
    for (car = 1; car < g_car_count; car++)
        g_car_images16[car] = load_image16("", 0);  /* next image of the same file */
}

/* 1fcc:26b3 - title screen help */
void title_show_help(void)
{
    help_show("reg");
    g_1798 = 1;
}

/*
 * 1fcc:26e0 - main menu loop. Returns 0 to start a race (computer cars reshuffled for
 * RESULT_START), 1 after loading a saved game, -1 to quit. After 2 s without input the
 * attract demo starts a computer-only race with custom rules.
 */
i16 mainmenu_loop(void)
{
    char result;
    char selected;
    char prev_selected;
    i32 idle_start;
    i16 key;
    i16 i;

    result = 0;
    selected = ITEM_START;
    idle_start = get_time_ms();
    mainmenu_draw(0);
    snd_set_master_volume((byte)g_settings.sound_volume.value);
    if (g_1799) {
        /* back from the attract demo: restore the user's settings */
        g_1799 = 0;
        copy_settings_block(&g_settings, &g_settings_backup);
        for (i = 0; i < 4; i++)
            g_slot_profile[i] = g_demo_saved_slots[i];
        g_playlist[0] = g_demo_saved_track;
        g_1797 = 2;
    }

    do {
        g_03be = 0;
        setup_race_players(0, 0);
        apply_game_mode_rules();
        mainmenu_draw(selected);
        prev_selected = selected;
        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */
        key = kbd_get_key(2);
        if (get_time_ms() - idle_start > DEMO_IDLE_MS)
            key = KEY_IDLE;

        switch (key) {
        case KEY_UP:
            if (--selected < 0)
                selected = 0;
            break;
        case KEY_DOWN:
            if (++selected >= MENU_ITEMS)
                selected = MENU_ITEMS - 1;
            break;
        case KEY_LEFT:
            if (s_menu_order[(int)selected] == ITEM_TRACKS && g_settings.playlist_count > 1)
                g_settings.playlist_count--;
            if (s_menu_order[(int)selected] == ITEM_OPTIONS && g_settings.game_mode.value > 0)
                g_settings.game_mode.value--;
            g_1797 = 2;
            break;
        case KEY_RIGHT:
            if (s_menu_order[(int)selected] == ITEM_TRACKS && g_settings.playlist_count < g_track_count)
                g_settings.playlist_count++;
            if (s_menu_order[(int)selected] == ITEM_OPTIONS && g_settings.game_mode.value < 4)
                g_settings.game_mode.value++;
            g_1797 = 2;
            break;
        case KEY_F1:
            help_show("");
            break;
        case KEY_F9:
            result = RESULT_START;
            break;
        case KEY_ESC:
        case KEY_F10:
            result = RESULT_EXIT;
            break;
        case KEY_IDLE:
            /* attract demo: computer players, custom rules with weapons, random track, 3 laps */
            selected = ITEM_START;
            g_1799 = 1;
            copy_settings_block(&g_settings_backup, &g_settings);
            g_settings.game_mode.value = 4;
            g_settings.weapons.value = 1;
            g_settings.tuning.value = 0;
            g_settings.damage.value = 0;
            g_settings.fuel.value = 0;
            g_settings.playlist_count = 1;
            g_demo_saved_track = g_playlist[0];
            g_playlist[0] = rnd(g_track_count);
            g_settings.laps.value = 3;
            for (i = 0; i < 4; i++) {
                g_demo_saved_slots[i] = g_slot_profile[i];
                g_slot_profile[i] = 1;
            }
            g_03be = 0xff;
            /* fall through */
        case KEY_ENTER:
        case KEY_CTRL:
        case KEY_SPACE:
            play_menu_click();
            switch (s_menu_order[(int)selected]) {
            case ITEM_START:
                result = RESULT_START;
                break;
            case ITEM_PLAYERS:
                music_stop();
                players_menu();
                prev_selected = -1;
                break;
            case ITEM_TRACKS:
                music_stop();
                track_select_menu();
                prev_selected = -1;
                break;
            case ITEM_OPTIONS:
                options_menu();
                prev_selected = -1;
                break;
            case ITEM_LOAD:
                if ((char)menu_load_game() == 0)
                    result = 1;
                break;
            case ITEM_HELP:
                title_show_help();
                break;
            case ITEM_NETWORK:              /* sdlnet */
                music_stop();
                net_menu();
                prev_selected = -1;
                break;
            default:
                result = RESULT_EXIT;
                break;
            }
            if (prev_selected < 0) {
                /* returned from a sub menu: redraw the menu screen */
                mainmenu_init();
                palette_fade(0, 100, 2, g_palette_partii);
            }
            break;
        }

        if (key != 0)
            idle_start = get_time_ms();
        if (result > 0) {
            if ((char)g_num_players <= 0) {
                result = 0;
            } else if (g_settings.playlist_count <= 0) {
                g_playlist[0] = rnd(g_track_count);
                g_settings.playlist_count = 1;
            }
        }
    } while (result == 0);

    music_stop();
    if (result == RESULT_START) {
        setup_race_players(0, 1);
        return 0;
    }
    return result;
}

/* 1fcc:29e7 - match results: players sorted by points, with their colour gradient bars;
 * updates the profiles' matches played / match wins */
void show_race_results(i16 *points)
{
    char order[4];
    i16 pts[4];
    i16 i;
    i16 j;
    i16 tmp;
    char place;
    char old_shadow;
    i16 row;
    i16 c;
    char rgb[3];
    byte color;

    xms_put_image(g_447e, 0, 0, 0, 0, 0, 0, g_x_visible_page_offs);
    for (i = 0; i < 4; i++) {
        order[i] = (char)i;
        pts[i] = points[i];
        if (g_player_type[i] == 0)
            pts[i] = -1;
    }
    for (i = 0; i < 4; i++) {
        for (c = 0; c < 4; c++) {
            if (pts[c] < pts[i]) {
                tmp = pts[i];
                pts[i] = pts[c];
                pts[c] = tmp;
                tmp = order[i];
                order[i] = order[c];
                order[c] = (char)tmp;
            }
        }
    }

    place = 0;
    g_font_shadow_dx = 2;
    g_font_shadow_dy = 1;
    old_shadow = font_set_color(palette_find_nearest(10, 10, 10, g_palette_6291), g_font_main, -1);
    for (i = 0; i < 4; i++) {
        font_set_color(palette_find_nearest(50, 50, 50, g_palette_6291), g_font_main, 4);
        g_font_shadow_dx = 1;
        if (pts[i] < 0)
            continue;
        /* bar fading from the player's first to second colour (at 70 %) */
        for (row = 0; row < 8; row++) {
            for (j = 0; j < 3; j++)
                rgb[j] = (char)((g_player_colors[(int)order[i]][3 + j] * row +
                                 g_player_colors[(int)order[i]][j] * (7 - row)) / 10);
            color = palette_find_nearest(rgb[0], rgb[1], rgb[2], g_palette_6291);
            x_rect_fill_clipped(85, i * 10 + row + 91, 235, i * 10 + row + 92, color,
                                g_x_visible_page_offs);
        }
        c = 60 - i * 2;
        font_set_color(palette_find_nearest((char)c, (char)c, (char)c, g_palette_6291), g_font_main, 0);
        if (i == 0 || pts[i] != pts[i - 1]) {
            place = (char)(i + 1);
            font_print_int(86, i * 10 + 92, place, g_font_main, 4, g_x_visible_page_offs);
        }
        font_print(98, i * 10 + 92, g_profile_names[g_slot_profile[(int)order[i]]], g_font_main, 4,
                   g_x_visible_page_offs);
        font_print_int(233, i * 10 + 92, pts[i], g_font_main, 6, g_x_visible_page_offs);
        if (pts[i] > 0) {
            g_profile_stats[g_slot_profile[(int)order[i]]].matches_played++;
            if (place == 1)
                g_profile_stats[g_slot_profile[(int)order[i]]].match_wins++;
        }
    }
    g_font_shadow_dy = 0;
    g_font_shadow_color = old_shadow;
    palette_fade(0, 100, 4, g_palette_6291);
    wait_key_or_joystick();
    palette_fade(100, 0, 6, g_cur_palette);
}

/* 1fcc:2f65 - print a lap time (1/50 s units, max 17999) as "SS.HH"; align = font_print
 * alignment bits (shifted <<2), both_pages also prints it on the hidden page */
void draw_time_value(i16 x, i16 y, uint value, FontHeader *font, char both_pages, char align)
{
    char text[6];
    i16 hundredths;
    i16 secs;
    i16 frac;

    if (value > 17999)
        value = 17999;
    hundredths = (i16)((i32)value * 5 / 9);
    secs = hundredths / 100;
    frac = hundredths % 100;
    text[0] = (char)(secs / 10 + '0');
    text[1] = (char)(secs % 10 + '0');
    text[2] = '.';
    text[3] = (char)(frac / 10 + '0');
    text[4] = (char)(frac % 10 + '0');
    text[5] = 0;
    font_print(x, y, text, font, (byte)(align << 2), g_x_visible_page_offs);
    if (both_pages)
        font_print(x, y, text, font, (byte)(align << 2), g_x_hidden_page_offs);
}

/* 1fcc:3027 - in-race: track name and the track's best TOP10 time at the bottom left */
void draw_track_name_and_record(void)
{
    font_set_color(palette_find_nearest(55, 55, 65, g_palette_main), g_font_main, 0);
    font_print(5, 186, file_list_entry(g_track_names, g_playlist[g_playlist_pos]), g_font_main, 0,
               g_x_visible_page_offs);
    if (g_top10[1].time > 0) {
        font_set_color(palette_find_nearest(55, 55, 65, g_palette_main), g_font_main, 0);
        draw_time_value(10, 193, g_top10[1].time, g_font_main, 1, 0);
    }
}

/* 1fcc:3157 - loading bar (percent 0..100) and version string at the bottom right */
void draw_loading_progress(i16 percent)
{
    char width;

    width = (char)(percent / 5);
    x_rect_fill_clipped(g_load_progress + 296, 188, width + 296, 196,
                        palette_find_nearest(60, (char)(percent / 2 + 10), (char)(percent / 2 + 10),
                                             g_cur_palette),
                        g_x_visible_page_offs);
    g_load_progress = width;
    font_set_color(palette_find_nearest((char)(percent - 65), (char)(percent - 70),
                                        (char)(percent - 65), g_cur_palette), g_font_2, 0);
    font_print(315, 190, "1.30D", g_font_2, 2, g_x_visible_page_offs);
}

/* 1fcc:3743 - wait for a new key press or joystick button (returns the scancode, SPACE for a
 * button); in demo mode (-D) it gives up after 30 polls */
i16 wait_key_or_joystick(void)
{
    i16 released;
    i16 key;
    i16 polls;

    polls = 0;
    do {
        plat_idle();                /* port: the keyboard "IRQ" only runs inside plat_poll() */
        released = g_last_scancode;
    } while (released < 0x80);        /* wait until the current key is released */
    do {
        key = g_last_scancode;
        outp(JOY_PORT, 0xff);
        if ((inp(JOY_PORT) & JOY_BUTTONS_MASK) != JOY_BUTTONS_MASK)
            key = KEY_SPACE;
        if (key > 0x7f)
            key = released;
        if (g_05c4) {
            plat_delay(100 * 1000); /* Borland sleep(100): seconds (as in the original) */
            if (++polls > 30)
                key = KEY_SPACE;
        }
    } while (key == released);
    while (g_last_scancode < 0x80)
        plat_idle();
    return key;
}

/* 1fcc:37a9 (not in the function list; no callers found) - for every track, read its TOP10
 * and add 11-rank to profile stats word 4 (unk_8[0]) of each listed profile name. Returns the
 * number of tracks read. */
i16 calc_profile_top10_scores(void)
{
    char path[100];
    char names[11][21];
    FILE *fp;
    i16 tracks_read;
    i16 track;
    i16 rank;
    i16 i;
    i16 p;

    tracks_read = 0;
    for (p = 0; p < 100; p++)
        g_profile_stats[p].unk_8[0] = 0;
    for (track = 0; track < g_track_count; track++) {
        strcpy(path, g_track_dir);
        strcat(path, file_list_entry(g_track_names, track));
        strcat(path, ".SS");
        fp = fopen(path, "rb");
        if (fp != NULL) {
            fseek(fp, 4, SEEK_CUR);
            fgetc(fp);
            if ((char)fgetc(fp) == 2) {
                for (rank = 0; rank < 11; rank++) {
                    for (i = 0; i < 20; i++)
                        names[rank][i] = (char)fgetc(fp);
                    for (i = 0; i < 12; i++)
                        fgetc(fp);
                }
                for (rank = 1; rank <= 10; rank++)
                    for (p = 3; p < g_profile_count; p++)
                        if (stricmp(names[rank], g_profile_names[p]) == 0)
                            g_profile_stats[p].unk_8[0] += 11 - rank;
                tracks_read++;
            }
            fclose(fp);     /* (the original also called fclose(NULL)) */
        }
    }
    g_065f = 1;
    return tracks_read;
}
