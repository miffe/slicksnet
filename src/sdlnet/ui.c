/*
 * ui.c - small dialog widgets: text input box (2a62), list/menu selection dialog (2ec3),
 * message popup (3000), busy indicator (30af) and the line editor (30bc).
 */
#include "slicks.h"

/* scancodes returned by kbd_get_key */
#define SC_ESC          0x01
#define SC_BACKSPACE    0x0E
#define SC_TAB          0x0F
#define SC_ENTER        0x1C
#define SC_SPACE        0x39
#define SC_F10          0x44
#define SC_HOME         0x47
#define SC_UP           0x48
#define SC_PGUP         0x49
#define SC_LEFT         0x4B
#define SC_RIGHT        0x4D
#define SC_END          0x4F
#define SC_DOWN         0x50
#define SC_PGDN         0x51

#define FONT_COLOR0(f)  (((byte *)(f))[sizeof(FontHeader)])  /* first entry of the font palette */

/* ---- globals ----------------------------------------------------------------- */

signed char g_2050 = 0x42;      /* DS:2050 tint percentage used for dialog shading */
static char g_busy_shown;       /* DS:2334 busy icon is on screen */
static uchar g_busy_counter;    /* DS:2335 cycles the busy icon colour */
uchar *g_cur_palette;           /* DS:66d8 current palette pointer (usually -> g_palette_buf) */
/* DS:6f8c background under the busy icon. x_get_pbm(.., 7, 8, ..) stores a 2-byte header +
 * 4 planes x 2 x 8 bytes + padding (> 64 bytes); the original buffer sat at the end of DS so the
 * overrun was harmless - here it clobbered g_cur_palette, so the buffer is larger. */
static byte g_busy_bg[96];

/* ---- functions --------------------------------------------------------------- */

/* 2a62:0005  Shaded box with a prompt and a line editor. Returns 1 if the input is empty
   (cancelled or out of memory), else 0. flags: TI_* (text_input_line) plus 0x100 = don't
   save/restore the background. */
i16 text_input_dialog(i16 x, i16 y, const char *prompt, char *buffer, signed char maxlen,
                      FontHeader *font, uint flags)
{
    i16 field_w;
    i16 box_h;
    i16 box_w;
    i16 prompt_w;
    byte *bg = NULL;
    byte old_color;

    field_w = (signed char)font->space_width * maxlen;
    box_h = (signed char)font->height + 3;
    prompt_w = font_text_width(prompt, font, 0) + 7;
    box_w = field_w + 4;
    if (box_w < prompt_w)
        box_w = prompt_w;

    if (!(flags & TI_NO_SAVE)) {
        bg = malloc((u16)(box_w * (box_h * 2) + 10));
        if (bg == NULL) {
            buffer[0] = '\0';
            return 1;
        }
        x_get_pbm(x, y - (signed char)font->height, box_w - 4, (byte)(box_h * 2 - 2), bg,
                  g_x_visible_page_offs);
    }
    tint_screen_rect(x, y - 1, x + field_w, y + box_h, 15, TINT_GREY, TINT_GREY, g_2050,
                     g_cur_palette, g_x_visible_page_offs);
    old_color = font_set_color(palette_find_nearest(60, 50, 20, g_cur_palette), font, 0);
    font_print(x + 3, y - (signed char)font->height + 1, prompt, font, 0, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(60, 40, 60, g_cur_palette), font, 0);
    text_input_line(x + 1, y + 2, buffer, maxlen, font, flags);
    font_set_color(old_color, font, 0);
    if (bg != NULL)
        x_put_pbm(x, y - (signed char)font->height, bg, g_x_visible_page_offs);
    /* note: the original never frees bg (memory leak kept) */
    if (buffer[0] == '\0')
        return 1;
    return 0;
}

/* 2ec3:0009  Draw a comma-separated item list right-aligned at x, one item per line,
   highlighting item `selected` with sel_color. A leading '-' of an item is not drawn.
   selected < 0 only measures. Returns max_width + item_count * 256. */
