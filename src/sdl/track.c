/*
 * track.c - .SS track loading, collision/surface map, track previews, line-of-sight
 * (segment 1413).
 *
 * The collision map has two layers per pixel (layer 1 = bridge/upper level):
 *   g_track_height_map[y*320+x]   = layer0 * 8 + (layer1 & 7)
 *   g_track_surface_hi_map[y*80+x/4] bits 2*(x&3)..+1 = (layer1 >> 3) & 3
 * Layer values are surface codes 0..31 (2 = wall, 0x16..0x1a = gates, ...).
 */
#include "slicks.h"

/* ---- globals owned by this module ----------------------------------------------------- */
PlayerState g_player_state[4];          /* DS:2896 */
i16 g_2b18[100];                        /* DS:2b18 per special block, cleared on load */
i16 g_2be0[100];                        /* DS:2be0 per special block, cleared on load */
uchar g_2d0c[100];                      /* DS:2d0c per special block: 1 = active */
uchar g_2ea3;                           /* DS:2ea3 number of damage/fuel objects (max 10) */
uchar g_2ea4[30];                       /* DS:2ea4 line-of-sight pairs: waypoint index */
uchar g_2ec2[30];                       /* DS:2ec2 line-of-sight pairs: damage object index */
i16 g_2ee0[10];                         /* DS:2ee0 damage/fuel object x (y in g_2ef4, ai.c) */
byte *g_track_height_map;               /* DS:4504 */
byte *g_track_surface_hi_map;           /* DS:4508 */
char g_track_author[65];                /* DS:47a5 */
char g_track_registered[65];            /* DS:47e6 */
byte g_player_layer[4];                 /* DS:4d6b */
i16 g_dat_object_xms_base;              /* DS:4d8f */
i16 g_dat_object_count;                 /* DS:4d93 */
i16 g_4e09;                             /* DS:4e09 number of AI waypoint rectangles */
i16 g_4e0b[300];                        /* DS:4e0b waypoint x1 */
i16 g_5063[300];                        /* DS:5063 waypoint y1 */
i16 g_52bb[300];                        /* DS:52bb waypoint x2 */
i16 g_5513[300];                        /* DS:5513 waypoint y2 */
i16 g_576b[300];                        /* DS:576b waypoint word 5 */
i16 g_59c3[300];                        /* DS:59c3 waypoint byte 6 */
i16 g_5d49[100];                        /* DS:5d49 checkpoint x1 (count g_5d47, race.c) */
i16 g_5e11[100];                        /* DS:5e11 checkpoint x2 */
i16 g_5ed9[100];                        /* DS:5ed9 checkpoint y1 */
i16 g_5fa1[100];                        /* DS:5fa1 checkpoint y2 */

/* direction vectors for 16 headings, *100 (DS:0662 / DS:0672; also used by ai/race code) */
static const signed char s_dir_x[16] = {
    100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38, 0, 38, 71, 92 };
static const signed char s_dir_y[16] = {
    0, 38, 71, 92, 100, 92, 71, 38, 0, -38, -71, -92, -100, -92, -71, -38 };

/* edge smoothing rules (DS:068b): {colour, colour if only right neighbours match,
   colour if only left neighbours match, other colours of the same group...} */
static const byte s_edge_colors[5][6] = {
    { 0x16, 0xc2, 0xc3, 0x18, 0xbb, 0xba },
    { 0xdb, 0xdd, 0xdc, 0x1a, 0xdf, 0xb8 },
    { 0x1a, 0xdf, 0xb8, 0xdb, 0xdd, 0xdc },
    { 0x1d, 0xc0, 0xc1, 0x1a, 0xdf, 0xb8 },
    { 0x18, 0xbb, 0xba, 0x16, 0xc2, 0xc3 }
};

/* object mask colour -> stamping rule (DS:06a9) and value (DS:06cf) */
static const signed char s_mask_rule[38] = {
    0, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 2, 1, 8, 5,
    8, 1, 1, 1, 1, 1, 1, 0, 0, 0, 2, 9, 8, 7, 6, 0, 1, 2 };
