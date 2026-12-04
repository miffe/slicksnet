/*
 * help.c - in-game hypertext help viewer (original segment 2afd).
 *
 * The help file (HELP.TXT inside SLICKS.000) is plain text with HTML-like markup:
 *   lines starting with '!'   header lines, drawn at the top of every page (max 20)
 *   <#name>                   anchor (link target)
 *   <a name>text</a>          link (<ai ...> = link that can't be followed)
 *   <e...>/<end>              end of a topic, <!  end of the file
 *   form feed / <>            page break inside a topic
 *   <<                        literal '<'
 *   other tags (handled while drawing, see help_draw_line):
 *     <window x1 y1 x2 y2> <color n r g b> <center></center> <dist n> <distx n>
 *     <hr n> <next name> <prev name> <option link n> <option country code prefix>
 * After loading, '<' becomes HELP_TAG (0x0B), '<>' becomes HELP_PAGE_BREAK (0x0C).
 */
#include "slicks.h"
#include <ctype.h>

#define HELP_TAG            0x0B    /* decoded '<' */
#define HELP_PAGE_BREAK     0x0C    /* decoded '<>' / form feed */
#define HELP_EOF            0x1A    /* DOS end-of-file marker */

#define HELP_MAX_HEADER     20
#define HELP_LINE_MAX       200
#define HELP_LINK_NAME_MAX  20
#define HELP_HISTORY        100

/* help index entry types */
#define HIDX_ANCHOR         0       /* followed by uppercased name + NUL */
#define HIDX_TOPIC          1       /* followed by 24-bit LE file offset */
#define HIDX_PAGE           2       /* followed by 24-bit LE file offset */

/* indices into g_help_colors */
enum {
    HC_BACKGROUND,  /* window background */
    HC_TEXT,        /* normal text */
    HC_LINK,        /* link text and <hr> lines */
    HC_SELECTED,    /* background of the selected link */
    HC_ARROWS,      /* page up/down arrows */
    HC_UNUSED,
    HC_COUNT
};

/* extended scancodes returned by getch() after a 0 */
#define KEY_F1      0x3B
#define KEY_F10     0x44
#define KEY_UP      0x48
#define KEY_PGUP    0x49
#define KEY_RIGHT   0x4D
#define KEY_DOWN    0x50
#define KEY_PGDN    0x51

/* ---- globals ----------------------------------------------------------------- */

/* DS:22a1 keyboard ISR mode (read by the INT 9 handler in segment 2e14): <0 = leave
   keys to the BIOS (used while help/text input need getch()), 0 = game handling. */
signed char g_22a1;

static char g_help_filename[96];                /* 3102:0000 (own far segment in the original) */
static i16 g_help_win_x1 = 20;                  /* DS:208e help window, set by <window> */
static i16 g_help_win_y1 = 15;                  /* DS:2090 */
static i16 g_help_win_x2 = 300;                 /* DS:2092 */
static i16 g_help_win_y2 = 185;                 /* DS:2094 */
static FontHeader *g_help_font;                 /* DS:2096 */
static char g_help_topic_prefix[6];             /* DS:209a set by <option country>, tried before plain names */
static const char g_help_default_r[HC_COUNT] = { 10, 45, 60, 30, 40, 0 }; /* DS:20a0 */
static const char g_help_default_g[HC_COUNT] = { 10, 45, 60, 30, 50, 0 }; /* DS:20a5 */
static const char g_help_default_b[HC_COUNT] = { 30, 63, 20, 50, 40, 0 }; /* DS:20aa */

