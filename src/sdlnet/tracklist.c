/*
 * tracklist.c - race track playlist: scanning *.SS, sorting, the track select menu with the
 * track info screen, and saved track lists in SLICKS.TRK (segment 1fcc).
 */
#include "slicks.h"

#define TRACK_NAME_LEN      9       /* file_list_entry stride (8 chars + NUL) */
#define TRK_LIST_NAME_LEN   21      /* list name field in SLICKS.TRK */
#define MAX_TRACKS          10000

/* list_select_dialog results: item index + menu column * 0x1000 */
#define LIST_LOAD           0x0000
#define LIST_SAVE           0x1000
#define LIST_DELETE         0x2000

#define MENU_ROWS           22      /* visible track names */
#define MENU_COL_TRACKS     0
#define MENU_COL_LISTS      1
#define MENU_COL_SHUFFLE    2
#define MENU_COL_ALL        3
#define MENU_COL_NONE       4
#define MENU_COL_RANDOM     5
#define MENU_COL_EXIT       6

/* keyboard scancodes */
#define KEY_ESC     0x01
#define KEY_E       0x12
#define KEY_T       0x14
#define KEY_ENTER   0x1c
#define KEY_SPACE   0x39
#define KEY_F1      0x3b
#define KEY_F2      0x3c
#define KEY_F10     0x44
#define KEY_HOME    0x47
#define KEY_UP      0x48
#define KEY_PGUP    0x49
#define KEY_LEFT    0x4b
#define KEY_RIGHT   0x4d
#define KEY_END     0x4f
#define KEY_DOWN    0x50
#define KEY_PGDN    0x51

/* ---- globals owned by this module ---- */
i16 *g_playlist;                    /* DS:05ca track playlist (count = g_settings.playlist_count) */
GameSettings g_settings = {         /* DS:144c (values exactly as in the original data; note the
                                       GameOption layout in types.h gives laps.min = 0x101) */
    0,
    {100, 0, 100, 5, 1},
    {50, 0, 100, 10, 1},
    {5, 257, 100, 1, 1},
    {0, 1, 4, 1, 0},
    {200, 1, 1000, 20, 2},
    {50, 1, 400, 10, 2},
    {10, 1, 400, 10, 2},
    {0, 1, 1, 1, 2},
    {0, 1, 1, 1, 2},
    {60, 1, 300, 5, 6},
    {100, 1, 300, 20, 6},
    {1, 1, 1, 1, 2},
    {0, 1, 1, 1, 2}
};
char *g_track_names;                /* DS:4648 file list of the *.SS tracks (9 bytes per name) */
i16 g_track_count;                  /* DS:464c */

static char s_lists_menu[] = "LOAD,SAVE,DELETE,EXIT";  /* modified by list_select_dialog while drawing */
static i16 s_menu_cursor;           /* DS:16eb track select menu cursor (kept between calls) */
static i16 s_menu_top;              /* DS:16ed first visible track */
static char s_track_author[40];     /* DS:4520 author line of the track shown in the info screen */

/* 1413:0a4e (not in the function list; only called from track_info_screen) -
 * read the uppercased author string (file offset 0x17a) of track name into s_track_author */
static void read_track_author(char *name)
{
    char path[84];
    FILE *fp;
    i16 i;

    s_track_author[0] = 0;
    strcpy(path, g_track_dir);
    strcat(path, name);
    strcat(path, ".SS");
    fp = fopen(path, "rb");
    if (fp != NULL) {
        fseek(fp, (i32)sizeof(TrackFileHeader), SEEK_SET);
        i = 0;
        do {
            s_track_author[i] = (char)char_toupper_intl((uchar)fgetc(fp));
            i++;
        } while (s_track_author[i - 1] != 0);
        /* the original also called fclose(NULL) when fopen failed */
        fclose(fp);
    }
}

/* 3053:0008 (not in the function list; only this call site) - load the next image of the
 * archive being read sequentially and draw it opaque at x,y. The original routine also took a
 * palette (passed to 2a0b:0008 when non-NULL); the only caller passes NULL. */
