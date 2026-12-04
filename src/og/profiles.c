/*
 * profiles.c - player profiles (parallel 100-entry arrays), SLICKS.PLR loading,
 * race player setup and the players menu (segment 1fcc).
 */
#include "slicks.h"

#define PLR_MAGIC           0x97
#define BUILTIN_PROFILES    3       /* 0 = <NONE>, 1 = COMPUTER, 2 = DEFAULT */
#define PROFILE_CODE_BIAS   0x28
#define MIN_LEVEL           10
#define DEFAULT_LEVEL       100

/* ---- globals owned by this module ---- */
byte g_profile_colors[100][6] = {           /* DS:0159 two RGB (6-bit) car colours per profile */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0x14, 0x08, 0x2d, 0x28, 0x30, 0x3c},
    {0x20, 0x00, 0x00, 0x3f, 0x2d, 0x00}
};
int g_profile_count;                        /* DS:2f09 */
char g_profile_names[100][21];              /* DS:2f0b */
byte g_profile_flags[100];                  /* DS:373f */
byte g_profile_level[100];                  /* DS:37a3 */
byte g_profile_car[100];                    /* DS:3807 */
ProfileStats g_profile_stats[100];          /* DS:386b */
int g_car_count;                            /* DS:4512 number of car types (was g_4512, an int) */

/* 1fcc:13d5 - copy all profile data from slot src to slot dst */
void profile_copy(int dst, int src)
{
    int i;

    strcpy(g_profile_names[dst], g_profile_names[src]);
    strcpy(g_profile_code[dst], g_profile_code[src]);
    g_profile_43bf[dst] = g_profile_43bf[src];
    for (i = 0; i < 10; i++)
        ((int *)&g_profile_stats[dst])[i] = ((int *)&g_profile_stats[src])[i];
    for (i = 0; i < 6; i++)
        g_profile_colors[dst][i] = g_profile_colors[src][i];
    g_profile_flags[dst] = g_profile_flags[src];
    g_profile_car[dst] = g_profile_car[src];
}

/* 1fcc:1499 - next profile in direction dir that is shared or not used by any slot (index if none) */
int profile_find_next(int index, signed char dir)
{
    int p;
    char used;
    int slot;

    p = index;
    do {
        p += dir;
        if (p < 0 || p >= g_profile_count)
            return index;
        if (g_profile_flags[p] & PROFILE_SHARED)
            return p;
        used = 0;
        for (slot = 0; slot < 4; slot++)
            if (g_slot_profile[slot] == p)
                used = 1;
    } while (used);
    return p;
}

/* 1fcc:2f0d - set up the three built-in profiles */
void profiles_init_defaults(void)
{
    strcpy(g_profile_names[0], "<NONE>");
    strcpy(g_profile_names[1], "COMPUTER");
    g_profile_flags[0] = 7;
    g_profile_flags[1] = 7;
    g_profile_car[1] = (byte)(g_car_count + 1);     /* random car in every race */
    g_profile_level[1] = DEFAULT_LEVEL;
    strcpy(g_profile_names[2], "DEFAULT");
    g_profile_flags[2] = 6;
    g_profile_car[2] = (byte)g_car_count;           /* random car */
    g_profile_level[2] = DEFAULT_LEVEL;
}

/* 1fcc:393c - load the user profiles from SLICKS.PLR (after the 3 built-ins) */
void load_profiles(void)
{
    FILE *fp;
    int i;
    int j;

    g_profile_count = BUILTIN_PROFILES;
    fp = fopen("SLICKS.PLR", "rb");
    /* the original called fgetc/fclose on a NULL FILE* when the file is missing */
    if (fp != NULL) {
        if (fgetc(fp) == PLR_MAGIC) {
            g_profile_count += fread_word_be(fp);
            for (i = BUILTIN_PROFILES; i < g_profile_count; i++) {
                for (j = 0; j < 21; j++)
                    g_profile_names[i][j] = (char)fgetc(fp);
                for (j = 0; j < 9; j++)
                    ((int *)&g_profile_stats[i])[j] = fread_word_be(fp);
                fgetc(fp);
                g_profile_level[i] = (byte)fgetc(fp);
                for (j = 0; j < 9; j++)
                    g_profile_code[i][j] = (char)fgetc(fp) - PROFILE_CODE_BIAS;
                g_profile_car[i] = (byte)fgetc(fp);
                g_profile_flags[i] = (byte)fgetc(fp);
                for (j = 0; j < 6; j++)
                    g_profile_colors[i][j] = (byte)fgetc(fp);
            }
        }
        fclose(fp);
    }
    for (i = 0; i < g_profile_count; i++)
        if (g_profile_level[i] < MIN_LEVEL)
            g_profile_level[i] = DEFAULT_LEVEL;
}

/*
 * 1fcc:3ac0 - set up the 4 race players from the slot profiles: player type, colours, car
 * (car_mode 0 = keep current car, >0 = use profile car / random, <0 = random only for
 * "random in every track" profiles), load the car data, and build the human player table.
 */
void setup_race_players(char no_computer, signed char car_mode)
{
    int slot;
    int humans;
    int i;
    int profile;
    byte car;

    g_num_players = 0;
    humans = 0;
    for (slot = 0; slot < 4; slot++) {
        profile = g_slot_profile[slot];
        if (profile >= g_profile_count)
            profile = 0;
        g_player_type[slot] = 0;
        if (profile > 0) {
            g_player_type[slot] = -1;
            if (g_profile_flags[profile] & PROFILE_COMPUTER) {
                if (no_computer)
                    g_player_type[slot] = 0;
                else
                    g_player_type[slot] = 1;
            }
            car = g_profile_car[profile];
            for (i = 0; i < 6; i++)
                g_player_colors[slot][i] = g_profile_colors[profile][i];
            if ((int)car >= g_car_count) {
                /* random car: car_count = once, car_count+1 = in every track */
                if (car_mode > 0 || (car_mode < 0 && (int)car >= g_car_count + 1)) {
                    if (rnd(100) < 40)
                        g_player_car[slot] = 0;
                    else
                        g_player_car[slot] = (byte)rnd(g_car_count);
                }
            } else if (car_mode != 0 && (int)car < g_car_count) {
                g_player_car[slot] = car;
            } else if ((signed char)g_player_car[slot] >= g_car_count) {
                g_player_car[slot] = 0;
            }
            load_player_car(slot, g_player_car[slot]);
            g_num_players++;
        }
        g_slot_profile[slot] = profile;
        if ((signed char)g_player_type[slot] < 0) {
            g_human_players[humans] = (byte)slot;
            humans++;
        } else {
            for (i = humans; i < 4; i++)
                g_human_players[i] = (byte)slot;
        }
    }
}