static char *g_help_page_text;                  /* DS:69ee loaded topic text (size max_topic_size+10) */
static uchar g_help_palette[768];               /* DS:69f2 copy of the VGA palette */
static uchar g_help_colors[HC_COUNT];           /* DS:6cf2 palette indices */
static signed char g_help_line_spacing;                /* DS:6cf8 <dist n> */
static char g_help_next_topic[30];              /* DS:6cf9 <next name> */
static char g_help_prev_topic[30];              /* DS:6d17 <prev name> */
static char g_help_link_target[40];             /* DS:6d35 name of the selected link */
static char g_help_link_followable;             /* DS:6d5d 0 for <ai> links (last link drawn) */
static i16 g_help_sel_link;                     /* DS:6d5e selected link on the page */
static char g_help_center;                      /* DS:6d60 <center> active */
static signed char g_help_default_link;                /* DS:6d61 <option link n>: link selected on a new page (1-based) */
static byte *g_help_index;                      /* DS:6d62 index byte stream, see HIDX_* */
static i16 g_help_index_entries;                /* DS:6d66 */
static i16 g_help_index_len;                    /* DS:6d68 */
static i16 g_help_index_cap;                    /* DS:6d6a */
static char *g_help_header_lines[HELP_MAX_HEADER]; /* DS:6d6c '!' header lines */
static signed char g_help_header_count;                /* DS:6dbc */
static i16 g_help_max_topic_size;               /* DS:6dbd */
static long g_help_body_offset;                 /* DS:6dbf file offset after the header lines */
static i16 g_help_subpage;                      /* DS:6dc3 last subpage / subpage counter */
static i16 g_help_link_count;                   /* DS:6dc5 links on the page / link counter */
static i16 g_help_line_link;                    /* DS:6dc7 link counter while drawing */
static long g_help_last_topic_offset;           /* DS:6dc9 */

#define HELP_FONT       g_help_font

/* ---- functions --------------------------------------------------------------- */

/* 2afd:0006  Remember the help file name and the font used by the viewer. */
void help_init(const char *helpfile, void *font)
{
    strcpy(g_help_filename, helpfile);
    g_help_font = (FontHeader *)font;
}

/* 2afd:002c  Copy a link/topic name up to '>' or a control/8-bit char (at most maxlen chars). */
void help_copy_link_name(char *dst, const char *src, i16 maxlen)
{
    for (;;) {
        *dst = *src;
        if ((signed char)*src < 0x0E || *src == '>' || maxlen < 1)
            break;
        dst++;
        src++;
        maxlen--;
    }
    *dst = '\0';
}

/* 2afd:0063  Decode markup in place: '<<' -> '<', '<>' -> page break, '<' -> tag marker,
   newlines removed. */
void help_decode_markup(char *text)
{
    char *out = text;
    i16 i = 0;
    i16 done = 0;

    while (!done) {
        if (text[i] == '<') {
            if (text[i + 1] == '<') {
                *out = '<';
                i++;
            }
            /* not an else: "<<>" also yields a page break */
            if (text[i + 1] == '>') {
                *out = HELP_PAGE_BREAK;
                i++;
            } else {
                *out = HELP_TAG;
            }
        } else if (text[i] == '\0') {
            done = 1;
        } else if (text[i] == '\n') {
            *out = '\0';
            out--;
        } else {
            *out = text[i];
        }
        out++;
        i++;
        if (i > g_help_max_topic_size)
            fatal_error("help: #7");
    }
}

/* 2afd:010f  Return the position after the end of a tag ('>' or control char). */
i16 help_skip_tag(const char *text, i16 pos)
{
    while (text[pos] != '>' && (uchar)text[pos] >= 0x0E)
        pos++;
    return pos + 1;
}

/* 2afd:0134  Parse a decimal number at pos (leading spaces skipped) into *out; returns the
   position after it. *out is left unchanged if there is no number. */
i16 help_parse_number(const char *text, i16 pos, i16 *out)
{
    i16 seen = 0;
    uchar c;

    for (;; pos++) {
        c = (uchar)text[pos];
        if (c >= '0' && c <= '9') {
            if (!seen)
                *out = parse_int((char *)text + pos);
            seen = 1;
        } else if (seen || c != ' ') {
            return pos;
        }
    }
}

/* 2afd:0186  Draw len chars of text at x,y (centred if <center>), highlighting the selected
   link. link_id is (link number + 2) for links, negative otherwise. Returns the new x. */
i16 help_draw_text_segment(char *text, i16 len, i16 x, i16 y, i16 link_id)
{
    char saved = text[len];
    i16 width;

    text[len] = '\0';
    if (g_help_center)
        x = ((uint)(g_help_win_x1 + g_help_win_x2) >> 1) - font_text_width(text, HELP_FONT, 0) / 2;
    if (link_id - 2 == g_help_sel_link) {
        x_rect_fill_clipped(x, y, x + font_text_width(text, HELP_FONT, 0),
                            y + g_help_font->height, g_help_colors[HC_SELECTED],
                            g_x_visible_page_offs);
    }
    width = font_print(x, y, text, HELP_FONT, 0, g_x_visible_page_offs);
    text[len] = saved;
    return x + width;
}

