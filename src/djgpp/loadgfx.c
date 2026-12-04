/*
 * loadgfx.c - loading of fonts, graphics, samples, SLICKS.DAT (track objects + masks into XMS)
 * and the player cars (sprites, stats, recolouring, shadow) (segment 1413).
 *
 * Resources are read from the SLICKS.000 archive; an empty file name continues with the next
 * archive entry after the previous one (see res_fopen), '+' continues in the same file.
 */
#include "slicks.h"

/* ---- globals owned by this module ----------------------------------------------------- */
char g_special_block_ids[5] = { 'O', 'P', 'Q', 'R', 'Y' };  /* DS:013c */
char g_special_block_offset[5] = { 0, -2, 0, -2, 0 };       /* DS:0141 */
Image16 *g_image16_tune_ind;            /* DS:2826 */
Image16 *g_image16_282a;                /* DS:282a */
Image16 *g_image16_282e;                /* DS:282e */
byte g_player_colors[4][6];             /* DS:296e two RGB colours per player */
byte *g_special_object_images[51];      /* DS:2dd4 */
i16 g_special_object_count;            /* DS:2ea0 */
uint g_447e;                            /* DS:447e XMS slot of an image loaded in load_game_graphics */
uint g_4480;                            /* DS:4480 XMS slot */
Image16 *g_image16_4484;                /* DS:4484 */
Image16 *g_image16_4488;                /* DS:4488 */
Image16 *g_image16_448c;                /* DS:448c computer-driver icon (top10 list) */
Image16 *g_image16_4490;                /* DS:4490 best-time marker in intermission */
char g_44e6[30];                        /* DS:44e6 sample handles of the 27 game sounds (was g_44e6/g_44e8) */
char g_car_marker_x[4][2][16];          /* DS:4548 */
char g_car_marker_y[4][2][16];          /* DS:45c8 */
i16 g_car_sprite_offset[4];            /* DS:479d */
byte g_car_shadow_w[4];                 /* DS:4867 */
byte g_car_shadow_h[4];                 /* DS:486b */
byte g_car_radius[4];                   /* DS:486f */
byte g_car_power[4];                    /* DS:4873 */
byte g_car_handling[4];                 /* DS:4877 */
byte g_car_stat_487b[4];                /* DS:487b */
byte g_car_stat_487f[4];                /* DS:487f */
byte g_car_stat_4883[4];                /* DS:4883 */
byte g_car_stat_4887[4];                /* DS:4887 */
byte g_car_stat_488b[4];                /* DS:488b */
byte g_car_stat_488f[4];                /* DS:488f */
byte g_car_stat_4893[4];                /* DS:4893 */
byte g_car_stat_4897[4];                /* DS:4897 */
byte g_car_stat_489b[4];                /* DS:489b */
byte g_car_stat_489f[4];                /* DS:489f */
byte g_car_stat_48a3[4];                /* DS:48a3 */
byte g_car_stat_48a7[4];                /* DS:48a7 */
byte g_car_stat_48ab[4];                /* DS:48ab */
byte g_car_stat_48af[4];                /* DS:48af */
byte g_car_stat_48b3[4];                /* DS:48b3 */
byte g_car_stat_48b7[4];                /* DS:48b7 */
byte g_car_stat_48bb[4];                /* DS:48bb */
byte g_car_mass[4];                     /* DS:48bf */
byte g_car_stat_48c3[4];                /* DS:48c3 */
byte g_car_stat_48c7[4];                /* DS:48c7 */
byte g_car_stat_48cb[4];                /* DS:48cb */
byte g_car_stat_48cf[4];                /* DS:48cf */
byte g_car_stat_48d3[4];                /* DS:48d3 */
byte g_car_stat_48d7[4];                /* DS:48d7 */
byte g_car_stat_48db[4];                /* DS:48db */
byte g_car_fuel_tank[4];                /* DS:48df */
byte g_car_armour[4];                   /* DS:48e3 */
byte *g_car_sprites[4][17];             /* DS:48e7 */
i16 g_dat_mask_xms_base;               /* DS:4d91 */
uint g_4d95;                            /* DS:4d95 XMS slot */
i16 g_dat_mask_count;                  /* DS:4d97 */

