/*
 * main.c - program entry and startup/shutdown (segment 1413, 1413:aee6 main and helpers),
 * Borland-compatible random number generator.
 */
#include "slicks.h"
#include <time.h>
#include <ctype.h>
#include "startup.h"

/* ---- globals owned by this module ----------------------------------------------------- */
uchar g_video_mode;                     /* DS:0094 mode argument for gfx_reset_mode (always 0) */
uchar g_show_xms_usage;                 /* DS:05c5 print used XMS at exit (never set) */
uchar g_1df2;                           /* DS:1df2 set to 1 at startup, checked by take_screenshot */
void (*g_controls_callback)(void);      /* DS:223e/2240 set to keyboard_to_controls; the INT 9 handler calls it */
uchar g_2287;                           /* DS:2287 set to 2 at startup, otherwise unused */
uint *g_text_screen = (uint *)0xB8000000L; /* DS:22a8 colour text-mode screen B800:0000 */
uint g_country_code;                    /* DS:22be DOS country code (init_country_info); 358 = Finland */
byte g_profile_43bf[100];               /* DS:43bf copied by profile_copy, not saved */
char g_player_loaded_car[4];            /* DS:442b car whose data is currently loaded (-1 = none) */
uint g_447c;                            /* DS:447c XMS slot of the saved main-menu background */

/* Borland rand() state (DS:267c, initial value 1) */
static ulong s_rand_seed = 1;

/* default key bindings (DS:064b): accel, brake, left, right, fire per human player */
static const PlayerControls s_default_key_bindings[4] = {
    { 0x3a, 0x2a, 0x2c, 0x2d, 0x1d },   /* CapsLock, LShift, Z, X, Ctrl */
    { 0x47, 0x4b, 0x52, 0x1c, 0x4f },   /* Home, Left, Ins, Enter, End (keypad) */
    { 0x0b, 0x18, 0x28, 0x2b, 0x19 },   /* 0, O, ', \, P */
    { 0x15, 0x23, 0x30, 0x31, 0x24 }    /* Y, H, B, N, J */
};

#define TEXT_COLS           80
#define TEXT_ROWS           25
#define REK_NAME_MAX        60          /* bytes read from SLICKS.REK */
#define REK_NO_NAME         0x9c        /* first byte 0x9c = no registration */
#define KEY_Y               0x15
#define KEY_F1              0x3b
#define COUNTRY_FINLAND     358         /* Finnish ordering info printed at exit */


/* ---- Borland RNG --------------------------------------------------------------------- */
/* Borland rand(): 32-bit LCG, returns the high word & 0x7fff */
static int bc_rand(void)
{
    s_rand_seed = s_rand_seed * 0x015A4E35UL + 1;
    return (int)(s_rand_seed >> 16) & 0x7FFF;
}

/* Borland srand(): low word = seed, high word = 0 */
static void bc_srand(uint seed)
{
    s_rand_seed = seed;
}

/* ---- Borland conio helpers: putch() honours the text attribute --------------------------- */
static void con_putch_attr(uchar ch)
{
    union REGS r;
    int x = wherex();
    int y = wherey();

    r.h.ah = 0x09;                      /* write char + attribute at cursor */
    r.h.al = ch;
    r.h.bh = 0;
    r.h.bl = bc_textattr;
    r.x.cx = 1;
    int86(0x10, &r, &r);
    if (++x > TEXT_COLS) {
        x = 1;
        if (++y > TEXT_ROWS) {
            r.x.ax = 0x0601;            /* scroll the screen up one line */
            r.h.bh = bc_textattr;
            r.x.cx = 0x0000;
            r.x.dx = ((TEXT_ROWS - 1) << 8) | (TEXT_COLS - 1);
            int86(0x10, &r, &r);
            y = TEXT_ROWS;
        }
    }
    gotoxy(x, y);
}

