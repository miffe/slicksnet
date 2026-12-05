/*
 * config.c - game settings: SLICKS.CFG / SLICKS.PLR save + SLICKS.CFG load, language selection,
 * game-mode rules, defaults, current date and command line parsing (segment 1fcc).
 */
#include "slicks.h"

#define CFG_MAGIC           0x0e    /* first byte of SLICKS.CFG */
#define PLR_MAGIC           0x97    /* first byte of SLICKS.PLR */
#define NUM_OPTIONS         13      /* GameOption values saved in SLICKS.CFG */
#define BUILTIN_PROFILES    3       /* profiles 0..2 are not saved */
#define PROFILE_CODE_BIAS   0x28    /* added to each profile code byte in SLICKS.PLR */
#define GAME_MODE_CUSTOM    4

/* game_mode preset rule bits (g_game_mode_rules) */
#define MODE_TUNING         0x01
#define MODE_WEAPONS        0x02
#define MODE_DAMAGE         0x08

/* ---- globals owned by this module ---- */
uchar g_012f;                               /* DS:012f set by "-ejvb" */
uint g_0130;                                /* DS:0130 set by "-wpns" */
i16 g_slot_profile[4] = {1, 1, 0, 0};       /* DS:03b1 */
uint g_0580 = 0x64;                         /* DS:0580 */
uchar g_0583 = 1;                           /* DS:0583 0 = language menu requested ("-l") */
char g_track_dir[60] = "";                  /* DS:0588 */
uint g_05c6 = 3;                            /* DS:05c6 */
uchar g_05ce;                               /* DS:05ce */
uchar g_065f = 1;                           /* DS:065f config dirty: save_config writes files only when set */
byte g_game_mode_rules[5] = {0, MODE_WEAPONS | MODE_DAMAGE, MODE_TUNING,
                             MODE_TUNING | MODE_WEAPONS | MODE_DAMAGE, 0};   /* DS:17a7 */
i16 g_rule_weapons;                         /* DS:2882 */
i16 g_rule_tuning;                          /* DS:2884 */
i16 g_rule_fuel;                            /* DS:2886 */
i16 g_rule_damage;                          /* DS:2888 */
i16 g_rule_car_collisions;                  /* DS:288a */
i16 g_rule_start_money;                     /* DS:288c */
i16 g_rule_race_money;                      /* DS:288e */
i16 g_rule_2892;                            /* DS:2892 */
i16 g_config_date;                          /* DS:2894 */
char g_profile_code[100][9];                /* DS:403b */
char *g_lang_strings[15];                   /* DS:449a language text table (load_language) */
i16 g_date_day;                             /* DS:4797 */
i16 g_date_month;                           /* DS:4799 */
i16 g_date_year;                            /* DS:479b */
PlayerControls g_key_bindings[4];           /* DS:4d3b */

/* 1fcc:26c5 - copy the whole main-menu settings block */
void copy_settings_block(GameSettings *dst, GameSettings *src)
{
    memcpy(dst, src, sizeof(GameSettings));
}

/* 1fcc:3212 - write SLICKS.CFG and SLICKS.PLR (only when the config is marked dirty) */
void save_config(void)
{
    FILE *fp;
    i16 i;
    i16 j;

    if (!g_065f)
        return;
    g_065f = 0;

    fp = fopen("SLICKS.CFG", "wb");
    if (fp != NULL) {
        fputc(CFG_MAGIC, fp);
        fputc(bios_date_checksum(), fp);
        fputc(g_0583, fp);
        fwrite_word_be(g_config_date, fp);
        fwrite_word_be(g_0580, fp);
        fwrite_word_be(g_05c6, fp);
        for (i = 0; i < 4 * (int)sizeof(PlayerControls); i++)
            fputc(((byte *)g_key_bindings)[i], fp);
        for (i = 0; i < NUM_OPTIONS; i++)
            fwrite_word_be((&g_settings.sound_volume)[i].value, fp);
        for (i = 0; i < 4; i++) {
            fwrite_word_be(g_slot_profile[i], fp);
            fputc((char)g_joystick_device[i], fp);
        }
        fputc((char)g_05ce, fp);
        fputc(g_joy_dead_zone[0], fp);
        fwrite_word_be(g_joy_center_x[0], fp);
        fwrite_word_be(g_joy_center_y[0], fp);
        fputc(g_joy_dead_zone[1], fp);
        fwrite_word_be(g_joy_center_x[1], fp);
        fwrite_word_be(g_joy_center_y[1], fp);
        for (i = 0; i < (int)sizeof(g_track_dir); i++)
            fputc(g_track_dir[i], fp);
        fclose(fp);         /* the original also called fclose(NULL) when fopen failed */
    }

    fp = fopen("SLICKS.PLR", "wb");
    if (fp != NULL) {
        fputc(PLR_MAGIC, fp);
        fwrite_word_be(g_profile_count - BUILTIN_PROFILES, fp);
        for (i = BUILTIN_PROFILES; i < g_profile_count; i++) {
            for (j = 0; j < 21; j++)
                fputc(g_profile_names[i][j], fp);
            for (j = 0; j < 9; j++)
                fwrite_word_be(((i16 *)&g_profile_stats[i])[j], fp);
            fputc(0, fp);
            fputc(g_profile_level[i], fp);
            for (j = 0; j < 9; j++)
                fputc(g_profile_code[i][j] + PROFILE_CODE_BIAS, fp);
            fputc((char)g_profile_car[i], fp);
            fputc((char)g_profile_flags[i], fp);
            for (j = 0; j < 6; j++)
                fputc(g_profile_colors[i][j], fp);
        }
        fclose(fp);
    }
}

