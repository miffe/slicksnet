/*
 * top10.c - best-lap TOP10 table stored in the .SS track file (segment 1413 + 1fcc:00a4).
 *
 * File layout from offset 5: format byte (must be 2), BE word, then 11 records of
 * 29 bytes entry + BE checksum word c + check byte (c + 0x66), then BE race count and a
 * table checksum byte (low byte of the sum of ((c | 0x24) ^ 100)). See TrackFileHeader.
 */
#include "slicks.h"

/* ---- globals owned by this module ----------------------------------------------------- */
uchar g_22bc = '.';                     /* DS:22bc date separator character */
uchar g_22bd = 0;                       /* DS:22bd date order: 0 = day.month, 1 = month.day */
Top10Entry g_top10[11];                 /* DS:4656 [0] = track record, [1..10] the list */
i16 g_top10_race_count;                /* DS:4795 stored after the TOP10 in the track file */

#define TOP10_ENTRIES       11
#define TRACK_FORMAT        2
#define TOP10_FILE_OFFSET   8
#define TIME_VALID_MAX      30000

/* per-byte checksum term of a TOP10 record */
#define TOP10_SUM_BYTE(b)   (((uint)(byte)(b) ^ 0x7B) + 3)

/* 1413:0b66 - read the TOP10 table from a track file; false (table cleared) if not format 2.
   Checksum errors are fatal once a non-empty record has been seen. */
bool top10_load(char *path)
{
    FILE *fp;
    bool any_entry;
    uint table_sum;
    uint sum;
    int i;
    signed char k;
    int c;

    fp = fopen(path, "rb");
    /* the original did not check fp: a missing file read garbage (never format 2) and then
       called fclose(NULL); a NULL FILE* would fault here, so take the "not format 2" path */
    if (fp == NULL || (fseek(fp, 5, SEEK_CUR), fgetc(fp)) != TRACK_FORMAT) {
        if (fp != NULL)
            fclose(fp);
        for (k = 0; k < TOP10_ENTRIES; k++)
            g_top10[k].time = 0;
        g_top10_race_count = 0;
        return 0;
    }
    fread_word_be(fp);
    any_entry = 0;
    table_sum = 0;
    for (i = 0; i < TOP10_ENTRIES; i++) {
        sum = 0;
        for (k = 0; k < (signed char)sizeof(Top10Entry); k++) {
            c = fgetc(fp);
            ((char *)&g_top10[i])[k] = (char)c;
            sum += ((uint)c ^ 0x7B) + 3;
        }
        g_top10[i].name[19] = '\0';
        if (g_top10[i].time < 3)
            g_top10[i].time = 0;
        else
            any_entry = 1;
        /* the check byte is only read if the checksum word matched */
        if ((uint)fread_word_be(fp) != sum || (uint)(byte)(sum + 0x66) != (uint)fgetc(fp)) {
            if (any_entry)
                fatal_error("TOP10 error [1]");
        }
        table_sum += (sum | 0x24) ^ 100;
    }
    g_top10_race_count = fread_word_be(fp);
    if ((uint)fgetc(fp) != (table_sum & 0xFF) && any_entry)
        fatal_error("Top10 error [2]");
    fclose(fp);
    return 1;
}

/* 1413:0ce9 - write the TOP10 table back into a track file (format 2 only); [1] becomes the
   track record if it is better than [0] or [0] is empty. false if the file can't be opened. */
bool top10_save(char *path)
{
    FILE *fp;
    uint sum;
    i16 table_sum;
    signed char i, k;

    fp = fopen(path, "r+b");
    if (fp == NULL)
        return 0;
    fseek(fp, 5, SEEK_CUR);
    if (fgetc(fp) == TRACK_FORMAT) {
        if (g_top10[1].time < g_top10[0].time || g_top10[0].time < 2)
            memcpy(&g_top10[0], &g_top10[1], sizeof(Top10Entry));
        fseek(fp, TOP10_FILE_OFFSET, SEEK_SET);
        table_sum = 0;
        for (i = 0; i < TOP10_ENTRIES; i++) {
            sum = 0;
            for (k = 0; k < (signed char)sizeof(Top10Entry); k++) {
                byte b = ((byte *)&g_top10[i])[k];
                fputc(b, fp);
                sum += TOP10_SUM_BYTE(b);
            }
            fwrite_word_be(sum, fp);
            fputc((byte)(sum + 0x66), fp);
            table_sum += (sum | 0x24) ^ 100;
        }
        fwrite_word_be(g_top10_race_count, fp);
        fputc((byte)table_sum, fp);
    }
    fclose(fp);
    return 1;
}

/* 1413:0f5c - draw the TOP10 list at x,y (rank, name, computer icon, time, date, car picture);
   rows reached by players in this race are underlaid with the player's colour gradient */
void draw_top10_list(i16 x, i16 y)
{
    signed char i, k;
    signed char pos;
    uchar color;
    i16 row_y;
    Top10Entry *e;

    g_font_shadow_color = palette_find_nearest(20, 20, 20, g_cur_palette);
    for (i = 0; i < 4; i++) {
        pos = (signed char)g_finish_pos[i];
        if (pos > 0 && pos <= 10) {
            for (k = 0; k < 5; k++)
                x_rect_fill_clipped(x, pos * 9 + y + k + 20, x + 225, pos * 9 + y + k + 22,
                                    (byte)(i * 5 + k + 1), g_x_visible_page_offs);
        }
    }
    for (i = 1; i < TOP10_ENTRIES; i++) {
        color = palette_find_nearest(63, (char)(63 - (i << 1)), 13, g_cur_palette);
        font_set_color(color, g_font_main, 0);
        font_set_color(color, g_font_2, 0);
        e = &g_top10[i];
        if (e->time <= 1 || e->time >= TIME_VALID_MAX)
            continue;
        row_y = y + i * 9 + 20;
        font_print_int(x + 5, row_y, i, g_font_main, 0, g_x_visible_page_offs);
        font_print(x + (e->player_type_plus2 & 2) * 4 + 20, row_y, e->name, g_font_main, 4,
                   g_x_visible_page_offs);
        if (e->player_type_plus2 & 2)
            put_image16(x + 20, row_y, g_image16_448c, g_x_visible_page_offs);
        draw_time_value(x + 137, row_y, e->time, g_font_main, 0, 1);
        if (e->day != 0) {
            font_draw_char(x + 181, row_y + 1, g_22bc, g_font_2, 0, g_x_visible_page_offs);
            font_draw_char(x + 192, row_y + 1, g_22bc, g_font_2, 0, g_x_visible_page_offs);
            font_print_int(x + (signed char)g_22bd * 11 + 177, row_y + 1, (signed char)e->month,
                           g_font_2, 1, g_x_visible_page_offs);
            font_print_int(x + 188 - (signed char)g_22bd * 11, row_y + 1, (signed char)e->day,
                           g_font_2, 1, g_x_visible_page_offs);
            font_print_int(x + 196, row_y + 1, e->year, g_font_2, 0, g_x_visible_page_offs);
        }
        if (e->car_plus1 != 0)
            put_image16(x + 215, row_y, g_car_images16[(signed char)e->car_plus1 - 1],
                        g_x_visible_page_offs);
    }
}

/* 1fcc:00a4 - empty the TOP10 table and write it to the track file */
void top10_clear_and_save(char *filename)
{
    signed char i;

    for (i = 0; i < TOP10_ENTRIES; i++)
        g_top10[i].time = 0;
    g_top10_race_count = 0;
    top10_save(filename);
}