/* 1413:0002 - wall clock in 1/100 s units (time(NULL) * 100), for the menu idle timer */
long get_time_ms(void)
{
    return (long)time(NULL) * 100L;
}

/* 1413:001d - copy a char/attribute text screen resource to video memory starting at row */
void show_text_screen(char *name, int row)
{
    FILE *fp;
    int cell;
    int ch;

    fp = res_fopen(name);
    if (fp == NULL)
        return;
    cell = row * TEXT_COLS;
    for (;;) {
        ch = fgetc(fp);
        if (ch < 0 || ch == '@')
            break;
        g_text_screen[cell] = (fgetc(fp) << 8) + ch;
        cell++;
    }
    fclose(fp);
    gotoxy(cell % TEXT_COLS + 1, cell / TEXT_COLS);
}

/* 1413:ad02 - print a line: \x01<attr> sets the colour, '|' skips a column; ends with newline */
void print_colored_text_line(const char *text)
{
    int i;

    for (i = 0; text[i] != '\0'; i++) {
        if (text[i] == 1) {
            textattr((uchar)text[i + 1]);
            i++;
        } else if (text[i] == '|') {
            gotoxy(wherex() + 1, wherey());
        } else {
            con_putch_attr((uchar)text[i]);
        }
    }
    puts("");
}

/* 1413:ad71 - the coloured (Finnish) ordering information box of the shareware version */
void print_exit_order_info(void)
{
    static const char empty_line[] =
        "|||||\x01\x0f\xdb\x01p                                                                 \x01\x08\xdb\xb0\xb0";

    gotoxy(1, 2);
    print_colored_text_line("|||||\x01\x7f\xdb\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf"
        "\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf"
        "\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf\xdf"
        "\xdf\xdf\xdf\x01x\xdc\x01\x07");
    print_colored_text_line("|||||\x01\x0f\xdb\x01>        SLICKS 'N' SLIDE \x01" "4- UNREGISTERED "
        "SHAREWARE VERSION        \x01\x08\xdb\xb0\xb0");
    print_colored_text_line(empty_line);
    print_colored_text_line(empty_line);
    print_colored_text_line("|||||\x01\x0f\xdb\x01~   Voit tilata pelin my\x94s edullisesti tekij\x84lt\x84:"
        "                 \x01\x08\xdb\xb0\xb0");
    print_colored_text_line(empty_line);
    print_colored_text_line("|||||\x01\x0f\xdb\x01p     \xfa Postiennakolla \x01~60\x01pmk"
        "                                       \x01\x08\xdb\xb0\xb0");
    print_colored_text_line("|||||\x01\x0f\xdb\x01p     \xfa Maksamalla \x01~40\x01pmk tilille "
        "800021-25973031                   \x01\x08\xdb\xb0\xb0");
    print_colored_text_line("|||||\x01\x0f\xdb\x01p     \xfa K\x84teisell\x84 \x01~40\x01pmk (kirjekuoren mukaan)"
        "                      \x01\x08\xdb\xb0\xb0");
    print_colored_text_line(empty_line);
    print_colored_text_line(empty_line);
    print_colored_text_line("|||||\x01\x0f\xdb\x01p                                 L\x84het\x84 tilaus "
        "osoitteeseen      \x01\x08\xdb\xb0\xb0");
    print_colored_text_line(empty_line);
    print_colored_text_line("|||||\x01\x0f\xdb\x01p                               \x01q    Timo Kauppinen"
        "     \x01p           \x01\x08\xdb\xb0\xb0");
    print_colored_text_line("|||||\x01\x0f\xdb\x01p                               \x01q    H\x84llintie 14"
        "       \x01p           \x01\x08\xdb\xb0\xb0");
    print_colored_text_line("|||||\x01\x0f\xdb\x01p                               \x01q    76850 Naaraj"
        "\x84rvi   \x01p           \x01\x08\xdb\xb0\xb0");
    print_colored_text_line("|||||\x01\x7f\xdf\x01x\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc"
        "\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc"
        "\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc\xdc"
        "\xdc\xdc\xdc\xdc\xdc\xdc\xdb\x01\x08\xb0\xb0");
    print_colored_text_line("|||||||\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0"
        "\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0"
        "\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0\xb0"
        "\xb0\xb0");
    print_colored_text_line("\x01\x0f");
    print_colored_text_line("");
    print_colored_text_line("");
    print_colored_text_line("");
}