/* 1fcc:352f - read SLICKS.CFG (ignored unless magic and BIOS-date checksum match) */
void load_config(void)
{
    FILE *fp;
    i16 i;
    char checksum;

    g_joy_dead_zone[0] = 30;
    g_config_date = (i16)(g_date_day + g_date_month * 31 + g_date_year * 372);  /* 16-bit wrap */
    fp = fopen("SLICKS.CFG", "rb");
    if (fp != NULL) {
        if (fgetc(fp) == CFG_MAGIC) {
            checksum = (char)fgetc(fp);
            if (checksum == (char)bios_date_checksum()) {
                g_0583 = (uchar)fgetc(fp);
                g_config_date = fread_word_be(fp);
                g_0580 = fread_word_be(fp);
                g_05c6 = fread_word_be(fp);
                for (i = 0; i < 4 * (int)sizeof(PlayerControls); i++)
                    ((byte *)g_key_bindings)[i] = (byte)fgetc(fp);
                for (i = 0; i < NUM_OPTIONS; i++)
                    (&g_settings.sound_volume)[i].value = fread_word_be(fp);
                for (i = 0; i < 4; i++) {
                    g_slot_profile[i] = fread_word_be(fp);
                    g_joystick_device[i] = (byte)fgetc(fp);
                    if (g_joystick_device[i] > 4)   /* sdlnet: 4 pad slots (PAD_SLOTS) */
                        g_joystick_device[i] = 0;
                }
                g_05ce = (uchar)fgetc(fp);
                g_joy_dead_zone[0] = fgetc(fp);
                g_joy_center_x[0] = fread_word_be(fp);
                g_joy_center_y[0] = fread_word_be(fp);
                g_joy_dead_zone[1] = fgetc(fp);
                g_joy_center_x[1] = fread_word_be(fp);
                g_joy_center_y[1] = fread_word_be(fp);
                for (i = 0; i < (int)sizeof(g_track_dir); i++)
                    g_track_dir[i] = (char)fgetc(fp);
            }
        }
        fclose(fp);
    }
    /* the second joystick always uses the first one's dead zone */
    g_joy_dead_zone[1] = g_joy_dead_zone[0];
    snd_set_master_volume((byte)g_settings.sound_volume.value);
}

/* 1fcc:3700 - load language text file /langN.txt into g_lang_strings (fatal on error) */
void load_language(char lang)
{
    char name[11];

    strcpy(name, "/lang_.txt");
    name[5] = lang + '0';
    if ((char)load_language_file(name, g_lang_strings, 15) != 0)
        fatal_error(name);
}

/* 1fcc:3c28 - set the rule globals from the selected game mode (preset or custom) */
void apply_game_mode_rules(void)
{
    if (g_settings.game_mode.value == GAME_MODE_CUSTOM) {
        g_rule_tuning = g_settings.tuning.value;
        g_rule_weapons = g_settings.weapons.value;
        if (g_settings.fuel.value < 6)
            g_rule_fuel = 0;
        else
            g_rule_fuel = g_settings.fuel.value;
        g_rule_damage = g_settings.damage.value;
        g_rule_start_money = g_settings.start_money.value;
        g_rule_place_money = g_settings.place_money.value;
        g_rule_race_money = g_settings.race_money.value;
        g_rule_car_collisions = g_settings.car_collisions.value;
        g_rule_2892 = g_settings.rule_12.value;
    } else {
        g_rule_tuning = (char)g_game_mode_rules[g_settings.game_mode.value] & MODE_TUNING;
        g_rule_weapons = (char)g_game_mode_rules[g_settings.game_mode.value] & MODE_WEAPONS;
        g_rule_fuel = 0;
        /* bit 3 (=8) * 12 -> 96 % damage */
        g_rule_damage = ((char)g_game_mode_rules[g_settings.game_mode.value] & MODE_DAMAGE) * 12;
        g_rule_start_money = 200;
        g_rule_place_money = 20;
        g_rule_race_money = 50;
        g_rule_car_collisions = 1;
        g_rule_2892 = 0;
    }
}

/* 1fcc:3cc3 - defaults before SLICKS.CFG is read */
void init_default_settings(void)
{
    i16 i;

    g_settings.sound_volume.value = 0;
    snd_set_master_volume(0);
    g_settings.laps.value = 999;
    g_settings.playlist_count = 1;
    g_03be = 1;
    g_065f = 0;
    g_0583 = 1;
    g_rule_weapons = 0;
    g_rule_tuning = 0;
    g_rule_damage = 0;
    g_rule_fuel = 0;
    for (i = 0; i < 4; i++)
        g_slot_profile[i] = 1;
}