/* sprite/palette pointers filled by load_game_graphics that had no named global */
byte *g_sprites_062b[3];                /* DS:062b */
byte *g_sprite_0637;                    /* DS:0637 */
byte *g_sprite_063b;                    /* DS:063b */
byte *g_sprites_063f[3];                /* DS:063f */
byte *g_sprite_2816;                    /* DS:2816 used by race_main_loop */
byte *g_sprite_281a;                    /* DS:281a used by race_main_loop */
byte *g_sprite_2822;                    /* DS:2822 used by race_main_loop */
byte *g_sprite_2832;                    /* DS:2832 */
byte *g_sprites_283a[8];                /* DS:283a used by race_main_loop */
byte *g_sprites_285a[3];                /* DS:285a used by spawn_explosion_sprites */
byte *g_sprites_2866[4];                /* DS:2866 used by spawn_explosion_sprites */
byte *g_sprites_2876[3];                /* DS:2876 */
byte *g_sprite_4494;                    /* DS:4494 */
byte *g_sprites_63c0[13];               /* DS:63c0 per part icon, used by draw_player_hud_bars */
uchar *g_palette_6295;                  /* DS:6295 */

#define CAR_SPRITE_SIZE     420         /* 0x1a4 bytes per car frame buffer */
#define CAR_FRAMES          16
#define CAR_SHADOW          16          /* index of the shadow sprite in g_car_sprites[p] */
#define NUM_SAMPLES         27
#define MARKER_MAIN         0xff        /* car sprite marker pixels (wheel/gun positions) */
#define MARKER_SECOND       0xfe
#define DAT_MIN_OBJECTS     50
#define DAT_SCAN_LIMIT      1000000L    /* bytes searched for the sprite section marker */

/* 1413:02bf - player colour gradients: palette entries 1+p*5..5+p*5 blend colour A -> B */
void build_player_color_gradients(void)
{
    signed char p, step, c;

    for (p = 0; p < 4; p++) {
        for (step = 0; step < 5; step++) {
            for (c = 0; c < 3; c++) {
                g_palette_main[(step + p * 5 + 1) * 3 + c] =
                    (uchar)(((signed char)g_player_colors[p][c] * (4 - step)) / 4)
                    + (uchar)(((signed char)g_player_colors[p][3 + c] * step) / 4);
            }
        }
    }
}

/* 1413:0384 - load the three fonts, three hicolor icons and the main palette */
void load_fonts(void)
{
    g_font_main = font_load("/KIRJ.@F", 0);
    if (g_font_main == NULL)
        fatal_error("load error");
    g_font_2 = font_load("", 0);
    g_font_3 = font_load("", 0);
    g_image16_4484 = load_image16("", 2);
    g_image16_4488 = load_image16("", 2);
    g_image16_448c = load_image16("", 3);
    palette_load("", &g_palette_main, 3);
}

/* 1413:0427 - allocate car sprite buffers and the collision map, load all game graphics */
void load_game_graphics(void)
{
    int p;
    signed char k;

    draw_loading_progress(10);
    for (p = 0; p < 4; p++)
        for (k = 0; k < 17; k++)
            g_car_sprites[p][k] = malloc(CAR_SPRITE_SIZE);
    g_track_height_map = malloc(0xFA04U);
    if (g_track_height_map == NULL)
        fatal_error("Out of memory [img]");
    draw_loading_progress(25);
    palette_load("/PartII", &g_palette_partii, 3);
    xms_load_image_file("", 1);
    draw_loading_progress(35);
    palette_load("", &g_palette_6291, 3);
    sprite_load("", (void **)&g_sprite_0637, 3);
    sprite_load("", (void **)&g_sprite_063b, 3);
    sprite_load_multi("", (void **)g_sprites_063f, 3, 3, 1);
    draw_loading_progress(45);
    g_447e = xms_load_image_file("", 1);
    palette_load("", &g_palette_6295, 3);
    draw_loading_progress(55);
    sprite_load_multi("", (void **)g_sprites_2876, 3, 3, 1);
    sprite_load_multi("", (void **)g_sprites_062b, 3, 3, 1);
    g_4d95 = xms_load_image_file("", 0);
    g_4480 = xms_load_image_file("", 0);
    xms_load_image_file("", 0);
    g_image16_4490 = load_image16("", 1);
    palette_load("", &g_palette_tune, 3);
    sprite_load("", (void **)&g_sprite_2816, 3);
    sprite_load("", (void **)&g_sprite_281a, 3);
    sprite_load("", (void **)&g_sprite_2822, 3);
    sprite_load_multi("", (void **)g_sprites_63c0, 13, 3, 1);
    sprite_load_multi("", (void **)g_sprites_283a, 8, 3, 1);
    sprite_load_multi("", (void **)g_sprites_285a, 3, 3, 1);
    sprite_load("", (void **)&g_sprite_2832, 3);
    sprite_load_multi("", (void **)g_sprites_2866, 4, 3, 1);
    sprite_load("", (void **)&g_2836, 3);          /* race.c DS:2836 (far pointer) */
    sprite_load("", (void **)&g_281e, 3);          /* race.c DS:281e (far pointer) */
    sprite_load("", (void **)&g_sprite_4494, 3);
    g_image16_tune_ind = load_image16("/tune_ind.@16", 2);
    g_image16_282a = load_image16("", 2);
    g_image16_282e = load_image16("", 2);
    draw_loading_progress(60);
}