/* 1413:ae70 - print free conventional/XMS memory (KB) and exit if below the requirements */
void check_free_memory(uint conv_required, uint xms_required_kb)
{
    uint conv_kb;
    uint xms_kb;
    bool too_little;

    conv_kb = (uint)(farcoreleft() >> 10);
    printf("Memory status after loading EXE: conventional %d, xms %d\n", conv_kb, xms_query_free());
    too_little = 0;
    if (conv_kb < conv_required) {
        printf("Not enough free CONVENTIONAL memory (%d required)\n"
               "Please try to free more conventional memory (remove unnecessary drivers\n"
               "from CONFIG.SYS and AUTOEXEC.BAT\n", conv_required);
        too_little = 1;
    }
    xms_kb = xms_query_free();
    if (xms_kb < xms_required_kb) {
        printf("Not enough free XMS memory (about %dkb required)\n"
               "If you don't have XMS driver installed, add this line to\n"
               "the CONFIG.SYS:\n DEVICE=C:DOSHIMEM.SYS (path may various)\n", xms_required_kb);
        too_little = 1;
    }
    if (too_little)
        exit(0);
}

/* read and validate SLICKS.REK (registered user name + two BE checksums) into g_registered */
static void read_registration(void)
{
    /* DS:05cf: in the original a 60-byte name buffer whose first byte is the registered flag;
     * only that byte is read elsewhere (g_registered), so the name is read into a local buffer
     * (reading it into the 1-byte g_registered overran neighbouring globals). */
    char name[REK_NAME_MAX + 1];
    FILE *fp;
    uint i;
    int sum_chars, sum_inv;
    int want_chars, want_inv;

    memset(name, 0, sizeof(name));
    fp = fopen("SLICKS.REK", "rb");
    if (fp != NULL) {
        i = 0;
        do {
            name[i] = (char)fgetc(fp);
            i++;
        } while ((int)i < REK_NAME_MAX && name[i - 1] != '\0');

        if ((uchar)name[0] == REK_NO_NAME) {
            name[0] = '\0';
        } else {
            want_chars = fread_word_be(fp);
            want_inv = fread_word_be(fp);
            sum_chars = 0;
            sum_inv = 0;
            for (i = 0; i < strlen(name); i++) {
                sum_chars += (signed char)name[i];
                sum_inv += 300 - (signed char)name[i];
            }
            if (sum_chars != want_chars || sum_inv != want_inv)
                fatal_error("Invalid SLICKS.REK");
            for (i = 0; i < strlen(name); i++) {
                name[i] = (char)toupper((signed char)name[i]);
                /* uppercase the CP437 Finnish/Swedish letters */
                if ((uchar)name[i] == 0x84) name[i] = (char)0x8e;   /* a-umlaut */
                if ((uchar)name[i] == 0x94) name[i] = (char)0x99;   /* o-umlaut */
                if ((uchar)name[i] == 0x86) name[i] = (char)0x8f;   /* a-ring */
            }
        }
        g_registered = (byte)name[0];
    }
    if (fp != NULL)
        fclose(fp); /* the original called fclose(NULL) too (harmless in Borland's RTL) */
}