static const byte s_mask_value[38] = {
    0x00, 0x1f, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
    0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x1f, 0x13, 0x01, 0x15, 0x16, 0x17, 0x18, 0x19,
    0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x00, 0x02, 0x01, 0x01, 0x23, 0x12, 0x1b };

#define MAP_W               320
#define MAP_H               200
#define TRACK_VERSION       0x7d
#define TRACK_FORMAT        2
#define OBJ_DAMAGE          0x44        /* repair / fuel objects */
#define OBJ_FUEL            0x45
#define MAX_DAMAGE_OBJECTS  10
#define MAX_LOS_PAIRS       30
#define MAX_SPECIAL_BLOCKS  100
#define SURF_WALL           2
#define SURF_GATE_FIRST     0x16
#define SURF_GATE_LAST      0x1a

/* arrays owned by other modules */
#define SPECIAL_X           g_2988              /* race.c DS:2988 */
#define SPECIAL_Y           g_2a50              /* race.c DS:2a50 */
#define SPECIAL_TYPE        g_2ca8              /* race.c DS:2ca8 */
#define DAMAGE_OBJ_Y        g_2ef4              /* ai.c DS:2ef4 */
#define AI_POINT_X          g_ai_spot_x         /* ai.c DS:606b, 1-based */
#define AI_POINT_Y          g_ai_spot_y         /* ai.c DS:6133, 1-based */

/* 1413:077f - draw a SLICKS.DAT track object scaled down 1:5 (track preview) */
void draw_track_object_preview(i16 x, i16 y, uint obj, signed char variant)
{
    byte *img;

    if (obj >= (uint)g_dat_object_count)
        return;
    img = malloc(30000);
    if (img == NULL)
        return;
    xms_get_image(img, g_dat_object_xms_base + obj + variant * g_dat_object_count);
    draw_sprite_rotated_scaled(x, y, img, 0, 5, g_x_visible_page_offs);
    free(img);
}

/* 1413:07ed - (re)number the grid slots of present players and shuffle them randomly */
void shuffle_start_positions(char reassign)
{
    signed char slot, i, j;
    signed char tmp;

    if (reassign) {
        slot = 0;
        for (i = 0; i < 4; i++) {
            if (g_player_type[i] == 0)
                g_player_state[i].grid_slot = -1;
            else
                g_player_state[i].grid_slot = slot++;
        }
    }
    for (i = 0; i < 4; i++) {
        if (g_player_state[i].grid_slot >= 0) {
            j = (signed char)rnd(4);
            if (g_player_state[j].grid_slot >= 0) {
                tmp = g_player_state[i].grid_slot;
                g_player_state[i].grid_slot = g_player_state[j].grid_slot;
                g_player_state[j].grid_slot = tmp;
            }
        }
    }
}

/* 1413:08a2 - draw a 1:5 preview of a track's objects at x,y (interruptible by a key press);
   returns true for old-format tracks ("OLD TRACK!") */
byte draw_track_preview(char *name, i16 x, i16 y)
{
    char path[81];
    i16 key0;
    FILE *fp;
    i16 count, i;
    i16 ox, oy, obj;
    signed char variant;

    strcpy(path, g_track_dir);
    strcat(path, name);
    strcat(path, ".SS");
    key0 = g_last_scancode;
    fp = fopen(path, "rb");
    if (fp != NULL) {
        fseek(fp, 5, SEEK_CUR);
        if (fgetc(fp) != TRACK_FORMAT) {
            font_print(x + 5, y + 10, "OLD TRACK!", g_font_main, 0, g_x_visible_page_offs);
            fclose(fp);
            return 1;
        }
        fseek(fp, (i32)fread_word_be(fp), SEEK_SET);   /* offset of the object list */
        x_rect_fill_clipped(x, y, x + 65, y + 40, 0x15, g_x_visible_page_offs);
        count = fread_word_be(fp);
        for (i = 0; i < count; i++) {
            ox = fread_word_be(fp);
            oy = fgetc(fp);
            obj = fgetc(fp);
            variant = (signed char)fgetc(fp);
            draw_track_object_preview(ox / 5 + x, oy / 5 + y, obj, variant);
            plat_poll();                /* port: let the keyboard "IRQ" run */
            if (g_last_scancode != key0 && g_last_scancode < 0x80)
                i = count;              /* key pressed: stop drawing */
        }
    }
    if (fp != NULL)
        fclose(fp);                     /* original also called fclose(NULL) */
    return 0;
}

