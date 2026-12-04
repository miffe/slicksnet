/* startup.h - the original's Borland "#pragma startup" / "#pragma exit" routines. */
#ifndef STARTUP_H
#define STARTUP_H

/* Must be the first call in main(): runs the startup routines in the original's
 * priority order and registers the exit routines with atexit(). */
void game_startup(void);

void init_country_info(void);       /* 2f77:0001 (#pragma startup 65) */
void restore_bios_state(void);      /* 2e9f:0003 (#pragma exit 65) */

#endif