/* start-up pictures (SVGA logo, start image + sound, loading screen, trial notice) */
static void show_start_screens(void)
{
    byte *img = NULL;
    int sample;

    sample = snd_load_wav("/startImg.wav", 0);
    if (pcx_show_svga("/SPB_640.PCX")) {
        gfx_reset_mode(g_video_mode, 400);
        img = pcx_load_sprite("/startImg.pcx");
        x_put_pbm(0, 0, img, g_x_visible_page_offs);
        palette_fade(0, 100, 2, img);
        free(img);
    }
    snd_play_sample(sample, 0, 1);
    kbd_wait_key(1000);
    snd_stop_all();
    snd_free_sample((char)sample);

    gfx_reset_mode(g_video_mode, 400);
    palette_fade(0, 0, 0, g_cur_palette);
    img = pcx_load_sprite("/loading.pcx");
    palette_fade(0, 0, 0, g_cur_palette);
    x_rect_fill_clipped(0, 0, 320, 200, 0, g_x_visible_page_offs);
    x_put_pbm(0, 0, img, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(25, 25, 30, g_cur_palette), g_font_2, 0);
    font_print(160, 190, "(C) 1994-1997  TIMO KAUPPINEN", g_font_2, 1, g_x_visible_page_offs);
    palette_fade(0, 100, 3, img);
    free(img);

    /* 40-day trial period of the shareware version */
    if ((uint)(g_date_day + g_date_month * 31 + g_date_year * 372) > (uint)(g_config_date + 40)
        && g_registered == 0) {
        tint_screen_rect(50, 83, 270, 155, 10, 10, 40, 75, g_cur_palette, g_x_visible_page_offs);
        font_set_color(palette_find_nearest(70, 70, 70, g_cur_palette), g_font_main, 0);
        font_print(55, 81, "TRIAL TIME EXPIRED!", g_font_main, 0, g_x_visible_page_offs);
        font_print(160, 105, "HAVE YOU EVER THOUGHT ABOUT", g_font_main, 1, g_x_visible_page_offs);
        font_print(160, 113, "ORDERING THE REGISTERED VERSION?", g_font_main, 1, g_x_visible_page_offs);
        font_print(160, 124, "PLEASE READ ORDERING INFORMATION", g_font_main, 1, g_x_visible_page_offs);
        font_print(160, 132, "FROM THE HELP (F1 IN MAIN MENU)", g_font_main, 1, g_x_visible_page_offs);
        delay_ms(2000);
        font_print(160, 145, ".", g_font_main, 1, g_x_visible_page_offs);
        kbd_wait_key(20000);
    }
}

/* show a full-screen end picture and wait for a key; returns the key or -1 if not loaded */
static int show_end_picture(char *name, bool fade_out_first, bool registered_ad)
{
    byte *img;

    img = pcx_load_sprite(name);
    if (img == NULL)
        return -1;
    if (fade_out_first)
        palette_fade(100, 0, 2, g_cur_palette);
    x_put_pbm(0, 0, img, g_x_visible_page_offs);
    palette_fade(0, 1, 0, img);
    font_set_color(palette_find_nearest(55, 55, 66, g_cur_palette), g_font_main, 0);
    palette_fade(0, 100, 5, img);
    free(img);
    if (registered_ad) {
        font_set_color(palette_find_nearest(63, 118, 63, g_cur_palette), g_font_3, 0);
        if (g_registered == 0)
            delay_ms(300);
    }
    return kbd_wait_key(20000);
}