/* 1413:0af0 - checkerboard-dither a rectangle with a colour (pattern continues across rows) */
void draw_dither_rect(i16 x1, i16 y1, i16 x2, i16 y2, char color)
{
    uint x;
    char on = 0;

    for (; y1 < y2; y1++) {
        for (x = x1; (i16)x < x2; x++) {
            on = 1 - on;
            if (on == 1)
                x_put_pix(x, y1, color, g_x_visible_page_offs);
        }
    }
}

/* 1413:126e - anti-alias track edges on the hidden page using the colour rules table */
void smooth_track_edges(void)
{
    int x, y, g, k;
    int left, right;

    for (y = 0; y < 190; y++) {
        for (x = 0; x < MAP_W; x++) {
            for (g = 0; g < 5; g++) {
                if (x_get_pix(x, y, g_x_hidden_page_offs) != s_edge_colors[g][0])
                    continue;
                right = 0;
                left = 0;
                for (k = 0; k < 6; k++) {
                    if (x_get_pix(x - 1, y - 1, g_x_hidden_page_offs) == s_edge_colors[g][k]) left++;
                    if (x_get_pix(x - 1, y, g_x_hidden_page_offs) == s_edge_colors[g][k]) left++;
                    if (x_get_pix(x + 1, y + 1, g_x_hidden_page_offs) == s_edge_colors[g][k]) right++;
                    if (x_get_pix(x + 1, y, g_x_hidden_page_offs) == s_edge_colors[g][k]) right++;
                }
                if (y == 0 || x == 0)
                    left = 0;
                if (y == 190 || x == MAP_W - 1)
                    right = 0;
                if (left < 2 && right == 2)
                    x_put_pix(x, y, s_edge_colors[g][1], g_x_hidden_page_offs);
                if (right < 2 && left == 2)
                    x_put_pix(x, y, s_edge_colors[g][2], g_x_hidden_page_offs);
            }
        }
    }
}

/* 1413:1418 - surface code at x,y on layer 0 or (layer != 0) layer 1 */
byte track_map_get(i16 x, i16 y, char layer)
{
    /* x + y * 320 is at most 63999 for on-map points, so the 16-bit index of the original and
       this 32-bit one agree there (see notes for off-map coordinates) */
    if (layer == 0)
        return (byte)(g_track_height_map[x + y * MAP_W] >> 3);
    return (byte)((g_track_height_map[x + y * MAP_W] & 7)
                  + ((g_track_surface_hi_map[x / 4 + y * 80] >> ((x & 3) << 1)) & 3) * 8);
}

/* 1413:1496 - list (waypoint, damage object) pairs with a free line between them (max 30) */
void precompute_line_of_sight(void)
{
    int w, d;
    i16 hit_x, hit_y;

    g_2ea2 = 0;
    for (w = 0; w < g_4e09; w++) {
        for (d = 0; d < (signed char)g_2ea3; d++) {
            if ((signed char)g_2ea2 < MAX_LOS_PAIRS
                && trace_line_collision(g_4e0b[w], g_5063[w], g_2ee0[d], DAMAGE_OBJ_Y[d],
                                        &hit_x, &hit_y, 1, 0, -1, 0) == 0) {
                g_2ea4[(signed char)g_2ea2] = (uchar)w;
                g_2ec2[(signed char)g_2ea2] = (uchar)d;
                g_2ea2++;
            }
        }
    }
}