/* 1fcc:3d14 - text-mode language chooser listing /lang1.txt.. first lines; returns 1-based choice */
char select_language_menu(void)
{
    char line[40];
    char name[11];
    FILE *fp;
    char sel;
    char done;
    char count;
    char top;
    char i;
    char key;

    textattr(7);
    puts("\nChoose language: (\x18\x19,ENTER)");
    fflush(stdout);     /* conio below writes directly */
    top = (char)wherey();
    count = 0;
    done = 0;
    while (!done) {
        strcpy(name, "/lang_.txt");
        name[5] = count + '1';
        fp = res_fopen(name);
        if (fp == NULL) {
            done = 1;
        } else {
            fgets(line, 40, fp);
            fclose(fp);
            putch(' ');
            cputs(line);
            count++;
        }
    }
    if (count == 0)
        return 1;

    sel = 0;
    done = 0;
    while (!done) {
        for (i = 0; i < count; i++) {
            gotoxy(1, top + i);
            putch(i == sel ? 0x10 : ' ');
        }
        gotoxy(1, top + sel);
        key = (char)getch();
        if (key == 'H' && sel > 0)              /* cursor up (after 0 prefix) */
            sel--;
        if (key == 'P' && sel < count - 1)      /* cursor down */
            sel++;
        if (key == '\r' || key == 0x1b || key == ' ')
            done = 1;
    }
    clrscr();
    return sel + 1;
}

/* 1fcc:3ed6 - read today's date; the day is cleared if the clock says before 1997 */
void read_current_date(void)
{
    struct date d;

    getdate(&d);
    g_date_day = d.da_day;
    g_date_month = d.da_mon;
    g_date_year = d.da_year;
    if (d.da_year < 1997)
        g_date_day = 0;
}

/* 1fcc:3f0b - command line: options -?,-a<n>,-d<n>,-D,-l,-s<rate>,-b,-ejvb,-wpns; anything else = track path */
void parse_command_line(i16 argc, char **argv)
{
    i16 i;
    i16 port;

    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-' || argv[i][0] == '/') {
            switch (argv[i][1]) {
            case 'A':
            case 'a':           /* LPT joystick port 1..3 */
                port = argv[i][2] - '0';
                if (port > 0 && port <= 3)
                    g_lpt_joy_port = (byte)port;
                break;
            case 'D':
                g_05c4 = 1;
                break;
            case 'd':
                g_show_xms_usage = 1;
                g_video_mode = (uchar)parse_int(argv[i] + 2);
                break;
            case 'b':
                g_1df2 = 1;
                break;
            case 'L':
            case 'l':           /* force the language menu */
                g_0583 = 0;
                g_065f = 1;
                break;
            case 'S':
            case 's':           /* SB mixing rate */
                snd_init(parse_int(argv[i] + 2));
                break;
            case '?':
                printf("\n -?     This Help\n <x>    Path of tracks\n -l     Change language\n"
                       " -a<x>  LPTC port\n -s<x>  SB mixing rate (default:8000hz)\n");
                exit(0);
            }
            if (strcmp(argv[i], "-ejvb") == 0)
                g_012f = 1;
            if (strcmp(argv[i], "-wpns") == 0)
                g_0130 = 1;
        } else {
            strcpy(g_track_dir, argv[i]);
            if (g_track_dir[strlen(g_track_dir) - 1] != '\\')
                strcat(g_track_dir, "\\");
            g_065f = 1;
        }
    }
}

/* 1fcc:599b - atoi via atol (truncated to i16) */
i16 parse_int(char *s)
{
    return (i16)atol(s);
}

/* ------------------------------------------------------------------------------------------
 * Options menu and controller setup (1fcc:1cb6, 1fcc:52eb - not in the Ghidra function list)
 * ------------------------------------------------------------------------------------------ */

#define NUM_MENU_OPTIONS    16      /* 13 GameOptions + CONTROLLERS, CLEAR TOP10s, EXIT */
#define OPT_CONTROLLERS     13
#define OPT_CLEAR_TOP10     14
#define OPT_EXIT            15
#define OPT_GAME_MODE       3
#define OPT_TYPE_GREYED     0x02    /* GameOption.type: greyed out unless custom game mode */
#define OPT_TYPE_OFF_AT_0   0x04    /* GameOption.type: value 0 shown as OFF */
#define REDRAW_ALL          (-1)
#define REDRAW_VALUES       0x6f
#define REDRAW_NONE         0x7b

#define KEY_ESC     0x01
#define KEY_ENTER   0x1c
#define KEY_CTRL    0x1d
#define KEY_SPACE   0x39
#define KEY_F1      0x3b
#define KEY_F9      0x43
#define KEY_F10     0x44
#define KEY_HOME    0x47
#define KEY_UP      0x48
#define KEY_PGUP    0x49
#define KEY_LEFT    0x4b
#define KEY_RIGHT   0x4d
#define KEY_END     0x4f
#define KEY_DOWN    0x50
#define KEY_PGDN    0x51
#define KEY_Y       0x15
#define KEY_J       0x24
#define KEY_K       0x25

