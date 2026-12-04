/*
 * savegame.c - saved championship games (.SSS files) and the load/save dialogs (segment 1413).
 *
 * .SSS layout: 'S', 8, BE playlist count, 8-byte track names, BE playlist position,
 * then per player: NUL-terminated name (max 20), car, type, grid slot, BE points, BE money,
 * 13 BE upgrade levels.
 */
#include "slicks.h"

/* ---- globals owned by this module ----------------------------------------------------- */
byte g_player_car[4];                   /* DS:4423 */
i16 g_player_money[4];                 /* DS:4457 */
i16 g_player_points[4];                /* DS:6209 */
FontHeader *g_last_font;                /* DS:646a last font loaded by font_load (was g_646a/g_646c) */

#define SSS_MAGIC           'S'
#define SSS_VERSION         8
#define TRACK_NAME_LEN      8
#define PLAYER_NAME_LEN     20
#define NUM_PARTS           13
#define NO_PROFILE          (-2)
#define KEY_Y               0x15
#define SEL_SECOND_ITEM     4000        /* list_select_dialog: > = second menu item, index in low byte */
#define SEL_THIRD_ITEM      8000

/* 1413:341e - load a .SSS file: 0 ok, 1 not found / unknown track or player, 2 wrong version */
char load_saved_game(char *filename)
{
    FILE *fp;
    i16 count;
    int i, p, k;
    char track[TRACK_NAME_LEN + 1];
    char name[PLAYER_NAME_LEN + 1];
    signed char n;

    fp = fopen(filename, "rb");
    if (fp == NULL)
        return 1;
    if (fgetc(fp) != SSS_MAGIC || fgetc(fp) != SSS_VERSION) {
        fclose(fp);
        message_popup("WRONG FILE VERSION", 160, 100, g_font_main, 0);
        return 2;
    }
    count = fread_word_be(fp);
    g_settings.playlist_count = 0;
    while (g_settings.playlist_count < count) {
        for (n = 0; n < TRACK_NAME_LEN; n++)
            track[n] = (char)fgetc(fp);
        track[TRACK_NAME_LEN] = '\0';
        g_playlist[g_settings.playlist_count] = -1;
        for (i = 0; i < g_track_count; i++) {
            if (stricmp(track, file_list_entry(g_track_names, i)) == 0)
                g_playlist[g_settings.playlist_count] = i;
        }
        if (g_playlist[g_settings.playlist_count] < 0) {
            fclose(fp);
            message_popup("TRACK NOT FOUND", 160, 100, g_last_font, 0);
            return 1;
        }
        g_settings.playlist_count++;
    }
    g_playlist_pos = fread_word_be(fp);

    for (p = 0; p < 4; p++) {
        for (k = 0; k < PLAYER_NAME_LEN; k++) {
            name[k] = (char)fgetc(fp);
            if (name[k] == '\0')
                break;
        }
        name[PLAYER_NAME_LEN] = '\0';
        g_player_car[p] = (byte)fgetc(fp);
        g_player_type[p] = (char)fgetc(fp);
        if ((char)g_player_car[p] < 0 || (char)g_player_car[p] >= g_car_count)
            g_player_car[p] = 0;
        g_player_state[p].grid_slot = (char)fgetc(fp);
        g_player_points[p] = fread_word_be(fp);
        g_player_money[p] = fread_word_be(fp);
        for (k = 0; k < NUM_PARTS; k++)
            g_player_upgrades[p][k] = fread_word_be(fp);

        g_slot_profile[p] = NO_PROFILE;
        if (g_player_type[p] < 0) {
            /* human: find the profile by name (profile 0 is never matched) */
            for (i = 1; i < g_profile_count; i++) {
                if (stricmp(g_profile_names[i], name) == 0)
                    g_slot_profile[p] = i;
            }
            if (g_slot_profile[p] == NO_PROFILE) {
                fclose(fp);
                message_popup("CANNOT FIND HUMAN PLAYER", 160, 100, g_font_main, 1);
                font_print(160, 105, name, g_font_main, 1, g_x_visible_page_offs);
                kbd_wait_key(0);
                return 1;
            }
        } else if (g_player_type[p] > 0) {
            g_slot_profile[p] = 1;
        }
    }
    setup_race_players(0, 0);
    fclose(fp);
    return 0;
}