/* 1413:153a - store both layers' surface codes at x,y */
void track_map_set(i16 x, i16 y, byte layer1, char layer0)
{
    int shift = (x & 3) << 1;
    byte *hi = &g_track_surface_hi_map[x / 4 + y * 80];

    g_track_height_map[x + y * MAP_W] = (byte)(layer0 * 8 + (layer1 & 7));
    *hi = (byte)((*hi & ~(3 << shift)) + (((layer1 >> 3) & 3) << shift));
}

/* 1413:15b5 - stamp a SLICKS.DAT object mask into the collision map; each mask colour selects
   a rule (s_mask_rule) and value (s_mask_value) */
void track_stamp_object_mask(i16 x, i16 y, i16 obj, i16 variant, i16 flags)
{
    byte *mask;
    i16 rows, mx, my;
    byte color;
    signed char rule;
    byte value;
    byte layer0, layer1;
    i16 px, py;

    if (obj >= g_dat_mask_count)
        return;
    mask = malloc(10000);
    if (mask != NULL) {
        xms_get_image(mask, g_dat_mask_xms_base + obj + (signed char)variant * g_dat_mask_count);
        rows = mask[1];
        if (185 - y < rows) {
            rows = 185 - y;
            if (rows < 0)
                rows = 0;
        }
        for (my = 0; my < rows; my++) {
            for (mx = 0; mx < mask[0] * 4; mx++) {
                color = sprite_get_pixel(mx, my, mask);
                if (color == 0)
                    continue;
                rule = s_mask_rule[(signed char)color];
                value = s_mask_value[(signed char)color];
                px = x + mx;
                py = y + my;
                layer0 = track_map_get(px, py, 0);
                if (rule >= 5 && rule <= 8)
                    layer0 = 0;
                if (layer0 != 0) {
                    /* something on the ground already: the object becomes the upper layer */
                    layer1 = track_map_get(px, py, 1);
                    if ((rule == 8 || rule == 6) && (layer1 == 1 || layer1 == 0x13))
                        layer1 = 0;
                    if (rule == 9)
                        layer1 = 0;
                    if (rule == 1 && (layer0 == 0x11 || layer0 == 2))
                        continue;
                    track_map_set(px, py, layer1, value);
                    continue;
                }
                switch (rule) {
                case 1: case 5: case 9:
                    if (value == 0x1f)
                        value = 0;
                    layer1 = track_map_get(px, py, 1);
                    if (rule == 1 && (layer1 == 0x11 || layer1 == 2))
                        break;
                    track_map_set(px, py, value, 0);
                    break;
                case 2:
                    track_map_set(px, py, value, 0);
                    break;
                case 3:
                    track_map_set(px, py, value, value);
                    break;
                case 4: case 8:
                    layer1 = track_map_get(px, py, 1);
                    if (layer1 == 1 || layer1 == 0x13 || (rule == 8 && (char)flags == 0))
                        layer1 = 0;
                    track_map_set(px, py, layer1, value);
                    break;
                case 6:
                    track_map_set(px, py, 2, 2);
                    break;
                case 7:
                    track_map_set(px, py, 2, 1);
                    break;
                default:
                    break;
                }
            }
        }
    }
    free(mask);
}

/* 1413:17d9 - load a .SS track: draws it to the hidden page, builds the collision map, reads
   checkpoints, AI waypoints, start grid. Returns 0 ok, 1 old/unsupported format, 2 track too
   new for the shareware version. */
