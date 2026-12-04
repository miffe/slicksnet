# Named globals

Generated from `re/data/structs/*.json`. DS = 3108. Types use the JSON type syntax (`far *` = 4-byte pointer).

| address | name | type | comment |
|---|---|---|---|
| 3108:010f | g_weapon_ammo_price | `int[8]` | refill price for parts 5..12 (code indexes DS:0105 with part*2) |
| 3108:0132 | g_car_weapon_capacity | `byte[10]` | per car type |
| 3108:0159 | g_profile_colors | `byte[100][6]` |  |
| 3108:03b1 | g_slot_profile | `int[4]` | profile index assigned to each of the 4 player slots |
| 3108:03b9 | g_place_points | `byte[4]` | championship points by finish place (code indexes DS:03b8 with 1-based place) |
| 3108:03bd | g_fastest_lap_points | `byte` |  |
| 3108:0584 | g_joystick_device | `byte[4]` |  |
| 3108:0588 | g_track_dir | `char[60]` |  |
| 3108:05c8 | g_playlist_pos | `int` |  |
| 3108:05ca | g_playlist | `int far *` | track playlist (count = g_settings.playlist_count) |
| 3108:05cf | g_registered | `byte` |  |
| 3108:061f | g_font_main | `FontHeader far *` | font 1 (load_fonts) |
| 3108:0623 | g_font_2 | `FontHeader far *` |  |
| 3108:0627 | g_font_3 | `FontHeader far *` |  |
| 3108:144c | g_settings | `GameSettings` |  |
| 3108:15e7 | g_part_names | `char[13][15]` | ENGINE..TIME BOMB |
| 3108:16aa | g_part_flags | `byte[13]` | 1 tuning,2 weapon,4 needs damage,8 needs fuel,0x10 registered only |
| 3108:16b7 | g_part_capacity | `byte[13]` | weapon capacity units |
| 3108:16c4 | g_part_price | `int[13]` |  |
| 3108:16de | g_part_max_level | `char[13]` |  |
| 3108:17a7 | g_game_mode_rules | `byte[5]` | per preset game mode: bit0 tuning, bit1 weapons, bit3 damage |
| 3108:1d28 | g_x_mode_tables | `byte *[14]` | XLIB: near ptrs to CRTC parameter tables per mode |
| 3108:1d44 | g_x_curr_mode | `int` | XLIB CurrXMode |
| 3108:1d46 | g_x_in_graphics | `byte` | XLIB InGraphics |
| 3108:1d47 | g_x_phys_byte_width | `int` | XLIB ScrnPhysicalByteWidth |
| 3108:1d49 | g_x_phys_pixel_width | `int` | XLIB ScrnPhysicalPixelWidth |
| 3108:1d4b | g_x_phys_height | `int` | XLIB ScrnPhysicalHeight |
| 3108:1d4d | g_x_error | `byte` | XLIB ErrorValue |
| 3108:1d4e | g_x_split_active | `byte` | XLIB SplitScrnActive |
| 3108:1d4f | g_x_doublebuffer_active | `int` | XLIB DoubleBufferActive |
| 3108:1d51 | g_x_triplebuffer_active | `int` | XLIB TrippleBufferActive |
| 3108:1d53 | g_x_split_scanline | `int` | XLIB SplitScrnScanLine |
| 3108:1d55 | g_x_split_visible_height | `int` | XLIB SplitScrnVisibleHeight |
| 3108:1d59 | g_x_page0_offs | `uint` | XLIB Page0_Offs |
| 3108:1d5b | g_x_page1_offs | `uint` | XLIB Page1_Offs |
| 3108:1d5d | g_x_page2_offs | `uint` | XLIB Page2_Offs |
| 3108:1d5f | g_x_nonvisual_offs | `uint` | XLIB NonVisual_Offs (first byte after the pages) |
| 3108:1d61 | g_x_logical_byte_width | `uint` | XLIB ScrnLogicalByteWidth |
| 3108:1d63 | g_x_logical_pixel_width | `uint` | XLIB ScrnLogicalPixelWidth |
| 3108:1d65 | g_x_logical_height | `uint` | XLIB ScrnLogicalHeight |
| 3108:1d67 | g_x_max_scroll_x | `int` | XLIB MaxScrollX |
| 3108:1d69 | g_x_max_scroll_y | `int` | XLIB MaxScrollY |
| 3108:1d6b | g_x_visible_page_idx | `int` | XLIB VisiblePageIdx |
| 3108:1d6d | g_x_visible_page_offs | `uint` | XLIB VisiblePageOffs (front page) |
| 3108:1d6f | g_x_hidden_page_offs | `uint` | XLIB HiddenPageOffs (back page, sprites draw here) |
| 3108:1d71 | g_x_waiting_page_offs | `uint` | XLIB WaitingPageOffs (triple buffering) |
| 3108:1d73 | g_x_top_clip | `int` | XLIB TopClip |
| 3108:1d75 | g_x_bottom_clip | `int` | XLIB BottomClip |
| 3108:1d77 | g_x_left_clip | `int` | XLIB LeftClip (bytes) |
| 3108:1d79 | g_x_right_clip | `int` | XLIB RightClip (bytes) |
| 3108:1d7b | g_x_phys_start_byte_x | `int` | XLIB PhysicalStartByteX |
| 3108:1d7d | g_x_phys_start_pixel_x | `int` | XLIB PhysicalStartPixelX |
| 3108:1d7f | g_x_phys_start_y | `int` | XLIB PhysicalStartY |
| 3108:1d81 | g_x_vsync_handler_active | `int` | XLIB VsyncHandlerActive; if 1 page flips are queued in 1d89..1d8f |
| 3108:1d89 | g_x_vsync_flip_pending | `int` |  |
| 3108:1d8b | g_x_vsync_start_lo | `uint` | queued CRTC 0x0D out word |
| 3108:1d8d | g_x_vsync_start_hi | `uint` | queued CRTC 0x0C out word |
| 3108:1d8f | g_x_vsync_pel_pan | `uint` | queued ATC 0x33 pel panning |
| 3108:1d95 | g_x_screen_seg | `uint` | 0xA000 |
| 3108:1d97 | g_x_pel_pan_table | `byte[4]` | pel panning values for x&3 (0,2,4,6) |
| 3108:1d9b | g_x_double_scan | `byte` | mode < 4 (200-line modes): split line doubled |
| 3108:1d9c | g_res_dir_count | `int` | archive entry count (0 until archive opened) |
| 3108:1d9e | g_res_archive_base | `long` | file offset of archive header (EXE image size if appended) |
| 3108:1da2 | g_res_saved_pos | `long` | saved file position for '+'/'=' opens; -1 = none |
| 3108:1da6 | g_res_seq_index | `int` | sequential directory index for empty-name opens |
| 3108:1da8 | g_res_sequential | `byte` | if set, plain opens continue at saved position |
| 3108:1da9 | g_res_archive_name | `char[70]` | archive file name (up to mode string DS:1def) |
| 3108:1df3 | g_bmp_header | `BmpHeader` |  |
| 3108:1e29 | g_bmp_header_end | `byte` | 0xFF terminator for the byte-wise header write |
| 3108:1e40 | g_font_tab_width | `int` | tab stop width (10) |
| 3108:1e42 | g_font_shadow_color | `int` |  |
| 3108:1e44 | g_font_shadow_dx | `char` |  |
| 3108:1e45 | g_font_shadow_dy | `char` |  |
| 3108:1e46 | g_font_extra_spacing | `int` |  |
| 3108:1e58 | g_snd_enabled | `byte` | nonzero = sound on (2 when GUS) |
| 3108:1e59 | g_sb_enabled | `byte` |  |
| 3108:1e5a | g_snd_mix_rate | `uint` | 4100..44100 |
| 3108:1e5c | g_snd_master_volume | `byte` | 0..100 |
| 3108:1e5d | g_snd_num_channels | `char` |  |
| 3108:1e5e | g_fm_enabled | `byte` |  |
| 3108:1e5f | g_snd_next_rate | `uint` | rate override for the next snd_play_sample (0 = sample's own rate) |
| 3108:1e61 | g_snd_sample_count | `int` |  |
| 3108:1e63 | g_snd_channel_priority | `char[32]` | per voice (channel-1); 0 = free, 0xfe = looping |
| 3108:1e84 | g_gus_present | `byte` |  |
| 3108:1e85 | g_gus_port | `int` |  |
| 3108:1e87 | g_gus_num_banks | `char` | 256K DRAM banks found (1..4) |
| 3108:1e88 | g_gus_active_voices | `byte` |  |
| 3108:1e89 | g_gus_bank_free | `ulong[4]` | next free DRAM address per bank |
| 3108:1edf | g_sb_port | `int` |  |
| 3108:1ee1 | g_sb_irq | `byte` |  |
| 3108:1ee2 | g_sb_irq_vector | `byte` |  |
| 3108:1ee3 | g_sb_dma | `byte` |  |
| 3108:1ee4 | g_sb_dma_cmd | `byte` | DSP output command in use |
| 3108:1ee5 | g_sb_dma_cmd_a | `byte` |  |
| 3108:1ee6 | g_sb_dma_cmd_b | `byte` |  |
| 3108:1ee9 | g_sb_dma_addr_port | `byte` |  |
| 3108:1eea | g_dma_page_ports | `byte[8]` | DMA page register port per channel |
| 3108:1ef2 | g_sb_pic_mask | `byte` |  |
| 3108:1ef3 | g_sb_pic_port | `byte` | 0x20 or 0xa0 |
| 3108:1ef5 | g_sb_volume_table | `char far *` | 256-entry 8-bit volume lookup |
| 3108:1ef9 | g_sb_samples | `SbSample far * far *` | sample buffer table indexed by handle |
| 3108:1efd | g_snd_load_volume | `byte` | volume scale applied when loading samples (0xff = none) |
| 3108:1f02 | g_snd_saved_volume | `byte` |  |
| 3108:1f03 | g_snd_paused | `byte` |  |
| 3108:1f04 | g_blaster_cfg_loaded | `byte` |  |
| 3108:2014 | g_sprite_remap_palette | `uchar far *` | if set, sprite_load remaps embedded colours to this palette |
| 3108:2066 | g_timer_hz | `int` | 0 = BIOS 18.2 Hz handler |
| 3108:2084 | g_music_sample | `int` | sample handle of the looping music track (0 = none) |
| 3108:2216 | g_sprite_capacity | `int` | max sprites (initially 200) |
| 3108:2218 | g_sprite_count | `int` | used sprite slots (starts at 1, slot 0 unused) |
| 3108:221a | g_sprite_image_count | `int` | entries used in g_sprite_images (max 100) |
| 3108:221c | g_sprite_clip_height | `int` | pixel sprites drawn only for y < this |
| 3108:221e | g_sprite_page | `char` | page toggle 0/1, index into Sprite.screen_x/screen_y/bg_save |
| 3108:221f | g_sprite_zmode | `char` | depth test mode for depth map (set to 1 in play_race) |
| 3108:2220 | g_sprite_max_layer | `char` | highest layer among active sprites (computed each frame) |
| 3108:2221 | g_sprite_clip_logical | `char` | nonzero: cull against logical screen size (1d63/1d65) instead of physical (1d49/1d4b) |
| 3108:2222 | g_sprite_depth_map | `byte far *` | 320-wide depth map (= track surface map DS:4504 during race), NULL = test against screen pixels |
| 3108:2226 | g_sprites | `Sprite far *` | sprite table, malloc'd (capacity+1)*64 bytes |
| 3108:223a | g_old_int9 | `void far *` |  |
| 3108:2252 | g_lpt_joy_port | `byte` |  |
| 3108:2253 | g_joy_center_x | `int[2]` |  |
| 3108:2257 | g_joy_dead_zone | `int[2]` |  |
| 3108:2284 | g_mouse_cursor_shown | `byte` |  |
| 3108:2289 | g_mouse_cursor_w | `int` |  |
| 3108:228b | g_mouse_cursor_h | `int` |  |
| 3108:22a2 | g_last_scancode | `int` | 0x80 = none |
| 3108:22a4 | g_bios_ticks | `ulong far *` | -> 0040:006C |
| 3108:22c4 | g_mouse_buttons | `char` | -2 = not yet detected |
| 3108:22c6 | g_xms_present | `byte` |  |
| 3108:22c8 | g_xms_error | `byte` | last XMS error code (BL) |
| 3108:22ca | g_xms_max_slots | `int` |  |
| 3108:22cc | g_xms_slot_count | `int` |  |
| 3108:22ce | g_xms_store_capacity | `long` | bytes allocated in the EMB |
| 3108:22d2 | g_xms_store_write_ofs | `ulong` | next free byte in the EMB; starts at max_slots*8 (after the directory) |
| 3108:2348 | g_atexitcnt | `int` | Borland _atexitcnt |
| 3108:2458 | g_streams | `FILE[20]` | Borland _streams[]; stdin=2458 stdout=246c stderr=2480 |
| 3108:25e8 | g_nfile | `uint` | Borland _nfile (number of stream/handle slots, 20) |
| 3108:25ea | g_openfd | `uint[20]` | Borland _openfd[] per-handle open flags (O_RDONLY.. 0x200=O_EOF? 0x800=O_APPEND 0x4000=O_TEXT 0x8000=O_BINARY) |
| 3108:26ea | g_wscroll | `int` | Borland _wscroll (conio auto-scroll) |
| 3108:26ec | g_video | `VIDEOREC` | Borland _video conio state |
| 3108:26fb | g_directvideo | `int` | Borland directvideo (write directly to video RAM) |
| 3108:2826 | g_image16_tune_ind | `Image16 far *` | /tune_ind 16-bit image |
| 3108:282a | g_image16_282a | `Image16 far *` |  |
| 3108:282e | g_image16_282e | `Image16 far *` |  |
| 3108:2882 | g_rule_weapons | `int` |  |
| 3108:2884 | g_rule_tuning | `int` | 0 = all tuning parts fixed at level 4 |
| 3108:2886 | g_rule_fuel | `int` | fuel amount factor (0 = fuel off) |
| 3108:2888 | g_rule_damage | `int` | damage percentage (0 = off) |
| 3108:288a | g_rule_car_collisions | `int` |  |
| 3108:288c | g_rule_start_money | `int` |  |
| 3108:288e | g_rule_race_money | `int` |  |
| 3108:2890 | g_rule_place_money | `int` |  |
| 3108:2892 | g_rule_2892 | `int` |  |
| 3108:2894 | g_config_date | `int` | date stamp saved in SLICKS.CFG (day+month*31+year*372), used for trial check |
| 3108:2896 | g_player_state | `PlayerState[4]` |  |
| 3108:296e | g_player_colors | `byte[4][6]` | two RGB colours per player (copied from profile colours DS:0159) |
| 3108:2dd4 | g_special_object_images | `byte far *[51]` | cached special object images / extra sprites from SLICKS.DAT |
| 3108:2ea0 | g_special_object_count | `int` |  |
| 3108:2f08 | g_damage_objects | `byte` | 0 if track has no damage/fuel objects usable |
| 3108:2f09 | g_profile_count | `int` | includes the 3 built-in profiles |
| 3108:2f0b | g_profile_names | `char[100][21]` |  |
| 3108:373f | g_profile_flags | `byte[100]` | bit0 computer, bit1 shared/may be reused in several slots |
| 3108:37a3 | g_profile_level | `byte[100]` | 10..100 (default 100); >100 excludes TOP10 entry |
| 3108:3807 | g_profile_car | `byte[100]` | preferred car (>= car count = random) |
| 3108:386b | g_profile_stats | `ProfileStats[100]` |  |
| 3108:403b | g_profile_code | `char[100][9]` | 9-byte string per profile, stored +0x28 in SLICKS.PLR (password?) |
| 3108:43bf | g_profile_43bf | `byte[100]` | copied by profile_copy, not saved |
| 3108:4423 | g_player_car | `byte[4]` |  |
| 3108:4427 | g_player_type | `char[4]` | -1 human, 1 computer, 0 none |
| 3108:442b | g_player_loaded_car | `char[4]` | car whose data is currently loaded |
| 3108:442f | g_finish_pos | `char[4]` | finishing position (-1/0 while racing) |
| 3108:4433 | g_hud_bg_image | `byte far *[4]` |  |
| 3108:4443 | g_hud_bar_image | `byte far *[4]` |  |
| 3108:4453 | g_human_players | `byte[4]` | player index of n-th human |
| 3108:4457 | g_player_money | `int[4]` | cash for tuning shop |
| 3108:445f | g_player_laps | `int[4]` | completed laps |
| 3108:4467 | g_best_lap | `long[4]` | best lap time (init 30000) |
| 3108:4477 | g_num_players | `byte` |  |
| 3108:4478 | g_race_laps | `int` |  |
| 3108:4484 | g_image16_4484 | `Image16 far *` |  |
| 3108:4488 | g_image16_4488 | `Image16 far *` |  |
| 3108:448c | g_image16_448c | `Image16 far *` | drawn in top10 list for flag bit 2 |
| 3108:4490 | g_image16_4490 | `Image16 far *` | best-time marker in intermission |
| 3108:44d6 | g_player_handling | `int[4]` | surface-dependent from car stats |
| 3108:44de | g_player_max_power | `int[4]` | engine power cap /100 |
| 3108:4504 | g_track_height_map | `byte far *` | 320x200 collision map (64000 bytes): height*8 + (surface&7); also used as image buffer in menus |
| 3108:4508 | g_track_surface_hi_map | `byte far *` | packed 2 bits/pixel (16000 bytes, 80 per row): surface bits 3-4 |
| 3108:450c | g_player_sound_channel | `byte[4]` |  |
| 3108:4514 | g_player_4514 | `byte[4]` |  |
| 3108:451c | g_player_451c | `byte[4]` |  |
| 3108:4548 | g_car_marker_x | `char[4][2][16]` | sprite marker coords per player/marker/frame |
| 3108:45c8 | g_car_marker_y | `char[4][2][16]` |  |
| 3108:464e | g_player_464e | `byte[4]` |  |
| 3108:4652 | g_player_colliding | `byte[4]` | car-car collision in progress |
| 3108:4656 | g_top10 | `Top10Entry[11]` | TOP10 of current track; [0] = track record (time DS:466a), [1..10] list (time of [1] = DS:4687) |
| 3108:4795 | g_top10_race_count | `int` | number of records set on this track, stored after TOP10 in track file |
| 3108:4797 | g_date_day | `int` | current date (read_current_date); 0 if year<1997 |
| 3108:4799 | g_date_month | `int` |  |
| 3108:479b | g_date_year | `int` |  |
| 3108:479d | g_car_sprite_offset | `int[4]` |  |
| 3108:47a5 | g_track_author | `char[65]` | first header string of track file (uppercased), checksummed |
| 3108:47e6 | g_track_registered | `char[65]` | second header string of track file ('Registered'...) |
| 3108:4827 | g_car_images16 | `Image16 far *[16]` | /carimage16 hicolor car pictures (load_car_images) |
| 3108:4867 | g_car_shadow_w | `byte[4]` | car data byte per player (load_player_car) |
| 3108:486b | g_car_shadow_h | `byte[4]` | car data byte per player (load_player_car) |
| 3108:486f | g_car_radius | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4873 | g_car_power | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4877 | g_car_handling | `byte[4]` | car data byte per player (load_player_car) |
| 3108:487b | g_car_stat_487b | `byte[4]` | car data byte per player (load_player_car) |
| 3108:487f | g_car_stat_487f | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4883 | g_car_stat_4883 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4887 | g_car_stat_4887 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:488b | g_car_stat_488b | `byte[4]` | car data byte per player (load_player_car) |
| 3108:488f | g_car_stat_488f | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4893 | g_car_stat_4893 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:4897 | g_car_stat_4897 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:489b | g_car_stat_489b | `byte[4]` | car data byte per player (load_player_car) |
| 3108:489f | g_car_stat_489f | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48a3 | g_car_stat_48a3 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48a7 | g_car_stat_48a7 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48ab | g_car_stat_48ab | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48af | g_car_stat_48af | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48b3 | g_car_stat_48b3 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48b7 | g_car_stat_48b7 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48bb | g_car_stat_48bb | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48bf | g_car_mass | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48c3 | g_car_stat_48c3 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48c7 | g_car_stat_48c7 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48cb | g_car_stat_48cb | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48cf | g_car_stat_48cf | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48d3 | g_car_stat_48d3 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48d7 | g_car_stat_48d7 | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48db | g_car_stat_48db | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48df | g_car_fuel_tank | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48e3 | g_car_armour | `byte[4]` | car data byte per player (load_player_car) |
| 3108:48e7 | g_car_sprites | `byte far *[4][17]` | per player 17 car sprite buffers (420 bytes each): 16 rotation frames + [16] square/shadow sprite (DS:4927+p*0x44) |
| 3108:4d27 | g_player_controls | `PlayerControls[4]` |  |
| 3108:4d3b | g_key_bindings | `PlayerControls[4]` | scancodes per human player (indexed via DS:4453) |
| 3108:4d4f | g_player_hit_car | `byte[4]` |  |
| 3108:4d53 | g_player_4d53 | `byte[4]` |  |
| 3108:4d57 | g_player_accelerating | `byte[4]` |  |
| 3108:4d5b | g_player_surface_eff | `byte[4]` | surface used for physics (0 while airborne) |
| 3108:4d5f | g_player_surface | `byte[4]` |  |
| 3108:4d63 | g_player_surface_hi | `byte[4]` |  |
| 3108:4d67 | g_player_surface_lo | `byte[4]` |  |
| 3108:4d6b | g_player_layer | `byte[4]` | bridge level |
| 3108:4d6f | g_player_x | `long[4]` | x*100 |
| 3108:4d7f | g_player_y | `long[4]` | y*100 |
| 3108:4d8f | g_dat_object_xms_base | `int` | XMS image slot of first SLICKS.DAT track object |
| 3108:4d91 | g_dat_mask_xms_base | `int` | XMS slot of first object mask |
| 3108:4d93 | g_dat_object_count | `int` | number of track object images (must be >= 0x32) |
| 3108:4d97 | g_dat_mask_count | `int` | number of object masks |
| 3108:4d99 | g_player_px | `int[4]` | pixel x |
| 3108:4da1 | g_player_py | `int[4]` | pixel y |
| 3108:4da9 | g_ai_timer | `int[4]` | init 60000 |
| 3108:4db9 | g_car_phys_4db9 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4dc1 | g_car_phys_4dc1 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4dc9 | g_car_phys_4dc9 | `int[4]` | per-player physics coefficient set by init_player_offsets (velocity damping >>15) |
| 3108:4dd1 | g_car_phys_4dd1 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4dd9 | g_car_phys_4dd9 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4de1 | g_car_phys_4de1 | `int[4]` | per-player physics coefficient set by init_player_offsets (engine power damping >>15) |
| 3108:4de9 | g_car_phys_4de9 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4df1 | g_car_phys_4df1 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4df9 | g_car_phys_4df9 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:4e01 | g_car_phys_4e01 | `int[4]` | per-player physics coefficient set by init_player_offsets |
| 3108:61ff | g_player_heading | `int[4]` | angle, /0x4b0 = 16 directions |
| 3108:6209 | g_player_points | `int[4]` | championship points |
| 3108:6211 | g_player_vx | `long[4]` |  |
| 3108:6221 | g_player_vy | `long[4]` |  |
| 3108:6231 | g_player_speed | `long[4]` |  |
| 3108:6241 | g_race_clock | `long` |  |
| 3108:6289 | g_palette_partii | `uchar far *` | /PartII palette |
| 3108:628d | g_palette_main | `uchar far *` | main game palette (load_fonts) |
| 3108:6291 | g_palette_6291 | `uchar far *` | palette used by show_race_results |
| 3108:6299 | g_palette_tune | `uchar far *` | palette used by tuning_shop |
| 3108:62c8 | g_ai_last_px | `int[4]` | stuck detection |
| 3108:62d0 | g_ai_last_py | `int[4]` |  |
| 3108:62d8 | g_ai_stuck_timer | `int[4]` |  |
| 3108:62e0 | g_ai_waypoint | `int[4]` |  |
| 3108:62e8 | g_ai_target_x | `int[4]` |  |
| 3108:62f0 | g_ai_target_y | `int[4]` |  |
| 3108:62f8 | g_ai_reverse_timer | `int[4]` |  |
| 3108:6300 | g_ai_timer2 | `int[4]` |  |
| 3108:6308 | g_ai_state | `byte[4]` | 0 follow waypoints, 1 go to target, 2 reverse/unstick |
| 3108:630c | g_ai_630c | `byte[4]` |  |
| 3108:6310 | g_ai_6310 | `byte[4]` |  |
| 3108:6314 | g_ai_pit | `byte[4]` |  |
| 3108:6320 | g_player_upgrades | `int[4][13]` | tuning levels (parts 0-4) and weapon ammo (parts 5-12) |
| 3108:6388 | g_car_perf | `int[4][7]` | computed by calc_player_car_stats |
| 3108:63f7 | g_settings_backup | `GameSettings` |  |
| 3108:646e | g_sample_rate | `int[50]` | playback rate per sample handle |
| 3108:64d2 | g_voice_sample | `int[32]` | sample playing on voice (channel-1); code also addresses it as 0x64d0+channel*2 |
| 3108:6514 | g_gus_sample_addr | `ulong[50]` | GUS DRAM address of each sample header |
| 3108:65dc | g_gus_loop_start | `ulong` |  |
| 3108:65e0 | g_gus_loop_end | `ulong` |  |
| 3108:65f4 | g_sb_chan_pos | `char far *[16]` | SB mixer: current data pointer per channel (1-based) |
| 3108:6636 | g_sb_chan_remaining | `int[16]` |  |
| 3108:6656 | g_sb_chan_step | `int[16]` |  |
| 3108:6676 | g_sb_chan_frac | `int[16]` |  |
| 3108:6696 | g_sb_chan_step_acc | `int[16]` |  |
| 3108:66b6 | g_sb_chan_rate_ratio | `int[16]` |  |
| 3108:66d8 | g_cur_palette | `uchar far *` | current palette pointer (usually -> g_palette_buf) |
| 3108:66dc | g_palette_buf | `uchar[768]` | current RGB palette buffer (256*3, 6-bit) |
| 3108:69dc | g_old_int8 | `void far *` |  |
| 3108:69e0 | g_timer_ticks | `ulong` |  |
| 3108:69e4 | g_timer_ticks2 | `ulong` |  |
| 3108:69e8 | g_pit_divisor | `long` |  |
| 3108:69ec | g_music_channel | `char` |  |
| 3108:69ee | g_help_page_text | `char far *` | buffer of current help topic text (size DS:6dbd) |
| 3108:6d62 | g_help_index | `byte far *` | help index byte stream: type 0 + uppercased anchor name + NUL, or type 1(topic)/2(page) + 24-bit LE file offset |
| 3108:6d66 | g_help_index_entries | `int` |  |
| 3108:6d68 | g_help_index_len | `int` |  |
| 3108:6d6a | g_help_index_cap | `int` |  |
| 3108:6d6c | g_help_header_lines | `char far *[20]` | '!' header lines of help file |
| 3108:6dbc | g_help_header_count | `byte` |  |
| 3108:6dbd | g_help_max_topic_size | `int` |  |
| 3108:6dbf | g_help_body_offset | `long` | file offset after header lines |
| 3108:6dc3 | g_help_subpage | `int` |  |
| 3108:6dc5 | g_help_link_count | `int` |  |
| 3108:6dc9 | g_help_last_topic_offset | `long` |  |
| 3108:6dce | g_sprite_images | `byte far *[100]` | registered sprite frame images (planar PBM) |
| 3108:6f5e | g_joy_center_y | `int[2]` |  |
| 3108:6f62 | g_joy_x | `char[6]` | -100..100 per stick (0/1 game port, 2+ LPT) |
| 3108:6f68 | g_joy_y | `char[6]` |  |
| 3108:6f6e | g_joy_buttons | `byte[6]` |  |
| 3108:6f76 | g_mouse_bg_x | `int` |  |
| 3108:6f78 | g_mouse_bg_y | `int` |  |
| 3108:6f7a | g_mouse_bg | `byte far *` | saved background under the cursor |
| 3108:6f7e | g_mouse_cursor_img | `byte far *` |  |
| 3108:6f84 | g_xms_driver | `void far *` | XMS driver entry point (INT 2Fh AX=4310h) |
| 3108:6f88 | g_xms_store_size_kb | `uint` | current size of the image store EMB in KB |
| 3108:6f8a | g_xms_store_handle | `uint` | XMS handle of the image store (directory of XmsImageEntry at offset 0) |
| 3108:6fd0 | g_atexittbl | `void far *[32]` | Borland _atexittbl: far function pointers run in reverse by __exit |
