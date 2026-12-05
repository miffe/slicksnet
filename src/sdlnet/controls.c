/*
 * controls.c - joystick / keyboard input to the per-player control flags (segment 1413).
 */
#include "slicks.h"

/* ---- globals owned by this module ----------------------------------------------------- */
uchar g_068a = 3;                       /* DS:068a game-port joystick poll interval (in dt units) */
byte g_human_players[4];                /* DS:4453 player index of n-th human */

static i16 s_joy_poll_timer[4];         /* DS:0682 countdown to the next game-port read */
static signed char s_joy_prev_fire[4];  /* DS:629d previous fire input (stick y or button 2) */
static byte s_control_pressed[4][4];    /* DS:62a1 accel/brake/left/right newly pressed this frame */
static byte s_control_prev[4][4];       /* DS:62b1 previous accel/brake/left/right */

#define JOY_BUTTON_A    1
#define JOY_BUTTON_B    2
#define GAMEPORT_STICKS 2               /* sticks 0/1 = game port (slow, polled), 2+ = LPT */
#define PAD_STEER_THRESHOLD 35          /* sdlnet: left stick x beyond this steers */

/* sdlnet: a modern gamepad (any device slot the platform reports as one). Steering = left stick or
 * d-pad, accelerate = A or right trigger, brake = X or left trigger, fire = B or a shoulder button
 * (shown in the controller dialog). Read every frame (no game-port poll interval). */
static void gamepad_to_controls(signed char stick, volatile PlayerControls *ctl)
{
    PlatPad pad;
    unsigned b;

    plat_pad_read(stick, &pad);
    b = pad.buttons;
    ctl->left = ((b & PAD_LEFT) || pad.lx <= -PAD_STEER_THRESHOLD) ? 1 : 0;
    ctl->right = ((b & PAD_RIGHT) || pad.lx >= PAD_STEER_THRESHOLD) ? 1 : 0;
    if (ctl->left && ctl->right)                /* never a fake fire (left + right) */
        ctl->right = 0;
    ctl->accel = (b & (PAD_A | PAD_RT)) ? 1 : 0;
    ctl->brake = (b & (PAD_X | PAD_LT)) ? 1 : 0;
    ctl->fire = (b & (PAD_B | PAD_RB | PAD_LB)) ? 1 : 0;
}

/* 1413:00ae - read a human player's joystick into g_player_controls[player] and update edge flags.
   Firing is signalled by setting both left and right. */
static void joystick_to_controls(signed char player, signed char dt, volatile PlayerControls *ctl)
{
    signed char stick = (signed char)(g_joystick_device[player] - 1);
    signed char jx, jy;   /* g_joy_x/g_joy_y are signed -100..100 */
    byte buttons;

    if ((signed char)g_player_type[player] < 0 && stick >= 0) {
        if (plat_joy_kind(stick) == PLAT_JOY_GAMEPAD) {
            gamepad_to_controls(stick, ctl);
        } else if (stick < GAMEPORT_STICKS) {
            s_joy_poll_timer[player] -= dt;
            if (s_joy_poll_timer[player] < 1) {
                s_joy_poll_timer[player] = (signed char)g_068a;
                joystick_read(stick);
                jx = g_joy_x[stick];
                jy = g_joy_y[stick];
                buttons = g_joy_buttons[stick];
                ctl->left = 0;
                ctl->right = 0;
                if (jx < 0)
                    ctl->left = 1;
                else if (jx > 0)
                    ctl->right = 1;
                if (g_05ce == 0) {
                    /* buttons drive, pushing the stick forward fires */
                    ctl->brake = (buttons & JOY_BUTTON_B) ? 1 : 0;
                    ctl->accel = (buttons & JOY_BUTTON_A) ? 1 : 0;
                    if (jy < 0 && g_rule_weapons != 0 && s_joy_prev_fire[player] >= 0) {
                        ctl->left = 1;
                        ctl->right = 1;
                    }
                    s_joy_prev_fire[player] = jy;
                } else {
                    /* stick y drives, button A brakes, button B fires */
                    ctl->accel = 0;
                    ctl->brake = 0;
                    if (jy < 0)
                        ctl->accel = 1;
                    else if (jy > 0)
                        ctl->brake = 1;
                    if (g_rule_weapons != 0) {
                        if (buttons & JOY_BUTTON_A)
                            ctl->brake = 1;
                        if ((buttons & JOY_BUTTON_B) && s_joy_prev_fire[player] == 0) {
                            ctl->left = 1;
                            ctl->right = 1;
                        }
                    }
                    s_joy_prev_fire[player] = (signed char)(buttons & JOY_BUTTON_B);
                }
            }
        } else {
            joystick_read(stick);
            jx = g_joy_x[stick];
            jy = g_joy_y[stick];
            ctl->accel = 0;
            ctl->brake = 0;
            if (jy < 0)
                ctl->accel = 1;
            else if (jy > 0)
                ctl->brake = 1;
            ctl->left = 0;
            ctl->right = 0;
            if (jx < 0)
                ctl->left = 1;
            else if (jx > 0)
                ctl->right = 1;
            if (g_joy_buttons[stick] & JOY_BUTTON_A) {
                ctl->left = 1;
                ctl->right = 1;
            }
        }
    }
}

/* sdlnet: in a lockstep race the local joysticks feed g_net_local_ctl (sampled by netgame.c when it
 * builds a frame); g_player_controls of human slots then only comes from the frames */
void read_local_joystick(signed char player, signed char dt)
{
    joystick_to_controls(player, dt, &g_net_local_ctl[player]);
}

void read_player_joystick(signed char player, signed char dt)
{
    volatile PlayerControls *ctl = &g_player_controls[player];
    int i;

    if (!g_net_lockstep)
        joystick_to_controls(player, dt, ctl);

    /* key-press edges of accel/brake/left/right */
    for (i = 0; i < 4; i++) {
        byte cur = ((byte *)ctl)[i];
        s_control_pressed[player][i] = 0;
        if (cur != 0 && s_control_prev[player][i] == 0)
            s_control_pressed[player][i] = 1;
        s_control_prev[player][i] = cur;
    }
}

/* Called from the INT 9 handler (protected-mode handler via dosx_isr_install): keep it short. */
/* 1413:0ef8 - keyboard hook: map the last scancode (bit 7 = release) through the key bindings
   of the human players; a bound control becomes 0x80 while pressed, 0 when released */
void keyboard_to_controls(void)
{
    byte key = (byte)g_last_scancode & 0x7F;
    signed char human, control;

    for (human = 0; human < 4; human++) {
        for (control = 0; control < 5; control++) {
            if (((byte *)&g_key_bindings[human])[control] == key)
                ((byte *)(g_net_lockstep ? &g_net_local_ctl[(signed char)g_human_players[human]]
                                         : &g_player_controls[(signed char)g_human_players[human]]))[control] =
                    ((byte)g_last_scancode & 0x80) ^ 0x80;
        }
    }
}