i16 load_track(char *name)
{
    char label[72];
    char path[80];
    FILE *fp;
    i16 i, n;
    i16 sum_a1, sum_a2, sum_r1, sum_r2;
    i16 flags;
    i16 obj_count;
    i32 obj_pos;
    i16 ox, oy, obj, variant;
    signed char special;
    i16 start_x, start_y, start_dir;
    byte start_layer;
    i16 dir_front, dir_back;
    i16 sign;
    signed char dir;
    signed char version;

    sum_a1 = 0;
    sum_a2 = 0;
    sum_r1 = 0;
    sum_r2 = 0;
    tint_screen_rect(118, 95, 218, 115, 20, 20, 20, 50, g_cur_palette, g_x_visible_page_offs);
    tint_screen_rect(110, 90, 210, 110, 35, 35, 60, 75, g_cur_palette, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(60, 60, 40, g_cur_palette), g_font_main, 0);
    strcpy(label, name);
    strcat(label, "...");
    if (g_03be == 0)
        font_print(160, 97, label, g_font_main, 1, g_x_visible_page_offs);
    else if ((signed char)g_03be < 0)
        font_print(160, 97, "DEMO...", g_font_main, 1, g_x_visible_page_offs);

    g_damage_objects = 0;
    strcpy(path, g_track_dir);
    strcat(path, name);
    strcat(path, ".SS");
    top10_load(path);
    fp = fopen(path, "rb");
    if (fp == NULL)
        fatal_error(path);
    fseek(fp, 4, SEEK_CUR);
    version = (signed char)fgetc(fp);
    if (version != TRACK_VERSION) {
        if (version < TRACK_VERSION)
            return 1;                   /* the original leaves the file open here */
        if (g_registered == 0)
            return 2;
    }
    if (fgetc(fp) != TRACK_FORMAT) {
        fclose(fp);
        return 1;
    }
    fseek(fp, 0x165, SEEK_CUR);         /* skip TOP10 block -> header offset 0x16b */
    fread_word_be(fp);
    fread_word_be(fp);
    flags = fgetc(fp);
    if (flags > 1) {
        if (flags & 0x40)
            fatal_error("Sorry but this game can't read this tracks.\nPlease buy the original game.\n");
        else
            fatal_error("Sorry, the track is too new for this version.\nPlease get a newer one from www.lut.fi/~tkauppin");
    }
    fseek(fp, 10, SEEK_CUR);
    x_rect_fill_clipped(0, 0, MAP_W, MAP_H, 0x15, g_x_hidden_page_offs);

    /* author and 'registered' strings with checksums */
    i = 0;
    do {
        g_track_author[i] = (char)fgetc(fp);
        sum_a1 += (signed char)g_track_author[i] | 1;
        sum_a2 += ((signed char)g_track_author[i] + i) & 0x65;
        g_track_author[i] = char_toupper_intl(g_track_author[i]);
        i++;
    } while (g_track_author[i - 1] != '\0');
    i = 0;
    do {
        g_track_registered[i] = (char)fgetc(fp);
        sum_r1 += (signed char)g_track_registered[i] | 1;
        sum_r2 += ((signed char)g_track_registered[i] + i) & 0x55;
        g_track_registered[i] = char_toupper_intl(g_track_registered[i]);
        i++;
    } while (g_track_registered[i - 1] != '\0');
    {
        i16 w1 = fread_word_be(fp);
        i16 w2 = fread_word_be(fp);
        i16 w3 = fread_word_be(fp);
        i16 w4 = fread_word_be(fp);
        if (w1 != sum_a1 || w2 != sum_a2 || w3 != sum_r1 || w4 != sum_r2)
            fatal_error("Error in track");
    }

    /* objects: draw them (special blocks become sprites, damage objects are listed) */
    g_2986 = 0;
    obj_count = fread_word_be(fp);
    obj_pos = ftell(fp);
    g_2ea3 = 0;
    for (n = 0; n < obj_count; n++) {
        ox = fread_word_be(fp);
        oy = fgetc(fp);
        obj = fgetc(fp);
        variant = fgetc(fp);
        if (obj > g_dat_object_count) {
            x_text_mode();
            printf("Problems with track %s\nUnable to load track block", name);  /* original also passed an unused ftell(fp) */
            fclose(fp);
            exit(0);
        }
        if (obj == OBJ_DAMAGE || obj == OBJ_FUEL) {
            g_damage_objects = 1;
            if ((signed char)g_2ea3 < MAX_DAMAGE_OBJECTS) {
                g_2ee0[(signed char)g_2ea3] = ox;
                DAMAGE_OBJ_Y[(signed char)g_2ea3] = oy + 5;
                g_2ea3++;
            }
        }
        special = -1;
        for (i = 0; i < 5; i++) {
            if (g_special_block_ids[i] == obj)
                special = (signed char)i;
        }
        if (special >= 0) {
            SPECIAL_X[g_2986] = (ox - g_special_block_offset[special]) * 16;
            SPECIAL_Y[g_2986] = (oy - g_special_block_offset[special]) * 16;
            g_2be0[g_2986] = 0;
            g_2b18[g_2986] = 0;
            if (special >= 5)
                fatal_error("Unknown track block. Please use newer game.");
            SPECIAL_TYPE[g_2986] = special;
            g_2d0c[g_2986] = 1;
            g_2986++;
            if ((int)g_2986 >= MAX_SPECIAL_BLOCKS)
                g_2986 = MAX_SPECIAL_BLOCKS - 1;
        } else if ((obj == OBJ_DAMAGE || obj == OBJ_FUEL) && g_rule_damage == 0 && g_rule_fuel == 0) {
            g_damage_objects = 0;
        } else {
            xms_draw_image(g_dat_object_xms_base + obj + g_dat_object_count * variant, ox, oy,
                           g_x_hidden_page_offs);
        }
    }
    smooth_track_edges();

    /* checkpoint rectangles */
    g_5d47 = fread_word_be(fp);
    for (i = 0; i < (int)g_5d47; i++) {
        g_5d49[i] = fread_word_be(fp);
        g_5ed9[i] = fgetc(fp);
        g_5e11[i] = fread_word_be(fp);
        g_5fa1[i] = fgetc(fp);
    }

    /* AI waypoint rectangles (grown by 2 pixels) */
    g_4e09 = fread_word_be(fp);
    if (g_4e09 == 0) {
        setup_race_players(1, 0);       /* no AI route: humans only */
        shuffle_start_positions(1);
    }
    for (i = 0; i < g_4e09; i++) {
        g_4e0b[i] = fread_word_be(fp);
        g_5063[i] = fgetc(fp);
        g_52bb[i] = fread_word_be(fp);
        g_5513[i] = fgetc(fp);
        g_576b[i] = fread_word_be(fp);
        g_59c3[i] = fgetc(fp);
        fgetc(fp);
        if (g_4e0b[i] > 1)
            g_4e0b[i] -= 2;
        g_52bb[i] += 2;
        if (g_5063[i] > 1)
            g_5063[i] -= 2;
        g_5513[i] += 2;
    }

    /* AI target points, 1-based */
    g_6069 = fread_word_be(fp) + 1;
    for (i = 1; i < g_6069; i++) {
        AI_POINT_X[i] = fread_word_be(fp);
        AI_POINT_Y[i] = fgetc(fp);
        fgetc(fp);
    }

    /* start grid: two columns beside the start position, front row = grid slots 0/1 */
    start_x = fread_word_be(fp);
    start_y = fread_word_be(fp);
    start_dir = fgetc(fp);
    start_layer = (byte)fgetc(fp);
    fgetc(fp);
    dir_front = (start_dir / 10 + 2) & 0xF;
    dir_back = (dir_front + 4) & 0xF;
    for (i = 0; i < 4; i++) {
        sign = 1;
        dir = (signed char)dir_back;
        switch (g_player_state[i].grid_slot) {
        case 0:
            sign = -1;
            break;
        case 1:
            dir = (signed char)dir_front;
            break;
        case 2:
            dir = (signed char)dir_front;
            sign = -1;
            break;
        }
        /* computed in 16 bits, then sign-extended (as the original) */
        g_player_x[i] = (i32)(i16)(start_x * 100 + sign * s_dir_x[dir] * 6);
        g_player_y[i] = (i32)(i16)(start_y * 100 + sign * s_dir_y[dir] * 6);
        g_player_heading[i] = (i16)(start_dir * 120);
        g_player_layer[i] = start_layer;
    }

    /* collision map from the object masks */
    setmem(g_track_height_map, 64000U, 0);
    setmem(g_track_surface_hi_map, 16000U, 0);
    fseek(fp, obj_pos, SEEK_SET);
    for (n = 0; n < obj_count; n++) {
        ox = fread_word_be(fp);
        oy = fgetc(fp);
        obj = fgetc(fp);
        variant = fgetc(fp);
        if (g_damage_objects || (obj != OBJ_DAMAGE && obj != OBJ_FUEL))
            track_stamp_object_mask(ox, oy, obj, (signed char)variant, (signed char)flags);
    }
    fclose(fp);
    precompute_line_of_sight();
    palette_fade(90, 0, 2, g_cur_palette);
    x_page_flip(0, 0);
    return 0;
}