static char show_image(i16 x, i16 y, char *name, uchar flags)
{
    byte *img = NULL;
    i16 h;
    i16 w;

    sprite_load(name, (void **)&img, flags);
    if (img == NULL)
        fatal_error("OoM [loadScr]");
    if (!(flags & SPR_LINEAR)) {
        h = img[1];
        w = img[0] * 4;
        /* trailing byte after the planes = padding columns */
        x_rect_fill_clipped(x, y, x + w - img[w * h + 2], y + h, 0, g_x_visible_page_offs);
        x_put_masked_pbm(x, y, img, g_x_visible_page_offs);
    }
    free(img);
    return 0;
}

/* 1fcc:00d4 (not in the function list) - track info screen: TOP10, name, author and preview;
 * with animate the preview shimmers until a key is pressed. Returns 1 if the track can't be read. */
char track_info_screen(i16 track, char animate)
{
    char path[80];
    byte *buf;
    i16 x;
    i16 y;
    char delta;
    uchar *rgb;

    strcpy(path, g_track_dir);
    strcat(path, file_list_entry(g_track_names, track));
    strcat(path, ".SS");
    if (!top10_load(path))
        return 1;
    tint_screen_rect(75, 67, 307, 160, 10, 10, 40, 50, g_cur_palette, g_x_visible_page_offs);
    draw_top10_list(80, 40);
    read_track_author(file_list_entry(g_track_names, track));
    tint_screen_rect(90, 20, 270, 52, 20, 20, 50, g_2050, g_cur_palette, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(60, 50, 60, g_cur_palette), g_font_main, 0);
    font_print(170, 29, file_list_entry(g_track_names, track), g_font_main, 1, g_x_visible_page_offs);
    if (s_track_author[0] != 0) {
        font_set_color(palette_find_nearest(50, 60, 50, g_cur_palette), g_font_2, 0);
        font_print(170, 39, s_track_author, g_font_2, 1, g_x_visible_page_offs);
    }
    tint_screen_rect(240, 15, 315, 65, 20, 20, 50, g_2050, g_cur_palette, g_x_visible_page_offs);
    draw_track_preview(file_list_entry(g_track_names, track), 245, 20);
    if (!animate)
        return 0;

    buf = malloc(0xa64);
    if (buf == NULL)
        return 0;
    x_get_pbm(245, 20, 64, 40, buf, g_x_visible_page_offs);
    while (!kbd_get_key(7)) {
        plat_idle();                /* port: emulated IRQs only run in plat_poll() */
        x = rnd(64);
        y = rnd(40);
        rgb = &g_palette_main[sprite_get_pixel(x, y, buf) * 3];
        delta = (char)(rnd(5) - 2);
        x_put_pix(x + 245, y + 20,
                  palette_find_nearest(rgb[0] + delta, rgb[1] + delta, rgb[2] + delta, g_cur_palette),
                  g_x_visible_page_offs);
    }
    free(buf);
    return 0;
}

/* 1fcc:0396 - position of track in the playlist or -1 */
i16 tracklist_find(i16 track)
{
    i16 i;

    for (i = 0; i < g_settings.playlist_count; i++)
        if (g_playlist[i] == track)
            return i;
    return -1;
}

/* 1fcc:03c3 - append track if not present; track < 0 appends all missing tracks */
void tracklist_add(i16 track)
{
    i16 i;

    if (track < 0) {
        for (i = 0; i < g_track_count; i++)
            if (tracklist_find(i) < 0)
                g_playlist[g_settings.playlist_count++] = i;
    } else if (tracklist_find(track) < 0) {
        g_playlist[g_settings.playlist_count++] = track;
    }
}

/* 1fcc:041a - remove track (shifting the rest down); track < 0 clears the playlist */
void tracklist_remove(i16 track)
{
    i16 i;

    if (track < 0) {
        g_settings.playlist_count = 0;
        return;
    }
    i = tracklist_find(track);
    if (i >= 0) {
        for (g_settings.playlist_count--; i < g_settings.playlist_count; i++)
            g_playlist[i] = g_playlist[i + 1];
    }
}

/* 1fcc:0466 - toggle track in/out of the playlist */
void tracklist_toggle(i16 track)
{
    if (tracklist_find(track) < 0)
        tracklist_add(track);
    else
        tracklist_remove(track);
}

/* 1fcc:0487 - playlist = all tracks in order */
void tracklist_select_all(void)
{
    for (g_settings.playlist_count = 0; g_settings.playlist_count < g_track_count;
         g_settings.playlist_count++)
        g_playlist[g_settings.playlist_count] = g_settings.playlist_count;
}