#define NUM_KEY_NAMES       69

/* GameOption.min is really {byte ?; signed char min}: the menu only uses the high byte */
#define OPTION_MIN(o)       ((i16)((signed char *)&(o)->min)[1])

/* DS:14b6 option names */
static char s_option_names[NUM_MENU_OPTIONS][15] = {
    "SOUNDS", "BG SOUNDS", "LAPS", "PLAY MODE", "MONEY(START)", "+MONEY/TRACK", "+MONEY /POS",
    "WEAPONS", "TUNING", "FUEL (SECS)", "DAMAGE%", "COLLISIONS", "CHANGE CAR", "CONTROLLERS",
    "CLEAR TOP10s", "EXIT"
};
/* DS:15ab game mode names (12 bytes each) */
static char s_game_mode_names[5][12] = { "CLASSIC", "WEAPONS", "TUNING", "TUNE+WPNS", "CUSTOM" };

/* DS:03bf scancodes with a printable name (index 0 = none), DS:0404 their names */
static const byte s_key_scancodes[NUM_KEY_NAMES] = {
    0, 41, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 43, 86, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53,
    75, 77, 80, 72, 15, 54, 57, 28, 29, 56, 82, 83, 79, 71, 73, 81, 27, 13, 76, 58, 42
};
static char s_key_names[NUM_KEY_NAMES][5] = {
    " ", "\xab", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "+", "<-", "Q", "W", "E", "R",
    "T", "Y", "U", "I", "O", "P", "\x8f", "A", "S", "D", "F", "G", "H", "J", "K", "L", "\x99",
    "\x8e", "'", "<", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "-", "\x11", "\x10", "\x1f",
    "\x1e", "TAB", ">SFT", "SPC", "ENT", "CTRL", "ALT", "INS", "DEL", "END", "HOME", "PGUP",
    "PGDN", "^", "'", "[5]", "CAPS", "<SFT"
};
/* DS:064b default key bindings (accel, brake, left, right, fire) for players 1-4 */
static const PlayerControls s_default_keys[4] = {
    {0x3a, 0x2a, 0x2c, 0x2d, 0x1d}, {0x47, 0x4b, 0x52, 0x1c, 0x4f},
    {0x0b, 0x18, 0x28, 0x2b, 0x19}, {0x15, 0x23, 0x30, 0x31, 0x24}
};

/* 1413:4239 (not in the function list; only used here) - index of scancode in the key name
 * table, 0 if it has no name */
static i16 key_name_index(i16 scancode)
{
    i16 i;

    for (i = 0; i < NUM_KEY_NAMES; i++)
        if ((char)s_key_scancodes[i] == scancode)
            return i;
    return 0;
}

/* 1413:0885 (not in the function list; only used here) - recalibrate both joysticks */
static void joystick_recenter(void)
{
    g_joy_center_x[0] = 0;
    g_joy_center_x[1] = 0;
    joystick_read(0);
    joystick_read(1);
}

/* 1413:0e35 (not in the function list; only used here) - after confirmation, clear the TOP10
 * of every track file */
static void clear_all_top10s(void)
{
    char path[80];
    i16 i;
    i16 j;

    for (i = 0; i < 11; i++)
        for (j = 0; j < (int)sizeof(Top10Entry); j++)
            ((char *)&g_top10[i])[j] = 0;
    g_top10_race_count = 0;
    if (message_popup("REALLY REMOVE TOP10 RECORDS? (Y/N)", 160, 100, g_font_main, 0) != KEY_Y)
        return;
    for (i = 0; i < g_track_count; i++) {
        strcpy(path, g_track_dir);
        strcat(path, file_list_entry(g_track_names, i));
        strcat(path, ".SS");
        top10_save(path);
    }
    message_popup("TOP10 RECORS REMOVED", 160, 100, g_font_main, 0);
}

/* ---- sdlnet: gamepad graphics for the controller dialog ------------------------------------------
 * Small pixel-art images drawn with x_put_pix: a gamepad icon for the device column and the buttons
 * that drive a gamepad player in the five control columns. '.' = transparent, other characters
 * select a colour from s_glyph_colors (looked up in the current palette before drawing). */

#define PAD_SLOTS 4                     /* devices 1..4 = gamepad/joystick slot 0..3 */

