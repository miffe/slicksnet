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
int g_slot_profile[4] = {1, 1, 0, 0};       /* DS:03b1 */
uint g_0580 = 0x64;                         /* DS:0580 */
uchar g_0583 = 1;                           /* DS:0583 0 = language menu requested ("-l") */
char g_track_dir[60] = "";                  /* DS:0588 */
uint g_05c6 = 3;                            /* DS:05c6 */
uchar g_05ce;                               /* DS:05ce */
uchar g_065f = 1;                           /* DS:065f config dirty: save_config writes files only when set */
byte g_game_mode_rules[5] = {0, MODE_WEAPONS | MODE_DAMAGE, MODE_TUNING,
                             MODE_TUNING | MODE_WEAPONS | MODE_DAMAGE, 0};   /* DS:17a7 */
int g_rule_weapons;                         /* DS:2882 */
int g_rule_tuning;                          /* DS:2884 */
int g_rule_fuel;                            /* DS:2886 */
int g_rule_damage;                          /* DS:2888 */
int g_rule_car_collisions;                  /* DS:288a */
int g_rule_start_money;                     /* DS:288c */
int g_rule_race_money;                      /* DS:288e */
int g_rule_2892;                            /* DS:2892 */
int g_config_date;                          /* DS:2894 */
char g_profile_code[100][9];                /* DS:403b */
char *g_lang_strings[15];                   /* DS:449a language text table (load_language) */
int g_date_day;                             /* DS:4797 */
int g_date_month;                           /* DS:4799 */
int g_date_year;                            /* DS:479b */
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
    int i;
    int j;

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
                fwrite_word_be(((int *)&g_profile_stats[i])[j], fp);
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
    int i;
    char checksum;

    g_joy_dead_zone[0] = 30;
    g_config_date = g_date_day + g_date_month * 31 + g_date_year * 372;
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
    int i;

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
void parse_command_line(int argc, char **argv)
{
    int i;
    int port;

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

/* 1fcc:599b - atoi via atol (truncated to int) */
int parse_int(char *s)
{
    return (int)atol(s);
}
