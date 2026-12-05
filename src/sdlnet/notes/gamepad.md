# Gamepads (sdlnet only)

`src/sdl` keeps the original joystick handling; the network port adds modern gamepads.

## Devices
- `g_joystick_device[player]`: 0 = keyboard, 1..4 = gamepad/joystick slot 0..3 (the original had
  1..2 game-port joysticks and >2 LPT joysticks; SLICKS.CFG values > 4 load as keyboard).
- `plat.c` keeps SDL devices in fixed slots (`s_joy[8]`, holes allowed): a device keeps its slot
  while connected and a new one takes the lowest free slot, so unplugging pad 1 doesn't move pad 2.
  `plat_joy_kind()` tells gamepads (SDL gamepad mapping) from plain joysticks.
- A **gamepad** player (`gamepad_to_controls` in controls.c, read every frame): steer = left stick
  (beyond 35 %) or d-pad, accelerate = A or RT, brake = X or LT, fire = B, RB or LB (sets
  `PlayerControls.fire`; never the joystick-style left+right). A plain joystick in a slot keeps the
  original code (game-port style for slots 0/1, LPT style for 2/3). Lockstep: unchanged, the
  controls travel in the frames like the keyboard's.

## Controller dialog (`keys_config_dialog`, config.c)
- Enter/Space cycles the device through keyboard, 1..4. Gamepad rows show the gamepad icon (dimmed
  when the slot is empty) and the button glyphs of the five controls instead of key names; their
  key columns can't be edited. Plain joysticks keep the original joystick icon and greyed keys.
- The graphics are pixel-art strings drawn with `x_put_pix` (`s_art_*`, 3x5 letters), colours
  looked up in the current palette; colours the palette lacks (green, yellow) fall back to a
  light disc with a dark letter. The rows redraw when a pad is connected or removed.

## Menus with pads and joysticks
- `plat.c` turns pad/joystick input into synthetic key presses (`nav_update`, called from
  `pump_events`): d-pad/left stick = arrows (repeat after 400 ms, every 90 ms), A/Start = Enter,
  B/Back = Esc, X = Space, Y = Backspace (tuning shop: sell); joystick button 1 = Enter, 2 = Esc.
  So every menu, the shop, results screens and the lobby work without changes.
- `plat_pad_keys(mode)`: `PAD_KEYS_RACE` inside `race_main_loop` (only Start/Back = Esc, the pause
  menu; the pads drive), back to `PAD_KEYS_MENU` for `popup_list_select` and `message_popup`. Demo
  races stay in menu mode (any key ends them). Buttons held across a mode change are ignored
  until released (no Enter from the accelerator when a race ends).
- `plat_pad_confirm(1)` while `message_popup` shows a question (text contains '?'): A sends Y.
- Pad keys read as held for at least 100 ms (`PAD_KEY_MIN_DOWN_NS`) instead of the keyboard's
  150 ms: kbd_get_key repeats a key held for 2 BIOS ticks (110 ms+), so 150 ms made one quick
  button press count twice. Text input (profile names) still needs a keyboard.
- `kbd_get_key` (kbd.c) waits `KBD_REPEAT_DELAY_TICKS` (6 ticks, ~330 ms) before the first repeat
  of a held menu key, then repeats at the caller's rate; the original repeated after 2 ticks, so
  normal taps (keyboard or pad) often moved two steps.

## Testing
`SLICKS_TEST_PADS=N` attaches N SDL virtual gamepads (in-process only) and
`SLICKS_TEST_PAD_SCRIPT="SECS:PAD:CTRL,..."` drives them (`A+`, `A-`, `DOWN+`, `RT+`, `LX-`, `LX0`, ...;
see `vpad_run` in plat.c). With `SLICKS_DEBUG=1` every scripted step is logged. Verified on the
Linux host: title -> main menu -> options -> controller dialog (device cycling) -> race start,
tuning shop exit, driving (accelerate + steer), Start = pause menu and B to close it.