/* 1413:27fe - is x,y a wall for the given player (player < 0: use 'layer')? Airborne players
   and players with g_player_464e == 0 never collide. Gates 0x16.. are solid below g_4510. */
byte is_track_solid(i16 x, i16 y, signed char player, char layer)
{
    uint surface = 0;

    if (player >= 0)
        layer = g_player_layer[player];
    if (player < 0 || (g_player_state[player].jump_timer == 0 && g_player_464e[player] != 0))
        surface = track_map_get(x, y, layer);
    if (surface == SURF_WALL)
        return 1;
    if (surface >= SURF_GATE_FIRST && surface <= SURF_GATE_LAST)
        return (int)(surface - SURF_GATE_FIRST) <= (int)g_4510 - 1;
    return 0;
}

/* 1413:2d26 - walk the line x1,y1 -> x2,y2. Wall: returns -1 with the last free point*scale in
   out_x/out_y (and snaps the player). check_player != 0: returns find_player_near_point()'s
   result for the first car found (excluding check_player-1). 0 = free line. */
signed char trace_line_collision(i16 x1, i16 y1, i16 x2, i16 y2, i16 *out_x, i16 *out_y,
                                 signed char scale, char check_player, signed char player,
                                 char layer)
{
    i16 dx = x1 - x2;
    i16 dy = y1 - y2;
    i16 adx = dx, ady = dy;
    signed char sx = -1, sy = -1;
    i16 fx = x1, fy = y1;               /* last free point */
    i16 x, y, i;
    signed char hit;

    if (adx < 0) { adx = -adx; sx = 1; }
    if (ady < 0) { ady = -ady; sy = 1; }

    if (ady > adx || adx != 0) {
        i16 len = ady > adx ? ady : adx;
        for (i = 0; i <= len; i++) {
            /* the product is truncated to 16 bits before the division (imul; cwd; idiv) */
            if (ady > adx) {
                x = x1 - (i16)(i * dx) / ady;
                y = y1 + i * sy;
            } else {
                x = x1 + i * sx;
                y = y1 - (i16)(i * dy) / adx;
            }
            if (is_track_solid(x, y, player, layer)) {
                if (i > 0) {
                    *out_x = fx * scale;
                    *out_y = fy * scale;
                    player_wall_hit_snap(fx, fy, player);
                    return -1;
                }
            } else {
                fx = x;
                fy = y;
            }
            if (check_player) {
                hit = (signed char)find_player_near_point(fx, fy, check_player - 1, layer);
                if (hit != 0) {
                    *out_x = fx * scale;
                    *out_y = fy * scale;
                    return hit;
                }
            }
        }
    } else if (check_player) {
        /* zero-length line */
        hit = (signed char)find_player_near_point(x1, y1, check_player - 1, layer);
        if (hit != 0)
            return hit;
    }
    return 0;
}