/* 2afd:024f  Clear and draw one help line, interpreting the markup tags (jump table at
   2afd:0680 in the original). Returns the y of the next line. */
i16 help_draw_line(char *line, i16 y)
{
    signed char link_sign;  /* +1 inside <a>..</a>, -1 otherwise */
    i16 start;          /* start of pending text, or -1 = empty line so far, -2 = text/tag seen,
                           -3 = only <hr> seen */
    i16 x;
    i16 len;
    i16 pos;
    char *tag;

    font_set_color(g_help_colors[HC_TEXT], HELP_FONT, 0);
    link_sign = -1;
    x_rect_fill_clipped(g_help_win_x1, y, g_help_win_x2,
                        y + g_help_font->height + g_help_line_spacing,
                        (char)g_help_colors[HC_BACKGROUND], g_x_visible_page_offs);
    start = -1;
    x = g_help_win_x1 + 4;
    len = strlen(line);
    if (len == 0)
        start = -2;

    for (pos = 0; pos < len; pos++) {
        if (line[pos] != HELP_TAG) {
            if (line[pos] != '\r' && line[pos] != '\0' &&
                !(g_help_center && line[pos] == ' ') && start < 0)
                start = pos;
            continue;
        }

        /* flush the text before the tag */
        if (start >= 0) {
            x = help_draw_text_segment(line + start, pos - start, x, y,
                                       link_sign * (g_help_line_link + 1));
            start = -2;
        }
        pos++;
        tag = line + pos;

        switch (*tag) {
        case '/':                                       /* </center>, </a> */
            if (tag[1] == 'c')
                g_help_center = 0;
            if (tag[1] == 'a') {
                font_set_color(g_help_colors[HC_TEXT], HELP_FONT, 0);
                link_sign = -1;
            }
            break;

        case 'a':                                       /* <a name>, <ai name> */
        case 'i':
            g_help_link_followable = tag[1] - 'i';
            if (g_help_sel_link == g_help_line_link && g_help_link_followable)
                help_copy_link_name(g_help_link_target, tag + 2, HELP_LINK_NAME_MAX);
            g_help_line_link++;
            font_set_color(g_help_colors[HC_LINK], HELP_FONT, 0);
            link_sign = 1;
            g_help_link_count++;
            break;

        case 'c':
            if (tag[1] == 'o') {                        /* <color n r g b> */
                i16 index = 0, r = 0, g = 0, b = 0;
                pos = help_parse_number(line, pos + 5, &index);
                pos = help_parse_number(line, pos, &r);
                pos = help_parse_number(line, pos, &g);
                pos = help_parse_number(line, pos, &b);
                if ((uint)index < 4)
                    g_help_colors[index] = palette_find_nearest((char)r, (char)g, (char)b,
                                                                g_help_palette);
            } else if (tag[1] == 'e') {                 /* <center> */
                g_help_center = 1;
            }
            break;

        case 'd':
            if (tag[4] == 'x')                          /* <distx n>: only the low byte is set */
                g_font_extra_spacing = (g_font_extra_spacing & 0xFF00) |
                                       (uchar)parse_int(tag + 6);
            else                                        /* <dist n> */
                g_help_line_spacing = (signed char)parse_int(tag + 5);
            break;

        case 'h': {                                     /* <hr n> */
            i16 height = parse_int(tag + 3);
            if (height <= 0 || height > 10)
                height = 2;
            x_rect_fill_clipped(x + 2, y, g_help_win_x2 - 4, y + height,
                                (char)g_help_colors[HC_LINK], g_x_visible_page_offs);
            if (start == -1)
                start = -3;
            break;
        }

        case 'n':                                       /* <next name> */
            help_copy_link_name(g_help_next_topic, tag + 5, HELP_LINK_NAME_MAX);
            break;

        case 'p':                                       /* <prev name> */
            help_copy_link_name(g_help_prev_topic, tag + 5, HELP_LINK_NAME_MAX);
            break;

        case 'o':                                       /* <option ...> */
            if (tag[7] == 'l')                          /* <option link n> */
                g_help_default_link = (signed char)parse_int(tag + 12);
            if (tag[7] == 'c' &&                        /* <option country code prefix> */
                parse_int(tag + 15) == (i16)g_22be)
                help_copy_link_name(g_help_topic_prefix, tag + 19, 5);
            break;

        case 'w':                                       /* <window x1 y1 x2 y2> */
            pos = help_parse_number(line, pos + 6, &g_help_win_x1);
            pos = help_parse_number(line, pos, &g_help_win_y1);
            pos = help_parse_number(line, pos, &g_help_win_x2);
            pos = help_parse_number(line, pos, &g_help_win_y2);
            break;
        }
        /* skip the rest of the tag; the loop increment steps past the '>' */
        pos = help_skip_tag(line, pos) - 1;
    }

    if (start >= 0)
        help_draw_text_segment(line + start, pos - start, x, y, -1);
    if (start != -1) {
        if (start == -3)
            y += 3;
        else
            y += g_help_font->height + g_help_line_spacing;
    }
    return y;
}