static const char *const s_art_gamepad[9] = {
    "..oooooooooo..",
    ".obbbbbbbbbbo.",
    "obbdbbbbbbybbo",
    "obdddbbbbxbrbo",
    "obbdbbbbbbgbbo",
    "obbbbboobbbbbo",
    "obbbbo..obbbbo",
    ".obbo....obbo.",
    "..oo......oo..",
};
static const char *const s_art_disc[7] = {
    "..ccc..", ".ccccc.", "ccccccc", "ccccccc", "ccccccc", ".ccccc.", "..ccc..",
};
static const char *const s_art_trigger[7] = {     /* LT/RT: rounded top */
    "..ttttt..", ".ttttttt.", "ttttttttt", "ttttttttt", "ttttttttt", "ttttttttt", "ttttttttt",
};
static const char *const s_art_bumper[7] = {      /* LB/RB: flat */
    ".ttttttt.", "ttttttttt", "ttttttttt", "ttttttttt", "ttttttttt", "ttttttttt", ".ttttttt.",
};
static const char *const s_art_dpad[2][7] = {     /* d-pad: arrow left / right */
    { ".ddddd.", "dddhddd", "ddhhddd", "dhhhhhd", "ddhhddd", "dddhddd", ".ddddd." },
    { ".ddddd.", "dddhddd", "dddhhdd", "dhhhhhd", "dddhhdd", "dddhddd", ".ddddd." },
};
static const char *const s_art_stick[2][7] = {    /* thumb stick pushed left / right */
    { "..ooo..", ".obbbo.", "oddbbbo", "odddbbo", "oddbbbo", ".obbbo.", "..ooo.." },
    { "..ooo..", ".obbbo.", "obbbddo", "obbdddo", "obbbddo", ".obbbo.", "..ooo.." },
};
/* 3x5 letters for the button labels */
static const struct { char c; const char *rows[5]; } s_glyph_letters[] = {
    {'A', {".#.", "#.#", "###", "#.#", "#.#"}},
    {'B', {"##.", "#.#", "##.", "#.#", "##."}},
    {'X', {"#.#", "#.#", ".#.", "#.#", "#.#"}},
    {'L', {"#..", "#..", "#..", "#..", "###"}},
    {'R', {"##.", "#.#", "##.", "#.#", "#.#"}},
    {'T', {"###", ".#.", ".#.", ".#.", ".#."}},
};

static byte s_glyph_colors[128];

/* palette colour nearest to r,g,b (0..63); returns 0 if the palette has nothing close (the menu
 * palettes have hardly any greens or bright yellows) */
static char glyph_color(char c, char r, char g, char b)
{
    uchar i = palette_find_nearest(r, g, b, g_cur_palette);
    const uchar *pal = g_cur_palette + i * 3;

    s_glyph_colors[(int)c] = i;
    return (char)(abs(pal[0] - r) + abs(pal[1] - g) + abs(pal[2] - b) <= 20);
}

static void glyph_art(i16 x, i16 y, const char *const *rows, i16 n)
{
    i16 i, j;

    for (i = 0; i < n; i++)
        for (j = 0; rows[i][j]; j++)
            if (rows[i][j] != '.')
                x_put_pix(x + j, y + i, s_glyph_colors[(int)rows[i][j] & 0x7f], g_x_visible_page_offs);
}

static void glyph_letter(i16 x, i16 y, char c, byte color)
{
    size_t k;
    i16 i, j;

    for (k = 0; k < sizeof s_glyph_letters / sizeof s_glyph_letters[0]; k++) {
        if (s_glyph_letters[k].c != c)
            continue;
        for (i = 0; i < 5; i++)
            for (j = 0; j < 3; j++)
                if (s_glyph_letters[k].rows[i][j] == '#')
                    x_put_pix(x + j, y + i, color, g_x_visible_page_offs);
    }
}

/* face button: coloured disc with a white letter, or a light disc with a dark letter if the
 * palette lacks the colour */
static void glyph_button(i16 x, i16 y, char letter, char r, char g, char b)
{
    char ok = glyph_color('c', r, g, b);

    if (!ok)
        glyph_color('c', 52, 52, 52);
    glyph_art(x, y, s_art_disc, 7);
    glyph_letter(x + 2, y + 1, letter,
                 ok ? palette_find_nearest(63, 63, 63, g_cur_palette) : palette_find_nearest(5, 5, 5, g_cur_palette));
}

/* shoulder button / trigger: grey shape with two letters (e.g. "RT") */
static void glyph_shoulder(i16 x, i16 y, const char *label, char trigger)
{
    glyph_color('t', 22, 22, 26);
    glyph_art(x, y, trigger ? s_art_trigger : s_art_bumper, 7);
    glyph_letter(x + 1, y + 1, label[0], palette_find_nearest(58, 58, 58, g_cur_palette));
    glyph_letter(x + 5, y + 1, label[1], palette_find_nearest(58, 58, 58, g_cur_palette));
}

/* the device icon of a gamepad slot; dimmed when nothing is connected there */
static void glyph_gamepad(i16 x, i16 y, char connected)
{
    char k = (char)(connected ? 0 : 1);

    glyph_color('o', 8, 8, 10);
    glyph_color('b', (char)(k ? 26 : 44), (char)(k ? 26 : 44), (char)(k ? 30 : 48));
    glyph_color('d', 14, 14, 16);
    glyph_color('g', (char)(k ? 30 : 10), (char)(k ? 30 : 50), (char)(k ? 30 : 10));
    glyph_color('r', (char)(k ? 30 : 58), (char)(k ? 30 : 12), (char)(k ? 30 : 12));
    glyph_color('x', (char)(k ? 30 : 12), (char)(k ? 30 : 25), (char)(k ? 30 : 60));
    glyph_color('y', (char)(k ? 30 : 60), (char)(k ? 30 : 55), (char)(k ? 30 : 10));
    glyph_art(x, y, s_art_gamepad, 9);
}