/* 1413:06e0 - load the 27 game samples (stop at the first failure, with a message if sound on) */
void load_samples(void)
{
    bool ok = 1;
    int i;

    snd_free_all_samples();
    memset(g_44e6, 0, sizeof(g_44e6));
    res_fopen("=/samples");             /* positions the archive; the handle is not used/closed */
    for (i = 0; i < NUM_SAMPLES; i++) {
        if (!ok)
            continue;
        g_44e6[i] = (char)snd_load_wav("", 0);
        if (g_44e6[i] < 1) {
            ok = 0;
            if (g_snd_enabled) {
                font_print(0, 0, "UNABLE TO LOAD SAMPLE (OUT OF MEMORY)", g_font_main, 4,
                           g_x_visible_page_offs);
                font_print_int(0, 10, i, g_font_main, 4, g_x_visible_page_offs);
                delay_ms(1000);
            }
        }
    }
}

/* 1413:0b3b - key-off / silence OPL2 channels 0..3 */
void opl_silence_channels(void)
{
    int ch;

    for (ch = 0; ch < 4; ch++) {
        adlib_write((byte)(0xB0 + ch), 0x20);
        adlib_write((byte)(0xA0 + ch), 0);
    }
}

/* 1413:20f2 - load SLICKS.DAT: track object images into XMS (plus 3 rotated/mirrored sets),
   special block images, extra sprites and the collision masks (also in 4 variants) */