/* 2afd:06a8  Read the topic at the given file offset into g_help_page_text (until <e, <E,
   <! or EOF) and decode its markup. */
void help_load_page(const char *filename, long offset)
{
    FILE *fp;
    i16 len;
    int c;      /* fgetc result */
    i16 done;

    fp = res_fopen((char *)filename);
    if (fp == NULL)
        fatal_error("Help: load #2");
    if (fseek(fp, offset, SEEK_SET) != 0)
        fatal_error("Help #8");

    len = 0;
    done = 0;
    while (!done) {
        c = fgetc(fp);
        if ((len > 0 && g_help_page_text[len - 1] == '<' && (c == 'e' || c == 'E' || c == '!')) ||
            c < 0 || c == HELP_EOF) {
            done = 1;
            c = 0;
            if (len > 0 && g_help_page_text[len - 1] == '<')
                len--;
        }
        g_help_page_text[len] = (char)c;
        len++;
        if (len > g_help_max_topic_size)
            fatal_error("Help: #6");
    }
    g_help_page_text[len] = '\0';
    fclose(fp);
    help_decode_markup(g_help_page_text);
}

/* 2afd:079d  Draw the help window: header lines, then the given subpage of the loaded topic.
   Sets g_help_subpage to subpage+1 if the text continues. */
void help_render_page(i16 subpage)
{
    char line[400];
    i16 y;
    i16 i;
    i16 pos;
    i16 len;
    i16 page;
    char done;

    g_help_next_topic[0] = '\0';
    g_help_prev_topic[0] = '\0';
    g_help_center = 0;
    g_help_link_count = 0;
    g_help_line_link = 0;

    y = g_help_win_y1 + 4;
    x_rect_fill_clipped(g_help_win_x1, g_help_win_y1, g_help_win_x2, y,
                        (char)g_help_colors[HC_BACKGROUND], g_x_visible_page_offs);
    for (i = 0; i < g_help_header_count; i++) {
        strcpy(line, g_help_header_lines[i]);
        y = help_draw_line(line, y);
    }

    /* find the start of the subpage */
    len = strlen(g_help_page_text);
    page = 0;
    for (pos = 0; pos < len && page != subpage; pos++) {
        if (g_help_page_text[pos] == HELP_PAGE_BREAK)
            page++;
    }

    done = 0;
    while (!done) {
        /* copy one line (ends at '\r' or after a page break) */
        for (i = 0; i < HELP_LINE_MAX; i++) {
            line[i] = g_help_page_text[pos++];
            if (line[i] == '\r' || (i > 0 && line[i - 1] == HELP_PAGE_BREAK)) {
                line[i] = '\0';
                break;
            }
        }
        line[HELP_LINE_MAX] = '\0';     /* the original left a 200-char line unterminated */

        y = help_draw_line(line, y);
        if ((uint)y > (uint)(g_help_win_y2 - 4) || pos >= len || line[0] == HELP_PAGE_BREAK) {
            done = 1;
            if (pos < len)
                g_help_subpage = subpage + 1;
        }
    }
    x_rect_fill_clipped(g_help_win_x1, y, g_help_win_x2, g_help_win_y2 + 4,
                        (char)g_help_colors[HC_BACKGROUND], g_x_visible_page_offs);
}

/* 2afd:0901  Append a byte to the help index. */
void help_index_putc(uchar b)
{
    g_help_index[g_help_index_len] = b;
    g_help_index_len++;
}

/* 2afd:0918  Add an index entry: an anchor name read from fp (uppercased), or a topic
   start/page break with the current file position. Tracks the largest topic size. */