/* 1fcc:04b5 - shuffle the playlist */
void tracklist_shuffle(void)
{
    i16 i;
    i16 j;
    i16 tmp;

    for (i = 0; i < g_settings.playlist_count; i++) {
        tmp = g_playlist[i];
        j = rnd(g_settings.playlist_count);
        g_playlist[i] = g_playlist[j];
        g_playlist[j] = tmp;
    }
}

/* 1fcc:0510 (not in the function list) - track select menu (track list + LISTS/SHUFFLE/ALL/
 * NONE/RANDOM n/EXIT column) */
char track_select_menu(void)
{
    uchar palette[768];
    uchar remap[256];
    char labels[6][8];
    char rows;
    byte hl_color;
    char col;
    char done;
    i16 drawn_cursor;
    i16 i;
    i16 j;
    i16 y;
    i16 key;

    rows = MENU_ROWS;
    palette_load_into("/trckmenu.@p", palette, PAL_SEQUENTIAL);
    build_tint_remap(palette, remap, 45, 10, 45, g_2050);
    palette_fade(100, 0, 2, g_cur_palette);
    palette_fade(0, 0, 0, palette);
    show_image(0, 0, "", SPR_SEQUENTIAL);
    tint_screen_rect(0, 0, 320, 11, 30, 30, 40, g_2050, g_cur_palette, g_x_visible_page_offs);
    tint_screen_rect(0, 191, 320, 200, 20, 20, 30, g_2050, g_cur_palette, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(65, 45, 60, g_cur_palette), g_font_3, 0);
    font_print(160, 1, g_lang_strings[4], g_font_3, 1, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(45, 55, 45, g_cur_palette), g_font_2, 0);
    font_print(1, 193, "\x18\x19,PGUP,PGDN,ENTER: SELECT   \x1b\x1a: MENU   T: TOP10   ESC: EXIT",
               g_font_2, 0, g_x_visible_page_offs);
    tint_screen_rect(125, 26, 180, 112, 20, TINT_GREY, TINT_GREY, g_2050, g_cur_palette,
                     g_x_visible_page_offs);
    if (rows < g_track_count)   /* scroll bar */
        tint_screen_rect(5, 15, 8, 188, 10, 10, 20, g_2050, g_cur_palette, g_x_visible_page_offs);
    /* the collision map buffer is free here: use it to keep the menu background */
    x_get_pbm(0, 0, 320, 200, g_track_height_map, g_x_visible_page_offs);
    copy_screen_page(g_x_visible_page_offs, g_x_hidden_page_offs);
    palette_fade(0, 100, 2, palette);
    hl_color = palette_find_nearest(50, 10, 10, g_cur_palette);
    col = MENU_COL_TRACKS;
    drawn_cursor = -1;
    done = 0;

    while (!done) {
        if (drawn_cursor != s_menu_cursor) {
            x_put_pbm_region(0, 0, 0, 10, 80, (char)182, g_track_height_map, g_x_hidden_page_offs);
            x_put_pbm_region(0, 0, 180, 3, 50, 10, g_track_height_map, g_x_hidden_page_offs);
            x_put_pbm_region(0, 0, 127, 29, 70, 100, g_track_height_map, g_x_hidden_page_offs);
            if (col == MENU_COL_TRACKS)
                draw_bevel_panel(15, (s_menu_cursor - s_menu_top) * 8 + 12, 64, 10, 50, 10, 10,
                                 g_x_hidden_page_offs);
            else
                draw_bevel_panel(127, col * 13 + 16, 50, 11, 52, 10, 10, g_x_hidden_page_offs);
            font_set_color(palette_find_nearest(62, 50, 62, g_cur_palette), g_font_main, 0);
            memcpy(labels, "LISTS\0\0\0SHUFFLE\0ALL\0\0\0\0\0NONE\0\0\0\0RANDOM\0\0EXIT\0\0\0", 48);
            for (i = 0; i < 6; i++)
                font_print(153, i * 13 + 32, labels[i], g_font_main, 1, g_x_hidden_page_offs);
            if ((i16)g_05c6 > g_track_count)
                g_05c6 = g_track_count;
            font_print_int(183, 84, g_05c6, g_font_main, 1, g_x_hidden_page_offs);
            font_set_color(palette_find_nearest(70, 55, 70, g_cur_palette), g_font_main, 0);
            font_print_int(210, 3, g_settings.playlist_count, g_font_main, 2, g_x_hidden_page_offs);
            font_print(211, 3, "/", g_font_main, 0, g_x_hidden_page_offs);
            font_print_int(216, 3, g_track_count, g_font_main, 0, g_x_hidden_page_offs);
            if (rows < g_track_count) {
                y = (i16)((i32)s_menu_cursor * 166 / g_track_count) + 15;
                x_rect_fill_clipped(5, y, 8, y + 6, hl_color, g_x_hidden_page_offs);
            }
            for (i = 0; i < rows; i++) {
                for (j = 0; j < g_settings.playlist_count; j++) {
                    if (g_playlist[j] == i + s_menu_top) {
                        remap_screen_rect(18, i * 8 + 13, 72, i * 8 + 22, remap, g_x_hidden_page_offs);
                        break;
                    }
                }
                if (i + s_menu_top < g_track_count)
                    font_print(20, i * 8 + 14, file_list_entry(g_track_names, i + s_menu_top),
                               g_font_main, 0, g_x_hidden_page_offs);
            }
            x_page_flip(0, 0);
            drawn_cursor = s_menu_cursor;
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        key = kbd_get_key(col + 1);
        switch (key) {
        case KEY_F1:
            help_show("track_menu");
            break;
        case KEY_ESC:
        case KEY_F10:
            done = 1;
            break;
        case KEY_LEFT:
            drawn_cursor = -1;
            if (col == MENU_COL_RANDOM) {
                if ((i16)g_05c6 > 1)
                    g_05c6--;
            } else {
                col = MENU_COL_TRACKS;
            }
            break;
        case KEY_RIGHT:
            drawn_cursor = -1;
            if (col == MENU_COL_RANDOM)
                g_05c6++;
            else if (col == MENU_COL_TRACKS)
                col = MENU_COL_LISTS;
            break;
        case KEY_ENTER:
        case KEY_SPACE:
            drawn_cursor = -1;
            if (col > 0)
                play_menu_click();
            switch (col) {
            case MENU_COL_TRACKS:
                j = -1;
                for (i = 0; i < g_settings.playlist_count; i++) {
                    if (g_playlist[i] == s_menu_cursor) {
                        j = i;
                        break;
                    }
                }
                if (j < 0) {
                    if (file_list_entry(g_track_names, s_menu_cursor)[0] != 0)
                        g_playlist[g_settings.playlist_count++] = s_menu_cursor;
                } else {
                    for (g_settings.playlist_count--; j < g_settings.playlist_count; j++)
                        g_playlist[j] = g_playlist[j + 1];
                }
                break;
            case MENU_COL_LISTS:
                tracklist_menu(150, 20);
                break;
            case MENU_COL_SHUFFLE:
                tracklist_shuffle();
                break;
            case MENU_COL_ALL:
                for (g_settings.playlist_count = 0; g_settings.playlist_count < g_track_count;
                     g_settings.playlist_count++)
                    g_playlist[g_settings.playlist_count] = g_settings.playlist_count;
                break;
            case MENU_COL_NONE:
                g_settings.playlist_count = 0;
                break;
            case MENU_COL_RANDOM:
                /* g_05c6 different random tracks (retry on duplicates) */
                for (g_settings.playlist_count = 0; g_settings.playlist_count < (i16)g_05c6;
                     g_settings.playlist_count++) {
                    g_playlist[g_settings.playlist_count] = rnd(g_track_count);
                    for (i = 0; i < g_settings.playlist_count; i++) {
                        if (g_playlist[i] == g_playlist[g_settings.playlist_count]) {
                            g_settings.playlist_count--;
                            break;
                        }
                    }
                }
                break;
            default:            /* EXIT */
                done = 1;
                break;
            }
            break;
        case KEY_E:
        case KEY_T:
        case KEY_F2:
            if (col == MENU_COL_TRACKS) {
                x_put_pbm_region(0, 0, 100, 20, 240, (char)190, g_track_height_map,
                                 g_x_visible_page_offs);
                track_info_screen(s_menu_cursor, 1);
                x_put_pbm_region(0, 0, 80, 0, 240, (char)190, g_track_height_map,
                                 g_x_visible_page_offs);
                drawn_cursor = -1;
            }
            break;
        case KEY_HOME:
            if (col == MENU_COL_TRACKS)
                s_menu_cursor = 0;
            break;
        case KEY_END:
            if (col == MENU_COL_TRACKS)
                s_menu_cursor = g_track_count;
            break;
        case KEY_UP:
            if (col == MENU_COL_TRACKS) {
                s_menu_cursor--;
            } else {
                col--;
                drawn_cursor = -1;
            }
            break;
        case KEY_DOWN:
            if (col == MENU_COL_TRACKS) {
                s_menu_cursor++;
            } else if (col < MENU_COL_EXIT) {
                col++;
                drawn_cursor = -1;
            }
            break;
        case KEY_PGUP:
            if (col == MENU_COL_TRACKS)
                s_menu_cursor -= rows - 1;
            break;
        case KEY_PGDN:
            if (col == MENU_COL_TRACKS)
                s_menu_cursor += rows - 1;
            break;
        }

        if (s_menu_cursor < 0)
            s_menu_cursor = 0;
        if (s_menu_cursor > g_track_count - 1)
            s_menu_cursor = g_track_count - 1;
        if (s_menu_top > s_menu_cursor)
            s_menu_top = s_menu_cursor;
        if (s_menu_cursor - rows + 1 > s_menu_top)
            s_menu_top = s_menu_cursor - rows + 1;
        if (s_menu_top < 0)
            s_menu_top = 0;
    }
    palette_fade(100, 0, 2, g_cur_palette);
    return 0;
}

/* 1fcc:3e7f - build the track file list from pattern; (re)allocates the playlist */
i16 scan_tracks(char *pattern)
{
    i16 count;

    free(g_playlist);
    count = build_file_list(pattern, &g_track_names, 1, MAX_TRACKS);
    g_playlist = malloc((u16)(count * sizeof(i16) + 4));
    if (g_playlist == NULL)
        fatal_error("OoM [tracks]");
    return count;
}

/* 1fcc:40df - sort the track names (exchange sort, ascending) */
void sort_track_names(void)
{
    char tmp[10];
    i16 i;
    i16 j;

    for (i = 0; i < g_track_count; i++) {
        for (j = 0; j < g_track_count; j++) {
            if (strcmp(file_list_entry(g_track_names, i), file_list_entry(g_track_names, j)) < 0) {
                strcpy(tmp, file_list_entry(g_track_names, j));
                strcpy(file_list_entry(g_track_names, j), file_list_entry(g_track_names, i));
                strcpy(file_list_entry(g_track_names, i), tmp);
            }
        }
    }
}

/*
 * 1fcc:4d85 - SLICKS.TRK: "SSTrk\x1a", BE list count, per list: BE track count, 21-byte name,
 * 8-byte track names. index < 0: return the list count and malloc the 21-byte names into
 * *names_out. index >= 0: load that list into the playlist (unknown tracks skipped), return 0.
 */
i16 tracklist_file_read(i16 index, char **names_out)
{
    FILE *fp;
    char track[9];
    char *names = NULL;
    i16 count;
    i16 list;
    i16 ntracks;
    i16 pos;
    i16 i;
    i16 t;
    char c;
    i16 k;

    /* the original wrote through names_out unconditionally, also when the caller passed NULL
     * (zeroing the INT 0 vector at 0000:0000) */
    if (names_out != NULL)
        *names_out = NULL;
    fp = fopen("SLICKS.TRK", "rb");
    if (fp == NULL)
        return 0;
    if (fgetc(fp) != 'S' || fgetc(fp) != 'S' || fgetc(fp) != 'T' || fgetc(fp) != 'r') {
        fclose(fp);
        return 0;
    }
    fgetc(fp);
    fgetc(fp);
    count = fread_word_be(fp);
    if (index < 0) {
        names = malloc((u16)(count * TRK_LIST_NAME_LEN));  /* 16-bit size_t */
        *names_out = names;
        if (names == NULL)
            return 0;               /* (file left open, as in the original) */
    }
    pos = 0;
    for (list = 0; list < count; list++) {
        ntracks = fread_word_be(fp);
        for (k = 0; k < TRK_LIST_NAME_LEN; k++) {
            c = (char)fgetc(fp);
            if (index < 0)
                names[pos++] = c;
        }
        if (index == list) {
            g_settings.playlist_count = 0;
            for (i = 0; i < ntracks; i++) {
                for (t = 0; t < 8; t++)
                    track[t] = (char)fgetc(fp);
                track[8] = 0;
                for (t = 0; t < g_track_count; t++) {
                    if (stricmp(file_list_entry(g_track_names, t), track) == 0) {
                        g_playlist[g_settings.playlist_count++] = t;
                        break;
                    }
                }
            }
            fclose(fp);
            return 0;
        }
        for (i = 0; i < (i16)(ntracks * 8); i++)
            fgetc(fp);
    }
    fclose(fp);
    return count;
}

/*
 * 1fcc:4f80 - rewrite SLICKS.TRK (via DEL_THIS.$$$) dropping list del_index; when new_name is
 * given the current playlist is appended under that name. Returns nonzero on error.
 */
char tracklist_file_write(i16 del_index, char *new_name)
{
    FILE *in;
    FILE *out;
    i16 count;
    i16 list;
    i16 ntracks;
    i16 i;
    i16 b;
    i16 k;

    count = 0;
    rename("SLICKS.TRK", "DEL_THIS.$$$");
    in = fopen("DEL_THIS.$$$", "rb");
    /* the original read from (and later closed) a NULL FILE* if there was no old file */
    if (in != NULL && fgetc(in) == 'S' && fgetc(in) == 'S' && fgetc(in) == 'T' && fgetc(in) == 'r') {
        fgetc(in);
        fgetc(in);
        count = fread_word_be(in);
    }
    out = fopen("SLICKS.TRK", "wb");
    if (out == NULL)
        return 1;           /* (DEL_THIS.$$$ left behind, as in the original) */
    fputs("SSTrk\x1a", out);
    fwrite_word_be(new_name == NULL ? count - 1 : count + 1, out);
    for (list = 0; list < count; list++) {
        ntracks = fread_word_be(in);
        if (list != del_index)
            fwrite_word_be(ntracks, out);
        for (i = 0; i < (i16)(ntracks * 8 + TRK_LIST_NAME_LEN); i++) {
            b = fgetc(in);
            if (list != del_index)
                fputc((char)b, out);
        }
    }
    if (in != NULL)
        fclose(in);
    remove("DEL_THIS.$$$");
    if (new_name != NULL) {
        fwrite_word_be(g_settings.playlist_count, out);
        for (k = 0; k < 20; k++)
            fputc(new_name[k], out);
        fputc(0, out);
        for (i = 0; i < g_settings.playlist_count; i++)
            for (k = 0; k < 8; k++)
                fputc((byte)file_list_entry(g_track_names, g_playlist[i])[k], out);
    }
    fclose(out);
    return 0;
}

/* 1fcc:51ba - LOAD/SAVE/DELETE popup for the saved track lists (one action per call) */
char tracklist_menu(i16 x, i16 y)
{
    char name[23];
    char *names;
    i16 count;
    i16 sel;
    char done;

    count = tracklist_file_read(-1, &names);
    done = 0;
    while (!done) {
        done = 1;
        sel = list_select_dialog(x, y, x + 130, y + 70, s_lists_menu, names,
                                 TRK_LIST_NAME_LEN, count, 0, g_font_main, 0);
        if (sel >= LIST_LOAD && sel < LIST_SAVE && count > 0) {
            tracklist_file_read(sel, NULL);
        } else if (sel >= LIST_SAVE - 1 && sel < 8000 && g_settings.playlist_count > 0) {
            if ((char)text_input_dialog(185, 40, "NEW TRACK LIST", name, 20, g_font_main, 3) == 0) {
                tracklist_file_write(-1, name);
                free(names);
                count = tracklist_file_read(-1, &names);
            }
        } else if (sel >= LIST_DELETE && sel < LIST_DELETE + 4008) {
            if (message_popup("DELETE THIS TRACKLIST? (Y/N)", 160, 100, g_font_3, 0) == 0x15) {
                tracklist_file_write(sel - LIST_DELETE, NULL);
                free(names);
                count = tracklist_file_read(-1, &names);
            }
        }
    }
    free(names);
    return 0;
}