i16 draw_menu_items(char *items, i16 x, i16 y, FontHeader *font, signed char selected,
                    byte sel_color)
{
    i16 start = 0;
    i16 max_width = 0;
    i16 count = 0;
    i16 line_y = y + 3;
    i16 i;
    i16 w;
    char saved;
    byte old_color;

    for (i = 0; !(i > 0 && items[i - 1] == '\0'); i++) {
        if (items[i] != ',' && items[i] != '\0')
            continue;
        if (items[start] == '-')
            start++;
        saved = items[i];
        items[i] = '\0';
        if (selected < 0) {
            w = font_text_width(items + start, font, 0);
            if (w > max_width)
                max_width = w;
        } else {
            old_color = font_set_color(selected == count ? sel_color
                                       : palette_find_nearest(40, 40, 40, g_cur_palette),
                                       font, 0);
            font_print(x - 1, line_y, items + start, font, FONT_RIGHT, g_x_visible_page_offs);
            font_set_color(old_color, font, 0);
        }
        start = i + 1;
        line_y += font->height + 1;
        items[i] = saved;
        count++;
    }
    return max_width + count * 0x100;
}

/* 2ec3:0142  Scrollable list box (x1,y1)-(x2,y2) of `count` strings spaced `stride` bytes
   apart, with an optional side menu (comma-separated, drawn left of the box; first char
   < 10 = initially selected menu item). sel < 0 means "menu item -1-sel selected".
   Keys: Up/Down/PgUp/PgDn/Home/End move, Left enters the menu, Right/Tab leave/cycle it,
   Enter/Space/F10 accept, Esc/Backspace cancel (-1, or the initial sel with LS_CANCEL_KEEP).
   Returns sel + menu_item * 0x1000, or -1 if out of memory. */