/* 1413:373d - write the current championship to a .SSS file: 0 ok, 1 can't create */
char save_game_file(char *filename)
{
    FILE *fp;
    int i, p;
    signed char k;
    char c;

    fp = fopen(filename, "wb");
    if (fp == NULL)
        return 1;
    fputc(SSS_MAGIC, fp);
    fputc(SSS_VERSION, fp);
    fwrite_word_be(g_settings.playlist_count, fp);
    for (i = 0; i < g_settings.playlist_count; i++)
        for (k = 0; k < TRACK_NAME_LEN; k++)
            fputc((byte)file_list_entry(g_track_names, g_playlist[i])[k], fp);
    fwrite_word_be(g_playlist_pos + 1, fp);     /* resume with the next track */
    for (p = 0; p < 4; p++) {
        /* note: uses the slot's profile index even for empty slots (as the original) */
        for (k = 0; k < PLAYER_NAME_LEN; k++) {
            c = g_profile_names[g_slot_profile[p]][k];
            fputc(c, fp);
            if (c == '\0')
                break;
        }
        fputc((char)g_player_car[p], fp);
        fputc(g_player_type[p], fp);
        fputc(g_player_state[p].grid_slot, fp);
        fwrite_word_be(g_player_points[p], fp);
        fwrite_word_be(g_player_money[p], fp);
        for (k = 0; k < NUM_PARTS; k++)
            fwrite_word_be(g_player_upgrades[p][k], fp);
    }
    fclose(fp);
    return 0;
}

/* 1413:38f4 - choose a saved game (or enter a new name in save mode, or delete one);
   out_filename gets the name without extension. Returns 0 if a name was chosen. */
char savegame_file_dialog(char *out_filename, const char *pattern, char save_mode)
{
    char *files;
    i16 count;
    char menu[22];
    char sel_start;
    i16 sel;

    count = build_file_list(pattern, &files, 1, 40);
    memcpy(menu, "SAVE,SAVE AS..,DELETE", sizeof(menu));
    sel_start = -2;
    if (save_mode == 0) {
        strcpy(menu, "LOAD,DELETE");
        sel_start = 0;
        if (count < 1) {
            free(files);
            message_popup("NO FILES TO LOAD..", 160, 100, g_last_font, 0);
            return 0;       /* the original returns 0 here although no name was chosen */
        }
    }
    sel = list_select_dialog(180, 50, 260, 150, menu, files, 9, count, sel_start, g_font_main, 0);
    if (sel > SEL_THIRD_ITEM || (sel > SEL_SECOND_ITEM && save_mode == 0)) {
        /* DELETE */
        if (message_popup("DELETE THIS SAVED GAME FILE?", 160, 40, g_font_main, 0) == KEY_Y) {
            strcpy(out_filename, files + (sel & 0xFF) * 9);
            strcat(out_filename, ".SSS");
            remove(out_filename);
            message_popup("DELETED...", 160, 100, g_last_font, 0);
        }
    } else if (sel > SEL_SECOND_ITEM) {
        /* SAVE AS */
        text_input_dialog(100, 65, "SAVING FILE:", out_filename, 8, g_font_main,
                          TI_FONT_ONLY | TI_UPPER | TI_NO_SPACE | 0x10);
    } else if (sel >= 0) {
        strcpy(out_filename, files + sel * 9);
    }
    free(files);
    if (*out_filename == '\0')
        return 1;
    return 0;
}

/* 1413:3aa0 - main-menu "load game": 0 ok, else error/cancel */
i16 menu_load_game(void)
{
    char filename[14];

    filename[0] = '\0';     /* uninitialised in the original */
    if (savegame_file_dialog(filename, "*.SSS", 0) != 0)
        return 1;
    strcat(filename, ".SSS");
    return load_saved_game(filename);
}

/* 1413:3add - intermission "save game": 0 ok, else error/cancel */
i16 menu_save_game(void)
{
    char filename[14];

    filename[0] = '\0';     /* uninitialised in the original */
    if (savegame_file_dialog(filename, "*.SSS", 1) != 0)
        return 1;
    strcat(filename, ".SSS");
    return save_game_file(filename);
}
