/*
 * plat_main.c - program entry point of the SDL port.
 *
 * SDL_main.h is required: on DOS it enables near-pointer access to conventional memory and on
 * Windows it provides WinMain. The game's own main() was renamed game_main().
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>

#define PLAT_IMPL
#include "plat.h"
#include "plat_int.h"

int game_main(int argc, char **argv);

int main(int argc, char **argv)
{
    plat_init(argc, argv);
    return game_main(argc, argv);
}