i16 list_select_dialog(i16 x1, i16 y1, i16 x2, i16 y2, char *menu, char *list,
                       signed char stride, i16 count, i16 sel, FontHeader *font, i16 flags)
{
    signed char menu_sel = 0;
    i16 orig_sel;
    i16 bg_size;
    byte *bg;               /* original background of the box; second half: tinted box */
    byte *box_bg;
    byte *menu_bg = NULL;
    i16 menu_count = 0;
    i16 menu_w = 0;
    i16 menu_h;
    i16 top;
    i16 rows;
    i16 inner_h;
    i16 thumb_h = 0;
    byte old_color;
    byte col_sel, col_light, col_dark, col_pulse, prev_color;
    u32 last_tick = 0;
    i16 pulse;
    signed char pulse_step;
    signed char redraw_list;    /* -1 = all rows, n = rows n and n-1, 0 = nothing */
    char redraw_menu;
    char done;
    char menu_mode;             /* keys go to the side menu */
    i16 key;
    i16 i;
    i16 row_y;
    i16 h;

    if (sel < 0) {
        menu_sel = (signed char)(0xFF - sel);
        sel = 0;
    }
    orig_sel = sel;
    bg_size = (x2 - x1 + 1) * (y2 - y1 + 1) + 10;
    bg = malloc((u16)(bg_size * 2));
    if (bg == NULL)
        return -1;

    if (menu[0] != '\0') {
        if ((uchar)menu[0] < 10) {
            menu_sel = menu[0];
            menu++;
        }
        i = draw_menu_items(menu, x1, y1, font, -1, 40);
        menu_count = (uint)i >> 8;
        menu_w = i & 0xFF;
        menu_h = ((signed char)font->height + 1) * menu_count;
        {
            /* an item starting with '-' sets menu_sel to the item count (reset to 0 below) */
            char at_item_start = 1;
            for (i = 0; i <= 0 || menu[i] != '\0'; i++) {
                if (at_item_start && menu[i] == '-')
                    menu_sel = (signed char)menu_count;
                at_item_start = menu[i] == ',';
            }
        }
        menu_bg = malloc((u16)((menu_w + 11) * (menu_h + 4) + 10));
        if (menu_bg == NULL) {
            free(bg);
            return -1;
        }
        x_get_pbm(x1 - menu_w - 4, y1 + 1, menu_w + 7, (byte)(menu_h + 3), menu_bg,
                  g_x_visible_page_offs);
        tint_screen_rect(x1 - menu_w - 4, y1 + 1, x1 + 2, y1 + menu_h + 4, 7, 7, 7, g_2050,
                         g_cur_palette, g_x_visible_page_offs);
        x_rect_fill_clipped(x1 - menu_w - 4, y1 + 1, x1, y1 + 2,
                            palette_find_nearest(40, 40, 30, g_cur_palette), g_x_visible_page_offs);
        x_rect_fill_clipped(x1 - menu_w - 4, y1 + menu_h + 3, x1, y1 + menu_h + 4,
                            palette_find_nearest(40, 40, 30, g_cur_palette), g_x_visible_page_offs);
        draw_menu_items(menu, x1, y1, font, menu_sel, 40);
    }
    if (menu_sel >= menu_count)
        menu_sel = 0;

    top = 0;
    h = (signed char)font->height;
    inner_h = y2 - y1 - 10;
    rows = inner_h / (h + 2);
    if (rows < count) {
        top = sel - rows / 2;
        if (top + rows >= count)
            top = count - rows;
        if (top < 0)
            top = 0;
        thumb_h = (i16)(inner_h * rows) / count;
    }

    old_color = font_set_color(palette_find_nearest(50, 50, 60, g_cur_palette), font, 0);
    col_sel = palette_find_nearest(50, 20, 20, g_cur_palette);
    col_light = palette_find_nearest(60, 30, 30, g_cur_palette);
    col_dark = palette_find_nearest(45, 10, 10, g_cur_palette);
    box_bg = bg + bg_size;
    x_get_pbm(x1, y1, x2 - x1, (byte)(y2 - y1), bg, g_x_visible_page_offs);
    tint_screen_rect(x1, y1, x2, y2, 10, 10, 10, g_2050, g_cur_palette, g_x_visible_page_offs);
    if (count > rows)       /* scrollbar track */
        tint_screen_rect(x2 - 6, y1 + 4, x2 - 2, y2 - 7, 35, 35, 35, g_2050, g_cur_palette,
                         g_x_visible_page_offs);
    x_get_pbm(x1, y1, x2 - x1, (byte)(y2 - y1 - 2), box_bg, g_x_visible_page_offs);

    pulse = 50;
    pulse_step = 7;
    redraw_list = -1;
    redraw_menu = 1;
    done = 0;
    menu_mode = 0;
    g_last_scancode = 0x80;

    while (!done) {
        if (sel < 0)
            sel = 0;
        if (sel >= count && count > 0)
            sel = count - 1;
        if (top > sel) {
            top = sel;
            redraw_list = -1;
        }
        if (sel - rows + 1 > top) {
            top = sel - rows + 1;
            redraw_list = -1;
        }
        if (count <= 0 && menu_count != 0)
            menu_mode = 1;

        col_pulse = palette_find_nearest((signed char)(pulse + 30), (signed char)(pulse + 30),
                                         (signed char)(pulse / 2 + 30), g_cur_palette);
        if (BIOS_TICKS != last_tick) {
            last_tick = BIOS_TICKS;
            pulse += pulse_step;
            if (pulse > 50 || pulse < 0)
                pulse_step = -pulse_step;
        }
        if (redraw_menu || menu_mode) {
            draw_menu_items(menu, x1, y1, font, menu_sel, col_pulse);
            redraw_menu = 0;
        }

        if (redraw_list != 0) {
            for (i = 0; i < rows; i++) {
                if (redraw_list >= 0 && redraw_list != top + i && redraw_list - 1 != top + i)
                    continue;
                row_y = y1 + (h + 2) * i + 4;
                x_put_pbm_region(x1, y1, 0, row_y - y1, x2 - x1, (char)(h + 2), box_bg,
                                 g_x_visible_page_offs);
                if (top + i >= count)
                    continue;
                if (top + i == sel) {
                    x_rect_fill_clipped(x1 + 7, row_y + 2, x2 - 6, row_y + h + 1, col_sel,
                                        g_x_visible_page_offs);
                    x_rect_fill_clipped(x1 + 7, row_y, x2 - 6, row_y + 2, col_light,
                                        g_x_visible_page_offs);
                    x_rect_fill_clipped(x1 + 7, row_y + h, x2 - 6, row_y + h + 2, col_dark,
                                        g_x_visible_page_offs);
                }
                font_print(x1 + 10, row_y + 1, list + (top + i) * stride, font, 0,
                           g_x_visible_page_offs);
            }
            if (count > rows) {     /* scrollbar thumb */
                x_put_pbm_region(x1, y1, x2 - x1 - 6, 5, 4, (char)(y2 - y1 - 10), box_bg,
                                 g_x_visible_page_offs);
                row_y = y1 + (i16)((y2 - y1 - 10) * top) / count + 4;
                x_rect_fill_clipped(x2 - 6, row_y, x2 - 2, row_y + 1, col_light,
                                    g_x_visible_page_offs);
                x_rect_fill_clipped(x2 - 6, row_y, x2 - 5, row_y + thumb_h, col_light,
                                    g_x_visible_page_offs);
                x_rect_fill_clipped(x2 - 6, row_y + thumb_h, x2 - 2, row_y + thumb_h + 1,
                                    col_dark, g_x_visible_page_offs);
                x_rect_fill_clipped(x2 - 3, row_y, x2 - 2, row_y + thumb_h, col_dark,
                                    g_x_visible_page_offs);
                x_rect_fill_clipped(x2 - 5, row_y + 1, x2 - 3, row_y + thumb_h, col_sel,
                                    g_x_visible_page_offs);
            }
            redraw_list = 0;
        } else if (!menu_mode) {
            /* pulse the selected entry */
            prev_color = font_set_color(col_pulse, font, 0);
            font_print(x1 + 10, y1 + (h + 2) * (sel - top) + 5, list + sel * stride, font, 0,
                       g_x_visible_page_offs);
            font_set_color(prev_color, font, 0);
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        key = (signed char)kbd_get_key((uchar)(menu_mode * 4 + 2));
        switch (key) {
        case SC_ESC:
        case SC_BACKSPACE:
            sel = -1;
            menu_sel = 0;
            if (flags & LS_CANCEL_KEEP)
                sel = orig_sel;
            done = 1;
            break;
        case SC_ENTER:
        case SC_SPACE:
        case SC_F10:
            done = 1;
            break;
        case SC_TAB:
            redraw_menu = 1;
            menu_sel++;
            if (menu_sel >= menu_count)
                menu_sel = 0;
            pulse = 50;
            break;
        case SC_LEFT:
            if (menu_count > 1)
                menu_mode = 1;
            break;
        case SC_RIGHT:
            redraw_menu = 1;
            pulse = 50;
            menu_mode = 0;
            break;
        case SC_UP:
            if (menu_mode) {
                if (menu_sel > 0)
                    menu_sel--;
            } else if (sel > 0) {
                redraw_list = (signed char)sel;
                sel--;
            }
            break;
        case SC_DOWN:
            if (menu_mode) {
                if (menu_sel < menu_count - 1)
                    menu_sel++;
            } else if (count - 1 > sel) {
                sel++;
                redraw_list = (signed char)sel;
            }
            break;
        case SC_PGUP:
            if (!menu_mode) {
                sel -= rows - 1;
                redraw_list = -1;
            }
            break;
        case SC_PGDN:
            if (!menu_mode) {
                sel += rows - 1;
                redraw_list = -1;
            }
            break;
        case SC_HOME:
            if (!menu_mode && sel != 0) {
                sel = 0;
                redraw_list = -1;
            }
            break;
        case SC_END:
            if (!menu_mode && sel < count) {
                sel = count - 1;
                redraw_list = -1;
            }
            break;
        }
    }

    if (!((signed char)flags & LS_NO_RESTORE))
        x_put_pbm(x1, y1, bg, g_x_visible_page_offs);
    free(bg);
    if (menu_bg != NULL) {
        x_put_pbm(x1 - menu_w - 4, y1 + 1, menu_bg, g_x_visible_page_offs);
        free(menu_bg);
    }
    font_set_color(old_color, font, 0);
    g_last_scancode = 0x80;
    if (menu_sel != 0)
        sel += menu_sel << 12;
    return sel;
}

/* 3000:0002  Framed message box centred on (cx,cy). Unless flags & MP_NO_WAIT it saves the
   background, waits for a key and restores. flags & 4 = draw text with shadow.
   Returns the key (0 with MP_NO_WAIT). */
byte message_popup(const char *text, i16 cx, i16 cy, FontHeader *font, byte flags)
{
    byte key = 0;
    i16 half_w;
    i16 box_h;
    byte *bg = NULL;
    byte old_color;

    half_w = font_text_width(text, font, 0) / 2 + 7;
    box_h = (signed char)font->height + 8;
    if (!(flags & MP_NO_WAIT)) {
        bg = malloc((u16)((half_w * 2 + 4) * (box_h + 1) + 10));
        if (bg != NULL)
            x_get_pbm(cx - half_w, cy - 4, half_w * 2, (byte)box_h, bg, g_x_visible_page_offs);
    }
    tint_screen_rect(cx - half_w, cy - 4, cx + half_w, cy + box_h - 4, 15, TINT_GREY, TINT_GREY,
                     g_2050, g_cur_palette, g_x_visible_page_offs);
    old_color = font_set_color(palette_find_nearest(60, 60, 30, g_cur_palette), font, 0);
    font_print(cx, cy, text, font, (byte)((flags & 4) + FONT_CENTER), g_x_visible_page_offs);
    font_set_color(old_color, font, 0);
    if (!(flags & MP_NO_WAIT)) {
        /* sdlnet: pads answer too (A = Y in questions, B = Esc), also from inside a race */
        int pad_mode = plat_pad_keys(PAD_KEYS_MENU);

        plat_pad_confirm(strchr(text, '?') != NULL);
        key = (byte)kbd_wait_key(0);
        plat_pad_confirm(0);
        plat_pad_keys(pad_mode);
        if (bg != NULL) {
            x_put_pbm(cx - half_w, cy - 4, bg, g_x_visible_page_offs);
            free(bg);
        }
    }
    return key;
}

/* 30af:0000  Show/hide the small busy (disk activity) icon in the top-left corner. */
void show_busy_icon(char show)
{
    byte color;

    if (!show) {
        if (g_busy_shown)
            x_put_pbm(0, 0, g_busy_bg, g_x_visible_page_offs);
        g_busy_shown = 0;
        return;
    }
    if (!g_busy_shown) {
        g_busy_counter++;
        x_get_pbm(0, 0, 7, 8, g_busy_bg, g_x_visible_page_offs);
        x_rect_fill_clipped(0, 0, 8, 7, palette_find_nearest(20, 20, 20, g_cur_palette),
                            g_x_visible_page_offs);
        color = palette_find_nearest(45, 45, (signed char)((g_busy_counter & 0x1F) + 30),
                                     g_cur_palette);
        x_rect_fill_clipped(1, 0, 7, 4, color, g_x_visible_page_offs);
        x_rect_fill_clipped(2, 5, 6, 7, color, g_x_visible_page_offs);
    }
    g_busy_shown = 1;
}

/* Wait for a key with DOS function 07h (direct input, no echo): ASCII, or 0 then the scancode. */
static signed char dos_getch(void)
{
    return (signed char)getch();
}

/* 30bc:000a  Line editor at (x,y) with a blinking underline cursor. flags: TI_* (see ui.h).
   Enter accepts, Esc clears the buffer. Returns 1 if out of memory, else 0. */
i16 text_input_line(i16 x, i16 y, char *buf, signed char maxlen, FontHeader *font, uint flags)
{
    i16 cursor_x = x;
    i16 len = 0;
    signed char key = 0;
    char blink = 0;
    char redraw_only = 0;   /* first pass with preset text: draw without waiting */
    char have_key = 0;
    byte *cursor_bg;
    byte *field_bg;
    u32 last_tick = 0;
    u32 t;
    signed char old_kbd_mode;
    i16 h = (signed char)font->height;
    i16 i;

    cursor_bg = malloc((signed char)font->space_width + 10);
    field_bg = malloc((u16)((maxlen * h + 3) *
                      ((signed char)font->char_spacing + (signed char)font->space_width + 10) + 5));
    if (!(flags & TI_KEEP_TEXT)) {
        buf[0] = '\0';
    } else {
        while (buf[len] != '\0')
            len++;
        redraw_only = 1;
    }
    if (field_bg == NULL) {
        buf[0] = '\0';
        return 1;
    }
    old_kbd_mode = g_22a1;
    g_22a1 = 1;
    x_get_pbm(x, y, ((signed char)font->char_spacing + (signed char)font->space_width) * maxlen + 2,
              font->height, field_bg, g_x_visible_page_offs);

    /* key starts as 0: the original jumps to the loop condition first */
    do {
        x_get_pbm(cursor_x, y + h - 1, (signed char)font->space_width, 1, cursor_bg,
                  g_x_visible_page_offs);
        while (!have_key && !redraw_only) {
            if (!blink)
                x_rect_fill_clipped(cursor_x, y + h - 1, cursor_x + (signed char)font->space_width,
                                    y + h, (signed char)FONT_COLOR0(font), g_x_visible_page_offs);
            else
                x_put_pbm(cursor_x, y + h - 1, cursor_bg, g_x_visible_page_offs);
            t = BIOS_TICKS / 6;
            if (t != last_tick) {
                last_tick = t;
                blink = 1 - blink;
            }
            if (plat_bios_kbhit())
                have_key = 1;
        }
        x_put_pbm(cursor_x, y + h - 1, cursor_bg, g_x_visible_page_offs);
        blink = 0;
        if (have_key) {
            key = dos_getch();
            if (key == 0)
                dos_getch();        /* discard the extended scancode */
            have_key = 0;
        }
        redraw_only = 0;

        if (key == '\r')
            break;
        if (key == 27) {
            buf[0] = '\0';
            x_put_pbm(x, y, field_bg, g_x_visible_page_offs);
            break;
        }
        if (key == '\b' && len > 0) {
            len--;
            buf[len] = '\0';
            key = 0;
            x_put_pbm(x, y, field_bg, g_x_visible_page_offs);
        }
        if (flags & TI_FONT_CASE) {     /* switch case if the font lacks the glyph */
            if (key >= 'a' && key <= 'z' && font_find_glyph(key, font) < 0)
                key -= 0x20;
            if (key >= 'A' && key <= 'Z' && font_find_glyph(key, font) < 0)
                key += 0x20;
        }
        if ((flags & TI_UPPER) && key >= 'a' && key <= 'z')
            key -= 0x20;
        if ((flags & TI_LOWER) && key >= 'A' && key <= 'Z')
            key += 0x20;
        if ((flags & TI_NO_SPACE) && key == ' ')
            key = 0;
        if ((flags & TI_FONT_ONLY) && font_find_glyph(key, font) < 0)
            key = 0;
        if (maxlen > len && key != 0) {
            buf[len++] = key;
            buf[len] = '\0';
        }
        if (flags & TI_PASSWORD) {
            cursor_x = x;
            for (i = 0; buf[i] != '\0'; i++) {
                font_draw_char(cursor_x, y, '*', font, 0, g_x_visible_page_offs);
                cursor_x += font_text_width("*", font, 0) + 1;
            }
        } else {
            cursor_x = x + font_text_width(buf, font, 0);
            font_print(x, y, buf, font, 0, g_x_visible_page_offs);
        }
    } while (key != 27);

    free(field_bg);
    free(cursor_bg);
    g_22a1 = old_kbd_mode;
    g_last_scancode = 0x80;
    return 0;
}