/* what drives control 'k' (accel, brake, left, right, fire) of a gamepad player, centred on cx */
static void glyph_pad_control(i16 cx, i16 y, char k)
{
    switch (k) {
    case 0:                                     /* accelerate: A / RT */
        glyph_button(cx - 9, y, 'A', 10, 46, 10);
        glyph_shoulder(cx, y, "RT", 1);
        break;
    case 1:                                     /* brake: X / LT */
        glyph_button(cx - 9, y, 'X', 12, 25, 60);
        glyph_shoulder(cx, y, "LT", 1);
        break;
    case 2:                                     /* steer: d-pad / left stick */
    case 3:
        glyph_color('o', 30, 30, 34);           /* stick ring */
        glyph_color('d', 8, 8, 10);             /* d-pad tile, thumb */
        glyph_color('b', 52, 52, 56);           /* stick face */
        glyph_color('h', 63, 63, 63);
        glyph_art(cx - 9, y, s_art_dpad[k - 2], 7);
        glyph_art(cx + 2, y, s_art_stick[k - 2], 7);
        break;
    case 4:                                     /* fire: B / RB (or LB) */
        glyph_button(cx - 9, y, 'B', 56, 12, 12);
        glyph_shoulder(cx, y, "RB", 0);
        break;
    }
}

/* 1fcc:52eb (not in the function list; called from the options menu and the in-game popup
 * menu 1413:46aa) - controller setup at x,y: device per player (keyboard / joystick n),
 * the five key bindings, DEFAULTS and >> (exit) */