void help_index_add_entry(char type, FILE *fp)
{
    long pos;
    long size;
    int c;      /* fgetc result */
    char n;

    if (g_help_index_len + 50 > g_help_index_cap) {
        g_help_index_cap += 200;
        g_help_index = realloc(g_help_index, g_help_index_cap);
        if (g_help_index == NULL)
            fatal_error("Help: OoM #1");
    }
    g_help_index_entries++;
    help_index_putc(type);

    if (type == HIDX_ANCHOR) {
        n = 0;
        do {
            c = toupper(fgetc(fp));
            if (c < 'A')
                break;
            help_index_putc((uchar)c);
            n++;
        } while (n < 20);
        help_index_putc(0);
    } else if (type == HIDX_TOPIC || type == HIDX_PAGE) {
        pos = ftell(fp);
        help_index_putc((uchar)pos);
        help_index_putc((uchar)(pos / 0x100));
        help_index_putc((uchar)(pos / 0x10000L));
        if (type == HIDX_TOPIC) {
            if (g_help_last_topic_offset >= 0) {
                size = pos - g_help_last_topic_offset + 200;
                if (size > g_help_max_topic_size)
                    g_help_max_topic_size = (i16)size;
            }
            g_help_last_topic_offset = pos;
        }
    }
}

/* 2afd:0a52  Read the '!' header lines and index the topics, anchors and page breaks of the
   help file. */
void help_build_index(const char *filename)
{
    FILE *fp;
    char line[HELP_LINE_MAX];
    i16 count;
    int c;      /* fgetc result */
    signed char type;
    char done;

    fp = res_fopen((char *)filename);
    if (fp == NULL)
        fatal_error("Help [load #1]");
    g_help_last_topic_offset = -1L;
    g_help_index = malloc(10);

    count = 0;
    do {
        g_help_body_offset = ftell(fp);
        fgets(line, HELP_LINE_MAX, fp);
        if (line[0] != '!')
            break;
        help_decode_markup(line);
        g_help_header_lines[count] = malloc(strlen(line) + 2);
        strcpy(g_help_header_lines[count], line + 1);
        count++;
    } while (count < HELP_MAX_HEADER);
    g_help_header_count = (signed char)count;

    help_index_add_entry(HIDX_TOPIC, fp);
    done = 0;
    while (!done) {
        c = fgetc(fp);
        if (c < 0 || c == HELP_EOF)
            done = 1;
        if (c == '<') {
            c = fgetc(fp);
            if (c == '!') {
                done = 1;
            } else {
                type = -1;
                if (c == '#') {
                    type = HIDX_ANCHOR;
                } else if (c == 'e' || c == 'E') {
                    while (fgetc(fp) > '\r')    /* skip the rest of the <end> line */
                        ;
                    type = HIDX_TOPIC;
                } else if (c == '>') {
                    type = HIDX_PAGE;
                }
                if (type >= 0)
                    help_index_add_entry(type, fp);
            }
        }
        if (c == HELP_PAGE_BREAK)
            help_index_add_entry(HIDX_PAGE, fp);
    }
    help_index_add_entry(HIDX_TOPIC, fp);
    fclose(fp);
}

/* 2afd:0c0c  Look up an anchor name (first with the country prefix, then without). On a
   match stores the topic offset, subpage and link index; returns 0 if found, 1 if not. */
i16 help_find_topic(const char *name, long *offset, i16 *subpage, i16 *link)
{
    char full_name[40];
    char *key;
    char pass;
    char found;
    char match;
    signed char k;
    i16 i;
    long entry_offset;
    long topic_offset = 0;

    found = 0;
    strcpy(full_name, g_help_topic_prefix);
    strcat(full_name, name);
    key = full_name;

    for (pass = 2; pass > 0; pass--) {
        for (i = 0; i < g_help_index_len; i++) {
            if (g_help_index[i] == HIDX_ANCHOR) {
                i++;
                k = 0;
                match = strlen(key) == strlen((char *)g_help_index + i);
                while (g_help_index[i] != 0) {
                    if (toupper(key[k++]) != g_help_index[i++])
                        match = 0;
                }
                if (match) {
                    found = 1;
                    *subpage = g_help_subpage;
                    *link = g_help_link_count;
                    *offset = topic_offset;
                }
                g_help_link_count++;
            } else {
                entry_offset = (long)g_help_index[i + 1] + ((long)g_help_index[i + 2] << 8) +
                               ((long)g_help_index[i + 3] << 16);
                if (g_help_index[i] == HIDX_TOPIC) {
                    if (found)
                        return 0;
                    topic_offset = entry_offset;
                    g_help_subpage = 0;
                } else {
                    g_help_subpage++;
                }
                g_help_link_count = 0;
                i += 3;
            }
        }
        key += strlen(g_help_topic_prefix);
    }
    return 1;
}