void load_slicks_dat(void)
{
    static const char unrotated[6] = { 0x1f, 0x20, 0x21, 0x22, 0x3f, 0x40 };
    FILE *fp;
    int i, k;
    i16 w, h;
    signed char pass, c;
    char mode;
    long pos;
    char result;

    g_dat_object_count = 1;
    g_special_object_count = 0;
    g_dat_object_xms_base = xms_load_image_file("SLICKS.DAT", 2);
    while (xms_load_image_file("+SLICKS.DAT", 3) > 0) {
        for (k = 0; k < 5; k++) {
            if (g_special_block_ids[k] == g_dat_object_count) {
                /* keep a conventional-memory copy of special (animated) blocks */
                xms_image_get_size(g_dat_object_count, &w, &h);
                g_special_object_images[g_special_object_count] = malloc((u16)(w * h + 4));   /* 16-bit size */
                if ((char)xms_get_image(g_special_object_images[g_special_object_count++],
                                        g_dat_object_xms_base + g_dat_object_count))
                    fatal_error("Oom [xms]");
            }
        }
        g_dat_object_count++;
    }
    if (g_dat_object_xms_base == 0 || g_dat_object_count < DAT_MIN_OBJECTS)
        fatal_error("SLICKS.dat");

    /* variants 1..3 of every object (some objects only get the mirrored variant) */
    for (pass = 1; pass < 4; pass++) {
        for (i = 0; i < g_dat_object_count; i++) {
            mode = pass;
            for (c = 0; c < 6; c++) {
                if (unrotated[c] == i)
                    mode = (char)((pass & 1) * 3);
            }
            if (xms_copy_image_converted(g_dat_object_xms_base + i, mode) == 0)
                fatal_error("XMS problems");
        }
    }

    /* find the extra sprite section (marker 12 34 00) in SLICKS.DAT */
    fp = res_fopen("SLICKS.DAT");
    if (fp == NULL)
        fatal_error("Error [dat]");
    for (pos = 0; pos < DAT_SCAN_LIMIT; pos++) {
        if (fgetc(fp) == 0x12 && fgetc(fp) == 0x34 && fgetc(fp) == 0) {
            g_res_saved_pos = ftell(fp);
            break;
        }
    }
    fclose(fp);
    result = 0;
    while (result == 0) {
        result = (char)sprite_load("+SLICKS.DAT",
                                   (void **)&g_special_object_images[g_special_object_count++], 3);
        if (result == 2)
            fatal_error("OoM [dat]");
    }
    g_special_object_count--;

    /* collision masks */
    g_dat_mask_count = 1;
    g_dat_mask_xms_base = xms_load_image_file("/masks", 3);
    while (xms_load_image_file("", 3) > 0)
        g_dat_mask_count++;
    for (pass = 1; pass < 4; pass++) {
        for (pos = 0; pos < (long)g_dat_mask_count; pos++) {
            if (xms_copy_image_converted(g_dat_mask_xms_base + (int)pos, pass) == 0)
                fatal_error("XMS error");
        }
        draw_loading_progress(pass * 10 + 65);
    }
}

/* 1413:24ec - recolour a car sprite: colours 1..5 -> player's gradient, 0xff -> 0x19 */
void recolor_car_sprite(signed char player, byte *sprite)
{
    int x, y;
    int color;

    for (x = 0; x < sprite[0] * 4; x++) {
        for (y = 0; y < sprite[1]; y++) {
            color = sprite_get_pixel(x, y, sprite);
            if (color != 0 && color < 6)
                sprite_set_pixel(x, y, (uchar)(color + player * 5), sprite);
            if (color == MARKER_MAIN)
                sprite_set_pixel(x, y, 0x19, sprite);
        }
    }
}

/* 1413:2571 - record marker pixels (0xff always, 0xfe up to two) of a car frame in
   g_car_marker_x/y and paint them over (0xff -> 0x19, 0xfe -> 0xb8) */
void find_car_sprite_markers(signed char player, signed char frame, byte *sprite)
{
    int n = 0;
    int x, y;
    uchar color;

    g_car_marker_x[player][0][frame] = -1;
    g_car_marker_x[player][1][frame] = -1;
    for (x = 0; x < (signed char)sprite[0] * 4; x++) {
        for (y = 0; y < (signed char)sprite[1]; y++) {
            color = sprite_get_pixel(x, y, sprite);
            if (color == MARKER_MAIN || (color == MARKER_SECOND && n < 2)) {
                /* n is not range-checked for 0xff markers (as in the original) */
                g_car_marker_x[player][n][frame] = (char)x;
                g_car_marker_y[player][n][frame] = (char)y;
                n++;
                sprite_set_pixel(x, y, sprite_get_pixel(x, y, sprite) == MARKER_MAIN ? 0x19 : 0xb8,
                                 sprite);
            }
        }
    }
}

/* 1413:2679 - build the square shadow sprite g_car_sprites[p][16] (size w+h, dithered
   lower-right triangle in colour 37) */
void build_car_shadow_sprite(i16 player)
{
    byte *shadow = g_car_sprites[player][CAR_SHADOW];
    uint size = (uint)g_car_shadow_w[player] + g_car_shadow_h[player];
    uint h = g_car_shadow_h[player];
    int x, y;

    shadow[0] = (byte)((size + 3) / 4);
    shadow[1] = (byte)size;
    for (x = 0; x < (int)(((size + 3) / 4) * 4); x++)
        for (y = 0; y < (int)size; y++)
            sprite_set_pixel(x, y, 0, shadow);
    for (x = h; x < (int)size; x++)
        for (y = h + x % 2; y < (int)size; y += 2)
            sprite_set_pixel(x, y, 37, shadow);
    sprite_set_pixel(h, size, 0, shadow);
    sprite_set_pixel(size, h, 0, shadow);
    sprite_set_pixel(size, size, 0, shadow);
}