/* 1413:aee6 - program entry */
int main(int argc, char **argv)
{
    char track_pattern[90];
    char end_pcx[10];
    int saved_palette[64][3];
    uchar r, g, b;
    int i, part;
    signed char result;
    int key;
    int step;
    int color;

    game_startup();     /* the original's Borland #pragma startup/exit routines */
    clrscr();
    puts("Slicks 'N' Slide / SPP edition  1.30D\nCopyright (C) 1993-1997  Timo Kauppinen\n");
    g_1df2 = 1;
    randomize_seed();
    g_joy_dead_zone[1] = 40;
    g_joy_dead_zone[0] = 40;
    g_2287 = 2;
    g_xms_max_slots = 1000;
    g_controls_callback = keyboard_to_controls;
    res_init_archive("SLICKS.000/");

    /* tracks edited with an old SSEDIT start the game with '$' or '*' as first argument */
    if (argc > 1 && (argv[1][0] == '$' || argv[1][0] == '*')) {
        union REGS regs;
        regs.x.ax = 0x0003;             /* 80x25 text mode */
        int86(0x10, &regs, &regs);
        printf("SORRY,\n YOU HAVE TO USE OLDER GAME WITH THAT SSEDIT... :(\n");
        getch();
        return 2;
    }
    if (argc > 1 && argv[1][0] == '~' && argv[1][1] == 'H')
        init_default_settings();

    for (i = 0; i < 4; i++)
        g_key_bindings[i] = s_default_key_bindings[i];
    load_profiles();
    read_current_date();
    if (g_03be == 0)
        load_config();
    if (g_xms_present == 0)
        fatal_error("XMS not detected.\nPlease use some XMS driver (write e.g. DEVICE=C:DOSHIMEM.SYS in CONFIG.SYS).\n");
    check_free_memory(350, 500);
    if ((signed char)detect_cpu_type() < 4) {
        if ((signed char)detect_cpu_type() < 3)
            fatal_error("Sorry, this game is far too slow with 286.\nBesides it uses 386 instructions.\n");
        else
            printf("Sorry, this game is very slow with 386.\nPlease use as few players as possible.\n");
        getch();
    }
    snd_init(15000);
    read_registration();

    if (g_03be == 0)
        parse_command_line(argc, argv);
    if (g_0583 == 0)
        g_0583 = select_language_menu();
    load_language(g_0583);
    strcpy(track_pattern, g_track_dir);
    strcat(track_pattern, "*.SS");
    g_track_count = scan_tracks(track_pattern);
    if (g_track_count < 1)
        fatal_error("No tracks in default directory. Run with -?");

    memset(g_profile_43bf, 0, sizeof(g_profile_43bf));
    install_critical_error_handler();
    kbd_install_handler();
    timer_set_rate(500);
    gfx_reset_mode(g_video_mode, 400);
    palette_fade(0, 0, 0, NULL);
    reset_players_race_state();
    load_fonts();
    help_init("SLICKS.000/HELP.TXT", g_font_main);
    if (g_03be == 0)
        show_start_screens();

    load_game_graphics();
    load_slicks_dat();
    load_samples();
    sort_track_names();
    shuffle_start_positions(1);
    memset(g_player_loaded_car, -1, sizeof(g_player_loaded_car));
    load_car_images();
    profiles_init_defaults();
    setup_race_players(0, 1);
    draw_loading_progress(100);
    tracklist_select_all();
    tracklist_shuffle();
    if (g_03be == 0)
        kbd_wait_key(500);
    palette_fade(100, 0, 5, g_cur_palette);
    for (i = 0; i < 4; i++) {
        if ((signed char)g_player_car[i] < 0 || (signed char)g_player_car[i] >= g_car_count)
            g_player_car[i] = 0;
    }

    /* main-menu background: picture + two tinted panels, saved to XMS */
    xms_put_image(1, 0, 0, 0, 0, 0, 0, g_x_visible_page_offs);
    sprite_alloc_table();
    tint_screen_rect(105, 72, 215, 174, 24, 24, 34, 20, g_palette_partii, g_x_visible_page_offs);
    tint_screen_rect(107, 74, 213, 172, 24, 24, 34, 40, g_palette_partii, g_x_visible_page_offs);
    font_set_color(palette_find_nearest(25, 25, 35, g_cur_palette), g_font_main, 0);
    g_447c = xms_save_screen_rect(0, 0, g_x_phys_pixel_width, g_x_phys_height);
    font_print(221, 109, "/", g_font_main, 1, g_x_visible_page_offs);
    g_font_shadow_color = palette_find_nearest(12, 12, 12, g_cur_palette);
    palette_fade(0, 100, 5, g_palette_partii);

    /* menu loop: result <0 = quit, 0 = new match, >0 = continue (loaded game / demo) */
    result = 0;
    while (result >= 0) {
        if ((signed char)g_03be < 1) {
            mainmenu_init();
            result = (signed char)mainmenu_loop();
        } else {
            strcpy(g_track_names, argv[3]);   /* demo/test mode: track given on the command line */
            setup_race_players(0, 0);
            g_playlist[0] = 0;
            g_settings.playlist_count = 1;
            result = 1;
        }
        if (result < 0)
            continue;
        apply_game_mode_rules();
        if (result == 0) {
            shuffle_start_positions(1);
            for (i = 0; i < 4; i++) {
                g_player_money[i] = g_rule_start_money;
                for (part = 0; part < 13; part++) {
                    g_player_upgrades[i][part] = 0;
                    if (g_rule_tuning == 0 && (g_part_flags[part] & 1))
                        g_player_upgrades[i][part] = 4;
                }
            }
        }
        if (g_settings.playlist_count > 0)
            setup_race_players(0, -1);
        for (; g_playlist_pos < g_settings.playlist_count; g_playlist_pos++)
            play_race(file_list_entry(g_track_names, g_playlist[g_playlist_pos]), g_playlist[g_playlist_pos]);
        g_playlist_pos = 0;
        palette_fade(0, 100, 3, g_palette_partii);
    }

    /* end pictures */
    delay_ms(100);
    memcpy(end_pcx, "/end1.pcx", sizeof(end_pcx));
    if (g_registered != 0)
        end_pcx[4] = '2';
    key = show_end_picture(end_pcx, 1, 1);
    if (key == KEY_Y || key == KEY_F1)
        title_show_help();
    palette_fade(100, 0, 10, g_cur_palette);
    delay_ms(300);
    if (g_registered == 0) {
        if (show_end_picture("/webf_ord.pcx", 0, 0) != -1)
            palette_fade(100, 0, 10, g_cur_palette);
    }

    timer_set_rate(0);
    save_config();
    x_text_mode();

    /* text-mode exit screen faded in from black */
    for (i = 0; i < 64; i++) {
        vga_get_palette_entry((uchar)i, &r, &g, &b);
        saved_palette[i][0] = (signed char)r;
        saved_palette[i][1] = (signed char)g;
        saved_palette[i][2] = (signed char)b;
        vga_set_palette_entry((uchar)i, 0, 0, 0);
    }
    show_text_screen(g_registered != 0 ? "/slix_reg.bin" : "/slix_sw.bin", 0);
    for (step = 0; step <= 32; step++) {
        x_wait_vsync();
        vga_wait_retrace_end();
        for (color = 0; color < 64; color++) {
            vga_set_palette_entry((uchar)color,
                                  (uchar)((saved_palette[color][0] * step) >> 5),
                                  (uchar)((saved_palette[color][1] * step) >> 5),
                                  (uchar)((saved_palette[color][2] * step) >> 5));
        }
    }
    if (g_registered == 0) {
        if (g_country_code == COUNTRY_FINLAND) {
            kbd_wait_key(2000);
            print_exit_order_info();
        }
        kbd_wait_key(5000);
    }
    if (g_show_xms_usage)
        printf("Used XMS: %ukB\n", g_xms_store_size_kb);
    return 0;
}

/* 1413:bb5a - random number 0..n-1: Borland's random(n) macro, (long)rand() * n / 0x8000 */
int rnd(int n)
{
    return (int)((long)bc_rand() * n / 0x8000L);
}

/* 1413:bb7e - Borland randomize(): srand((unsigned)time(NULL)) */
void randomize_seed(void)
{
    bc_srand((uint)time(NULL));
}