/* 2afd:0da5  The help viewer: shows the given topic and handles the keys (Esc/F10 exit,
   F1 contents, PgUp/PgDn, arrows/Tab select link, Enter/Space follow, Backspace/B back).
   The screen is saved to XMS and restored. Returns 2 if out of memory, else 0. */
i16 help_show(const char *topic)
{
    long *hist_offset;
    signed char *hist_subpage;
    signed char *hist_link;
    long cur_offset;
    long loaded_offset;
    i16 cur_subpage;
    i16 shown_subpage = 0;
    i16 shown_link = 0;
    signed char redraw; /* 0 = wait for a key, 1 = redraw, -1 = new topic loaded */
    char quit;
    char key;
    char ext_key;
    signed char old_kbd_mode;
    byte old_color;
    i16 screen_slot;
    i16 i;
    char r[HC_COUNT], g[HC_COUNT], b[HC_COUNT];

    g_help_line_spacing = 2;
    g_help_index_entries = 0;
    g_help_index_len = 0;
    g_help_index_cap = 0;
    g_help_default_link = 1;
    g_help_max_topic_size = 1000;
    if (g_help_font == NULL)
        fatal_error("Help [no font]");

    for (i = 0; i < 256; i++)
        vga_get_palette_entry((uchar)i, &g_help_palette[i * 3], &g_help_palette[i * 3 + 1],
                              &g_help_palette[i * 3 + 2]);
    /* the original copied only 5 bytes of each table; the 6th colour came from
       uninitialised stack (it is never used) */
    memcpy(r, g_help_default_r, sizeof(r));
    memcpy(g, g_help_default_g, sizeof(g));
    memcpy(b, g_help_default_b, sizeof(b));
    for (i = 0; i < HC_COUNT; i++)
        g_help_colors[i] = palette_find_nearest(r[i], g[i], b[i], g_help_palette);

    help_build_index(g_help_filename);
    g_help_page_text = malloc((u16)(g_help_max_topic_size + 10));
    if (g_help_page_text == NULL) {
        free(g_help_index);
        return 2;
    }
    g_help_sel_link = 0;
    hist_subpage = malloc(HELP_HISTORY + 2);
    hist_link = malloc(HELP_HISTORY + 2);
    hist_offset = malloc((HELP_HISTORY + 1) * sizeof(long));
    if (hist_offset == NULL || hist_subpage == NULL || hist_link == NULL)
        fatal_error("Help: OoM [links]");

    old_kbd_mode = g_22a1;
    g_22a1 = -1;
    while (kbhit())
        getch();
    memset(hist_link, 0xFF, HELP_HISTORY + 1);
    loaded_offset = -1L;
    redraw = 1;

    screen_slot = xms_save_screen_rect(0, 0, 320, 200);
    if (screen_slot == 0)
        fatal_error("help: Out of XMS memory");
    old_color = font_set_color(1, HELP_FONT, 0);

    g_help_page_text[0] = '\0';
    help_render_page(0);
    help_copy_link_name(g_help_link_target, topic, HELP_LINK_NAME_MAX);
    if (help_find_topic(g_help_link_target, &cur_offset, &cur_subpage, &g_help_sel_link) != 0) {
        cur_offset = g_help_body_offset;
        cur_subpage = 0;
    }
    g_help_sel_link = 0;
    g_help_link_target[0] = '\0';

    quit = 0;
    while (!quit) {
        if (loaded_offset != cur_offset) {
            loaded_offset = cur_offset;
            help_load_page(g_help_filename, cur_offset);
            redraw = -1;
        }
        if (shown_subpage != cur_subpage || shown_link != g_help_sel_link || redraw) {
            if (shown_subpage != cur_subpage || redraw < 0)
                g_help_sel_link = g_help_default_link - 1;
            help_render_page(cur_subpage);
            redraw = 0;
            if (g_help_sel_link >= g_help_link_count) {
                g_help_sel_link = 0;
                redraw = 1;
            }
            shown_link = g_help_sel_link;
            shown_subpage = cur_subpage;
        }

        /* more-text arrows */
        font_set_color(g_help_colors[HC_ARROWS], HELP_FONT, 0);
        if (g_help_prev_topic[0] || cur_subpage != 0)
            font_draw_char(g_help_win_x2 - g_help_font->space_width, g_help_win_y1 + 1, 0x18,
                           HELP_FONT, 0, g_x_visible_page_offs);
        if (g_help_next_topic[0] || cur_subpage < g_help_subpage)
            font_draw_char(g_help_win_x2 - g_help_font->space_width,
                           g_help_win_y2 - g_help_font->height - 1, 0x19,
                           HELP_FONT, 0, g_x_visible_page_offs);

        ext_key = 0;
        key = 0;
        if (redraw == 0) {
            key = (char)getch();
            if (key == 0)
                ext_key = (char)getch();
        }

        if (ext_key == KEY_F10 || key == 27)
            quit = (char)0xE5;
        if (ext_key == KEY_F1) {                        /* contents */
            cur_offset = g_help_body_offset;
            cur_subpage = 0;
            g_help_sel_link = 0;
        }
        if (ext_key == KEY_PGUP) {
            if (cur_subpage > 0) {
                g_help_sel_link = 0;
                cur_subpage--;
            } else if (g_help_prev_topic[0]) {
                help_find_topic(g_help_prev_topic, &cur_offset, &cur_subpage, &g_help_sel_link);
            }
        }
        if (ext_key == KEY_PGDN) {
            if (cur_subpage < g_help_subpage) {
                g_help_sel_link = 0;
                cur_subpage++;
            } else if (g_help_next_topic[0]) {
                help_find_topic(g_help_next_topic, &cur_offset, &cur_subpage, &g_help_sel_link);
            }
        }
        /* previous link; the original compares the plain key with 'K' (not ext Left) */
        if ((ext_key == KEY_UP || key == 'K') && g_help_link_count > 1) {
            g_help_sel_link--;
            if (g_help_sel_link < 0)
                g_help_sel_link = g_help_link_count - 1;
        }
        if ((ext_key == KEY_DOWN || ext_key == KEY_RIGHT || key == '\t') && g_help_link_count > 1) {
            g_help_sel_link++;
            if (g_help_sel_link >= g_help_link_count)
                g_help_sel_link = 0;
        }
        if (key == '\b' || key == 'b') {                /* back in history */
            if (hist_link[0] < 0) {
                if (key == 27)                          /* never true (kept from the original) */
                    quit = (char)0xE5;
            } else {
                cur_offset = hist_offset[0];
                cur_subpage = hist_subpage[0];
                g_help_sel_link = hist_link[0];
                for (i = 0; i < HELP_HISTORY; i++) {
                    hist_offset[i] = hist_offset[i + 1];
                    hist_subpage[i] = hist_subpage[i + 1];
                    hist_link[i] = hist_link[i + 1];
                }
                hist_link[HELP_HISTORY] = -1;
            }
        }
        if ((key == '\r' || key == ' ') && g_help_link_count > 0) {   /* follow link */
            redraw = 1;
            if (g_help_link_target[0] == '$') {
                /* "$s"/"$p" special links: tested but do nothing in this version */
            } else if (g_help_link_followable) {
                for (i = HELP_HISTORY; i > 0; i--) {
                    hist_offset[i] = hist_offset[i - 1];
                    hist_subpage[i] = hist_subpage[i - 1];
                    hist_link[i] = hist_link[i - 1];
                }
                hist_offset[0] = cur_offset;
                hist_subpage[0] = (signed char)cur_subpage;
                hist_link[0] = (signed char)g_help_sel_link;
                help_find_topic(g_help_link_target, &cur_offset, &cur_subpage, &g_help_sel_link);
            }
        }
    }

    free(g_help_page_text);
    free(hist_offset);
    free(hist_subpage);
    free(hist_link);
    free(g_help_index);
    for (i = 0; i < g_help_header_count; i++)
        free(g_help_header_lines[i]);
    xms_put_image(screen_slot, 0, 0, 0, 0, 0, 0, g_x_visible_page_offs);
    xms_free(screen_slot);
    g_22a1 = old_kbd_mode;
    font_set_color(old_color, HELP_FONT, 0);
    g_last_scancode = 0x80;
    return 0;
}
