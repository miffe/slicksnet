/* weapons.h - weapons, damage, explosions, wall hits (original segment 1413). */
#ifndef WEAPONS_H
#define WEAPONS_H

/* Weapon slots 0..7 = tuning parts 5..12 (ammo in g_player_upgrades[p][WEAPON_PART(w)]) */
#define WEAPON_MACHINE_GUN  0
#define WEAPON_SHOTGUN      1
#define WEAPON_RIFLE        2
#define WEAPON_MINE         3
#define WEAPON_BACK_GUN     4
#define WEAPON_MISSILE      5
#define WEAPON_FLAMER       6
#define WEAPON_TIME_BOMB    7
#define NUM_WEAPONS         8
#define WEAPON_PART(w)      ((w) + 5)

/* Read-only weapon property tables (original DS offsets; they lie inside globals.tsv ranges of
   other modules but are only used by race/ai/weapons). Indexed by weapon slot. */
extern const int         g_weapon_reload[NUM_WEAPONS];     /* DS:0097 frames between shots */
extern const signed char g_weapon_sprite_off[NUM_WEAPONS]; /* DS:00a7 sprite centre offset of the projectile */
extern const int         g_weapon_damage[NUM_WEAPONS];     /* DS:00af damage_player amount on a hit */
extern const signed char g_weapon_push[NUM_WEAPONS];       /* DS:00bf push factor on a hit (velocity * push / mass) */
extern const signed char g_weapon_shots[NUM_WEAPONS];      /* DS:00cf projectiles per shot */
extern const signed char g_weapon_spread[NUM_WEAPONS];     /* DS:00d7 random velocity spread */
extern const int         g_weapon_lifetime[NUM_WEAPONS];   /* DS:00df projectile lifetime (frames) */
extern const signed char g_weapon_ai_range[NUM_WEAPONS];   /* DS:00ef AI line-of-fire range (<0 = fires backwards) */
extern const signed char g_weapon_speed[NUM_WEAPONS];      /* DS:00f7 projectile speed (<0 = backwards) */
extern const signed char g_weapon_hit_mode[NUM_WEAPONS];   /* DS:00ff impact effect: 0 dust spark, 1 explosion, 2 bright spark */
extern const signed char g_weapon_muzzle[NUM_WEAPONS];     /* DS:0107 muzzle flash speed (0 = none) */
extern const signed char g_weapon_sample[NUM_WEAPONS];     /* DS:011f index into the sample table (DS:44e6) */
extern const signed char g_weapon_hit_sample[NUM_WEAPONS]; /* DS:0127 sample index played when a car is hit */

/* functions (original address) */
long apply_sign(long value); /* 1413:27d6 (long absolute value) */
void player_wall_hit_snap(int cell_x, int cell_y, char player); /* 1413:2899 */
char next_weapon_with_ammo(char player, char current); /* 1413:4a0a */
void damage_player(char player, long amount); /* 1413:4bf6 */
void spawn_explosion_sprites(int x, int y, char count); /* 1413:4ce4 */
void explosion_blast(int x, int y, long force, int damage); /* 1413:4d9d */

#endif