/* 1413:27bb - sprite_transform with source/destination swapped (mode 1) */
void sprite_transform_swapped(byte *dst, byte *src)
{
    sprite_transform(src, dst, 1);
}

/* 1413:2f1e - load car type car_type for a player (sprites + 33 stat bytes) unless already
   loaded; returns 1 if the sprites could not be loaded, else 0 */
i16 load_player_car(signed char player, char car_type)
{
    char name[6];
    FILE *fp;
    signed char k;

    if (g_player_loaded_car[player] == car_type)
        return 0;
    g_player_loaded_car[player] = car_type;
    memcpy(name, "/car_", sizeof(name));
    name[4] = (char)(car_type + '0');
    if ((char)sprite_load(name, (void **)&g_car_sprites[player][0], 1) != 0)
        return 1;
    sprite_load("", (void **)&g_car_sprites[player][1], 1);
    sprite_load("", (void **)&g_car_sprites[player][2], 1);
    sprite_load("", (void **)&g_car_sprites[player][3], 1);

    fp = res_fopen("");
    g_car_shadow_w[player] = (byte)fgetc(fp);
    g_car_shadow_h[player] = (byte)fgetc(fp);
    g_car_radius[player] = (byte)fgetc(fp);
    g_car_stat_48bb[player] = (byte)fgetc(fp);
    g_car_power[player] = (byte)fgetc(fp);
    g_car_stat_487b[player] = (byte)fgetc(fp);
    g_car_handling[player] = (byte)fgetc(fp);
    g_car_stat_487f[player] = (byte)fgetc(fp);
    g_car_stat_4887[player] = (byte)fgetc(fp);
    g_car_stat_4883[player] = (byte)fgetc(fp);
    g_car_stat_488b[player] = (byte)fgetc(fp);
    g_car_stat_4893[player] = (byte)fgetc(fp);
    g_car_stat_488f[player] = (byte)fgetc(fp);
    g_car_stat_4897[player] = (byte)fgetc(fp);
    g_car_stat_489f[player] = (byte)fgetc(fp);
    g_car_stat_489b[player] = (byte)fgetc(fp);
    g_car_stat_48a3[player] = (byte)fgetc(fp);
    g_car_stat_48ab[player] = (byte)fgetc(fp);
    g_car_stat_48a7[player] = (byte)fgetc(fp);
    g_car_stat_48af[player] = (byte)fgetc(fp);
    g_car_stat_48b7[player] = (byte)fgetc(fp);
    g_car_stat_48b3[player] = (byte)fgetc(fp);
    g_car_mass[player] = (byte)fgetc(fp);
    g_car_sprite_offset[player] = (i16)((fgetc(fp) - 100) * 2);
    g_car_stat_48c3[player] = (byte)fgetc(fp);
    g_car_stat_48c7[player] = (byte)fgetc(fp);
    g_car_stat_48cb[player] = (byte)fgetc(fp);
    g_car_stat_48cf[player] = (byte)fgetc(fp);
    g_car_stat_48d3[player] = (byte)fgetc(fp);
    g_car_stat_48d7[player] = (byte)fgetc(fp);
    fgetc(fp);
    g_car_stat_48db[player] = 0;
    g_car_stat_48db[player] += (byte)fgetc(fp);
    g_car_armour[player] = (byte)fgetc(fp);
    g_car_fuel_tank[player] = (byte)fgetc(fp);
    fclose(fp);
    if (g_car_stat_48c7[player] == 0xff)
        fatal_error("car");

    /* frames 4..15 are the loaded 0..11 rotated by 90 degrees */
    for (k = 0; k < 12; k++)
        sprite_transform(g_car_sprites[player][k], g_car_sprites[player][k + 4], 1);
    for (k = 0; k < CAR_FRAMES; k++) {
        find_car_sprite_markers(player, k, g_car_sprites[player][k]);
        recolor_car_sprite(player, g_car_sprites[player][k]);
    }
    build_car_shadow_sprite(player);
    return 0;
}