void keys_config_dialog(i16 x, i16 y)
{
    char image_name[13];
    byte *background;
    Image16 *img;
    i16 saved_slot;
    byte old_font3;
    byte old_main;
    char row;
    char col;
    char done;
    char redraw;
    char i;
    char k;
    char dev;
    char kind;
    char pads[PAD_SLOTS];
    i16 yy;
    i16 key;
    i16 p;

    background = malloc(17090);
    if (background == NULL)
        return;
    saved_slot = xms_save_screen_rect(x, y - 2, 200, 84);
    old_font3 = font_set_color(palette_find_nearest(50, 50, 40, g_cur_palette), g_font_3, 0);
    old_main = font_set_color(1, g_font_main, 0);
    tint_screen_rect(x, y, x + 200, y + 80, 45, 10, 45, 75, g_cur_palette, g_x_visible_page_offs);
    for (i = 0; i < 5; i++) {
        strcpy(image_name, "/keys_m?.@16");
        image_name[7] = (char)(i + '1');
        img = load_image16(image_name, 2);
        put_image16(x + i * 28 + 55, y + 6, img, g_x_visible_page_offs);
        free(img);
    }
    for (i = 0; i < 4; i++)
        font_print_int(x + 10, y + i * 12 + 15, i + 1, g_font_3, 1, g_x_visible_page_offs);
    x_get_pbm(x, y, 200, 80, background, g_x_visible_page_offs);
    g_last_scancode = 0x80;
    row = 0;
    col = 0;
    done = 0;
    redraw = REDRAW_ALL;
    for (p = 0; p < PAD_SLOTS; p++)
        pads[p] = (char)plat_joy_kind(p);

    while (!done) {
        if (row >= 4 && col > 1)
            col = 1;
        if (redraw != REDRAW_VALUES) {
            yy = y + 16;
            for (i = 0; i < 5; i++, yy += 12) {
                font_set_color(palette_find_nearest(55, 55, 50, g_cur_palette), g_font_main, 0);
                if (redraw != i && redraw >= 0)
                    continue;
                x_put_pbm_region(x, y, 0, i * 12 + 15, 200, 12, background, g_x_visible_page_offs);
                if (i < 4) {
                    if (i == row)
                        draw_bevel_panel(x + col * 28 + 19, yy, 35, 10, 50, 10, 10,
                                         g_x_visible_page_offs);
                    /* device icon: 0 keyboard, 1..4 gamepad/joystick slot n-1 (sdlnet: the
                     * original had 1..2 game-port joysticks and >2 LPT joysticks) */
                    dev = (char)g_joystick_device[(int)i];
                    kind = dev > 0 ? (char)plat_joy_kind(dev - 1) : PLAT_JOY_NONE;
                    if (dev == 0)
                        x_put_masked_pbm(x + 29, yy, g_sprites_062b[0], g_x_visible_page_offs);
                    else if (kind == PLAT_JOY_JOYSTICK)
                        x_put_masked_pbm(x + 29, yy, g_sprites_062b[1], g_x_visible_page_offs);
                    else
                        glyph_gamepad(x + 26, yy + 1, (char)(kind != PLAT_JOY_NONE));
                    if (dev != 0)
                        font_print_int(x + 45, yy + 1, dev, g_font_main, 1, g_x_visible_page_offs);
                    if (dev != 0 && kind != PLAT_JOY_JOYSTICK) {
                        /* gamepad (or an empty slot, most likely a gamepad later): its buttons */
                        for (k = 0; k < 5; k++)
                            glyph_pad_control(x + k * 28 + 64, yy + 2, k);
                        continue;
                    }
                    if (g_joystick_device[(int)i] != 0)
                        font_set_color(palette_find_nearest(38, 38, 38, g_cur_palette), g_font_main, 0);
                    for (k = 0; k < 5; k++) {
                        key = ((byte *)&g_key_bindings[(int)i])[(int)k];
                        if (key != 0)
                            font_print(x + k * 28 + 64, yy + 2, s_key_names[key_name_index(key)],
                                       g_font_main, 1, g_x_visible_page_offs);
                    }
                } else {
                    if (i == row)
                        draw_bevel_panel(x + col * 80 + 19, yy, 60, 10, 50, 10, 10,
                                         g_x_visible_page_offs);
                    font_print(x + 50, yy + 2, "DEFAULTS", g_font_main, 1, g_x_visible_page_offs);
                    font_print(x + 130, yy + 2, ">>", g_font_main, 1, g_x_visible_page_offs);
                }
            }
            redraw = REDRAW_VALUES;
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        /* sdlnet: redraw the rows when a gamepad is connected or removed */
        for (p = 0; p < PAD_SLOTS; p++) {
            kind = (char)plat_joy_kind(p);
            if (kind != pads[p] && redraw == REDRAW_VALUES)
                redraw = REDRAW_ALL;
            pads[p] = kind;
        }

        key = kbd_get_key(2);
        switch (key) {
        case KEY_ESC:
        case KEY_F9:
        case KEY_F10:
            done = 1;
            break;
        case KEY_UP:
            if (row > 0) {
                row--;
                redraw = REDRAW_ALL;
            }
            break;
        case KEY_DOWN:
            if (row < 4) {
                row++;
                redraw = REDRAW_ALL;
            }
            break;
        case KEY_LEFT:
            if (col > 0) {
                col--;
                redraw = row;
            }
            break;
        case KEY_RIGHT:
            if (col < 5) {
                col++;
                redraw = row;
            }
            break;
        case KEY_ENTER:
        case KEY_CTRL:
        case KEY_SPACE:
            redraw = row;
            if (row >= 4) {
                if (col == 0) {
                    for (p = 0; p < 4; p++)
                        g_key_bindings[p] = s_default_keys[p];
                    redraw = REDRAW_ALL;
                } else {
                    done = 1;
                }
            } else if (col == 0) {
                /* cycle the input device (SPACE backwards) */
                if (key == KEY_SPACE)
                    g_joystick_device[(int)row]--;
                else
                    g_joystick_device[(int)row]++;
                if ((char)g_joystick_device[(int)row] < 0)
                    g_joystick_device[(int)row] = PAD_SLOTS;
                if ((char)g_joystick_device[(int)row] > PAD_SLOTS)
                    g_joystick_device[(int)row] = 0;
            } else if (g_joystick_device[(int)row] != 0 &&
                       plat_joy_kind(g_joystick_device[(int)row] - 1) != PLAT_JOY_JOYSTICK) {
                /* sdlnet: a gamepad's buttons are fixed (shown in the row) */
            } else {
                font_print(x + (col - 1) * 28 + 64, y + row * 12 + 17, "???", g_font_3, 1,
                           g_x_visible_page_offs);
                key = kbd_wait_key(0);
                if (key_name_index(key) != 0)
                    ((byte *)&g_key_bindings[(int)row])[col - 1] = (byte)key;
            }
            break;
        }
    }
    joystick_recenter();
    g_last_scancode = 0x80;
    xms_put_image(saved_slot, x, y - 2, 0, 0, 0, 0, g_x_visible_page_offs);
    xms_free_slots_from(saved_slot);
    free(background);
    font_set_color(old_main, g_font_main, 0);
    font_set_color(old_font3, g_font_3, 0);
}

/* 1fcc:1cb6 (not in the function list) - the OPTIONS menu: the 13 game options with value
 * bars, CONTROLLERS, CLEAR TOP10s and EXIT */
char options_menu(void)
{
    uchar remap[256];
    char on_off[2][4];
    byte color_on;
    byte color_off;
    byte color_bar;
    char sel;
    char redraw;
    char done;
    char i;
    char delta;
    char width;
    i16 key;
    i16 y;
    i16 bar;
    GameOption *opt;

    color_on = palette_find_nearest(70, 70, 40, g_cur_palette);
    color_off = palette_find_nearest(30, 30, 30, g_cur_palette);
    font_set_color(palette_find_nearest(60, 60, 60, g_cur_palette), g_font_3, 0);
    tint_screen_rect(5, 30, 140, 200, 10, 10, 50, 66, g_cur_palette, g_x_visible_page_offs);
    font_print(75, 25, g_lang_strings[5], g_font_3, 1, g_x_visible_page_offs);
    build_tint_remap(g_palette_partii, remap, 30, 10, 30, 75);
    for (i = 0; i < NUM_OPTIONS; i++)
        if ((&g_settings.sound_volume)[(int)i].type != 0)
            remap_screen_rect(80, i * 10 + 40, 130, i * 10 + 48, remap, g_x_visible_page_offs);
    x_get_pbm(0, 0, 320, 200, g_track_height_map, g_x_visible_page_offs);
    color_bar = palette_find_nearest(50, 45, 20, g_cur_palette);
    sel = 0;
    redraw = REDRAW_ALL;
    done = 0;

    while (!done) {
        if (redraw != REDRAW_NONE) {
            for (i = 0; i < NUM_MENU_OPTIONS; i++) {
                if (redraw < 0 || i == redraw || i == redraw - 1) {
                    width = (char)font_text_width(s_option_names[(int)i], g_font_main, 0);
                    x_put_pbm_region(0, 0, 2, i * 10 + 38, 77, 11, g_track_height_map,
                                     g_x_visible_page_offs);
                    if (i == sel)
                        draw_bevel_panel(76 - width - 5, i * 10 + 38, width + 9, 9, 50, 10, 10,
                                         g_x_visible_page_offs);
                    font_set_color(color_on, g_font_main, 0);
                    if (g_settings.game_mode.value < GAME_MODE_CUSTOM && i < NUM_OPTIONS &&
                        ((&g_settings.sound_volume)[(int)i].type & OPT_TYPE_GREYED))
                        font_set_color(color_off, g_font_main, 0);
                    font_print(77, i * 10 + 40, s_option_names[(int)i], g_font_main, 2,
                               g_x_visible_page_offs);
                }
                font_set_color(color_on, g_font_main, 0);
                if (i >= NUM_OPTIONS)
                    continue;
                opt = &(&g_settings.sound_volume)[(int)i];
                y = i * 10 + 40;
                bar = (i16)((i32)opt->value * 50 / opt->max) + 80;
                if (i == OPT_GAME_MODE) {
                    x_put_pbm_region(0, 0, 80, y, 70, 10, g_track_height_map, g_x_visible_page_offs);
                    font_print(82, y, s_game_mode_names[opt->value], g_font_main, 0,
                               g_x_visible_page_offs);
                } else {
                    x_put_pbm_region(0, 0, bar, y, 140 - bar, 10, g_track_height_map,
                                     g_x_visible_page_offs);
                    x_rect_fill_clipped(80, y, bar, y + 8, color_bar, g_x_visible_page_offs);
                    memcpy(on_off, "OFF\0ON\0", 8);
                    if (opt->max == 1 || (opt->value == 0 && (opt->type & OPT_TYPE_OFF_AT_0)))
                        font_print(107, y + 1, on_off[opt->value], g_font_main, 1,
                                   g_x_visible_page_offs);
                    else
                        font_print_int(107, y + 1, opt->value, g_font_main, 1, g_x_visible_page_offs);
                }
            }
            redraw = REDRAW_NONE;
        }

        plat_idle();                    /* port: emulated IRQs only run in plat_poll() */

        key = kbd_get_key(2);
        switch (key) {
        case KEY_F1:
            help_show("options");
            break;
        case KEY_ESC:
        case KEY_F10:
            done = 1;
            break;
        case KEY_UP:
            if (sel > 0) {
                redraw = sel;
                sel--;
            }
            break;
        case KEY_DOWN:
            if (sel < NUM_MENU_OPTIONS - 1) {
                sel++;
                redraw = sel;
            }
            break;
        case KEY_ENTER:
        case KEY_CTRL:
        case KEY_SPACE:
        case KEY_HOME:
        case KEY_PGUP:
        case KEY_LEFT:
        case KEY_RIGHT:
        case KEY_END:
        case KEY_PGDN:
            g_065f = 1;
            redraw = REDRAW_VALUES;
            if (sel == OPT_GAME_MODE)
                redraw = REDRAW_ALL;    /* greying of the custom options changes */
            delta = 0;
            if (key == KEY_RIGHT)
                delta = (char)(&g_settings.sound_volume)[(int)sel].step;
            if (key == KEY_LEFT)
                delta = (char)-(char)(&g_settings.sound_volume)[(int)sel].step;
            if (sel == OPT_CLEAR_TOP10 && delta == 0)
                clear_all_top10s();
            if (sel == OPT_EXIT) {
                if (delta == 0)
                    done = 1;
                break;
            }
            if (sel == OPT_CONTROLLERS && delta == 0) {
                keys_config_dialog(100, 80);
                break;
            }
            /* the original also "adjusted" the non-existent options 13/14 here, writing into
             * the option name table that follows g_settings (see notes) */
            if (sel >= NUM_OPTIONS)
                break;
            opt = &(&g_settings.sound_volume)[(int)sel];
            opt->value += delta;
            if (opt->value > opt->max)
                opt->value = opt->max;
            if (opt->value < OPTION_MIN(opt))
                opt->value = OPTION_MIN(opt);
            if (delta == 0)             /* ENTER toggles between min and max */
                opt->value = (opt->value == OPTION_MIN(opt)) ? opt->max : OPTION_MIN(opt);
            if (key == KEY_PGUP || key == KEY_HOME)
                opt->value = OPTION_MIN(opt);
            if (key == KEY_PGDN || key == KEY_END)
                opt->value = opt->max;
            break;
        }
    }
    palette_fade(100, 0, 1, g_cur_palette);
    snd_set_master_volume((byte)g_settings.sound_volume.value);
    return 0;
}
