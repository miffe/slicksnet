# Structures (Ghidra category /Slicks)

Generated from `re/data/structs/*.json`.

## FILE (size 20 / 0x14)

Borland C stdio stream (large model). Table _streams[20] at DS:2458 (stdin=2458, stdout=246c, stderr=2480, stdaux=2494, stdprn=24a8); _nfile at DS:25e8. flags: 1=_F_READ 2=_F_WRIT 4=_F_BUF(malloc'd) 8=_F_LBUF 0x10=_F_ERR 0x20=_F_EOF 0x40=_F_BIN 0x80=_F_IN 0x100=_F_OUT 0x200=_F_TERM.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | level | fill/empty level of buffer (>0 chars left to read, <0 for write) |
| 0x02 | `uint` | flags | _F_xxx status flags |
| 0x04 | `char` | fd | DOS file handle; <0 = free slot |
| 0x05 | `uchar` | hold | 1-byte buffer used when unbuffered |
| 0x06 | `int` | bsize | buffer size (0 = unbuffered) |
| 0x08 | `uchar far *` | buffer | data transfer buffer |
| 0x0c | `uchar far *` | curp | current active pointer into buffer |
| 0x10 | `uint` | istemp | temporary file indicator |
| 0x12 | `int` | token | validity check: == (int)fp |

## ffblk (size 43 / 0x2b)

Borland dir.h findfirst/findnext DTA block. Used as stack local (bp-0x3c, name at bp-0x1e) in build_file_list 2d08:0008.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[21]` | ff_reserved | DOS internal search state |
| 0x15 | `char` | ff_attrib |  |
| 0x16 | `uint` | ff_ftime |  |
| 0x18 | `uint` | ff_fdate |  |
| 0x1a | `long` | ff_fsize |  |
| 0x1e | `char[13]` | ff_name |  |

## date (size 4 / 0x4)

Borland dos.h struct date (INT 21h AH=2Ah: CX=year, DL=day, DH=month). Stack local in read_current_date 1fcc:3ed6 and time 1000:09da.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | da_year |  |
| 0x02 | `char` | da_day |  |
| 0x03 | `char` | da_mon |  |

## dostime (size 4 / 0x4)

Borland dos.h struct time (INT 21h AH=2Ch: CL=min, CH=hour, DL=hundredths, DH=sec).

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `uchar` | ti_min |  |
| 0x01 | `uchar` | ti_hour |  |
| 0x02 | `uchar` | ti_hund |  |
| 0x03 | `uchar` | ti_sec |  |

## VIDEOREC (size 15 / 0xf)

Borland conio _video state at DS:26ec (filled by __crtinit 1000:12ec). Window coords are 0-based. Followed by directvideo (int) at DS:26fb; _wscroll (int) precedes at DS:26ea.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `uchar` | windowx1 |  |
| 0x01 | `uchar` | windowy1 |  |
| 0x02 | `uchar` | windowx2 |  |
| 0x03 | `uchar` | windowy2 |  |
| 0x04 | `uchar` | attribute | current text attribute (textattr/textbackground) |
| 0x05 | `uchar` | normattr |  |
| 0x06 | `uchar` | currmode | BIOS video mode |
| 0x07 | `uchar` | screenheight |  |
| 0x08 | `uchar` | screenwidth |  |
| 0x09 | `uchar` | graphicsmode |  |
| 0x0a | `uchar` | snow | CGA snow checking |
| 0x0b | `byte far *` | displayptr | video RAM (offset 0, segment b000/b800) |

## FarHeapBlock (size 8 / 0x8)

Borland far heap block header at seg:0000 of every heap block (segments __first/__last/__rover kept at CS:146a/146c/146e). User data starts at seg:0004; free blocks also use prev_free/next_free (circular list). Medium confidence; accessed with seg-relative addressing so decompilation is garbled.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `uint` | size | block size in paragraphs incl. header |
| 0x02 | `uint` | prev_real | segment of previous physical block (0 marks free) |
| 0x04 | `uint` | prev_free | free list: previous free block segment |
| 0x06 | `uint` | next_free | free list: next free block segment |

## PlayerState (size 54 / 0x36)

Per-player race state record, array of 4 at DS:2896 (stride 0x36). Base is 2896 (not 2897): DS:2894 is a separate int and DS:296e (player colours) follows exactly 4*0x36 later. Cleared by reset_players_race_state 1413:23c5; most accesses are in race_main_loop (decompile failed; fields recovered from disassembly).

| off | type | name | comment |
|---|---|---|---|
| 0x01 | `int` | sprite_id | car sprite slot from sprite_create_anim (play_race) |
| 0x03 | `long` | last_lap_time | (race clock DS:6241 - lap_start_time)*2 when crossing the finish line; compared against best lap DS:4467 |
| 0x07 | `long` | lap_start_time | race clock DS:6241 at start of current lap |
| 0x0b | `long` | engine_power | grows by dt*0xa0 while accelerating (fuel consumed), capped at max power DS:44de*100, 3000 when out of fuel; damped by DS:4de1 coefficient |
| 0x17 | `long` | impact | collision impulse: speed/divisor on wall hit (player_wall_hit_snap), mass-scaled relative velocity on car-car hit; never read in decompiled code |
| 0x1b | `int[4]` | damage | damage values 0..999, all 4 increased by damage_player; decay by 8 in repair zone; [0] drives HUD damage bar, [2]/[3] affect handling |
| 0x23 | `char` | spin_dir | random +-1 chosen when first damaged |
| 0x24 | `int` | jump_timer | nonzero = car airborne: walls/other cars/surface ignored (is_track_solid, find_player_near_point) |
| 0x26 | `int` | unk_26 | only cleared in reset_players_race_state |
| 0x28 | `int` | checkpoint | next route checkpoint index (rects DS:5d49/5e11/5ed9/5fa1, count DS:5d47); reset to 0 on lap completion |
| 0x2a | `byte` | flags | bit0 = out of fuel |
| 0x2b | `long` | fuel | current fuel; decreases while driving, refilled in pit up to fuel_capacity-1 |
| 0x2f | `long` | fuel_capacity | fuel tank size computed in play_race from option DS:2886 and car tank DS:48df |
| 0x33 | `char` | grid_slot | start-grid slot; shuffled by shuffle_start_positions, set to (players - finish position) at finish, saved in .SSS |
| 0x34 | `char` | unk_34 | reset to -1 |
| 0x35 | `byte` | unk_35 | reset to 0 |

## PlayerControls (size 5 / 0x5)

Per-player control flags (DS:4d27, set by keyboard/joystick/AI) and same layout for key scancode bindings (DS:4d3b, saved in SLICKS.CFG as 20 bytes).

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `byte` | accel |  |
| 0x01 | `byte` | brake |  |
| 0x02 | `byte` | left | joystick x<0 |
| 0x03 | `byte` | right | joystick x>0 |
| 0x04 | `byte` | fire |  |

## ProfileStats (size 20 / 0x14)

Player-profile statistics, 10 words; array of 100 at DS:386b. 9 words saved to SLICKS.PLR.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | races_finished | incremented when the car finishes a race (race_main_loop) |
| 0x02 | `int` | race_wins | incremented on 1st place finish |
| 0x04 | `int` | matches_played | show_race_results |
| 0x06 | `int` | match_wins | show_race_results |
| 0x08 | `int[6]` | unk_8 |  |

## GameOption (size 8 / 0x8)

One adjustable main-menu option: value with limits. Static data e.g. {100,0,100,5,1}.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | value |  |
| 0x02 | `int` | min |  |
| 0x04 | `int` | max |  |
| 0x06 | `byte` | step |  |
| 0x07 | `byte` | type | display kind: 1 numeric, 2 on/off, 6 numeric with OFF below threshold |

## GameSettings (size 106 / 0x6a)

Main-menu settings block at DS:144c (backup copy DS:63f7, restored by copy_settings_block 1fcc:26c5, memcpy 0x6a). The 13 option values are saved in SLICKS.CFG. Custom-mode (game_mode==4) values are copied into the rule globals DS:2882..2892 by apply_game_mode_rules.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | playlist_count | number of tracks in playlist DS:05ca |
| 0x02 | `GameOption` | sound_volume | master volume 0..100 |
| 0x0a | `GameOption` | music_volume |  |
| 0x12 | `GameOption` | laps | laps per race (copied to DS:4478) |
| 0x1a | `GameOption` | game_mode | 0..3 presets (rule mask DS:17a7), 4 = custom |
| 0x22 | `GameOption` | start_money | -> DS:288c |
| 0x2a | `GameOption` | race_money | -> DS:288e, money every player gets per race |
| 0x32 | `GameOption` | place_money | -> DS:2890, money * place rank / fastest lap bonus |
| 0x3a | `GameOption` | weapons | -> DS:2882 |
| 0x42 | `GameOption` | tuning | -> DS:2884 |
| 0x4a | `GameOption` | fuel | -> DS:2886 (0 if <6) |
| 0x52 | `GameOption` | damage | -> DS:2888 |
| 0x5a | `GameOption` | car_collisions | -> DS:288a |
| 0x62 | `GameOption` | rule_12 | -> DS:2892 (affects intermission menu items) |

## Sprite (size 64 / 0x40)

Sprite engine entry (seg 2d1d). Table = far ptr DS:2226, (capacity DS:2216 + 1) entries, slot 0 unused, used count DS:2218. Pixel sprites have bg_size<=0: frames[0] is the colour and bg_save[page] low word holds the saved pixel (0x100 = nothing saved).

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | x_fp | x position * 64 (fixed point) |
| 0x02 | `int` | y_fp | y position * 64 |
| 0x04 | `int[2]` | screen_x | drawn x per page (index DS:221e) |
| 0x08 | `int[2]` | screen_y | drawn y per page |
| 0x0c | `byte far *` | image | current frame image (planar PBM), from g_sprite_images[frames[frame]] |
| 0x10 | `byte far *[2]` | bg_save | background save buffer per page (x_get_pbm/x_put_pbm) |
| 0x18 | `int` | bg_size | size of each bg_save buffer; <=0 means single-pixel sprite |
| 0x1a | `char` | active | >0 active, 0 free, <0 dying (counts down -1..-7, freed at -3/-7) |
| 0x1b | `int` | vx | velocity x (added to x_fp) |
| 0x1d | `int` | vy |  |
| 0x1f | `int` | ax | acceleration x (added to vx) |
| 0x21 | `int` | ay |  |
| 0x23 | `char` | anim_delay | ticks per animation frame (0 = no animation) |
| 0x24 | `char` | frame | current animation frame index into frames[] |
| 0x25 | `char` | layer | draw layer (drawn in ascending order up to DS:2220) |
| 0x26 | `byte[20]` | frames | indices into g_sprite_images (DS:6dce), max 20 |
| 0x3a | `byte` | nframes |  |
| 0x3b | `byte` | depth | 0 = plain masked blit, else depth-tested against depth map DS:2222 / screen |
| 0x3c | `int` | anim_timer | ticks since last frame change |
| 0x3e | `int` | lifetime | frames left; 0 = infinite; at <1 sprite starts dying |

## FontHeader (size 6 / 0x6)

Header of a loaded bitmap font (font_load 2728:0009, file magic 0xC3 + 3 skipped bytes). Followed by: palette byte[ncolors] (+6), char map byte[nglyphs], widths byte[nglyphs], then glyph bitmaps (each height rows of ((width+3)&~3) bytes).

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `byte` | nglyphs |  |
| 0x01 | `byte` | space_width | advance for characters not in the font |
| 0x02 | `byte` | height |  |
| 0x03 | `byte` | char_spacing | added to glyph width for advance |
| 0x04 | `byte` | unk_04 |  |
| 0x05 | `byte` | ncolors | size of the colour palette at +6 (font_set_color) |

## Image16 (size 6 / 0x6)

Header of a 16-bit hicolor image (load_image16 2ca2:0009 / put_image16 2ca2:01ae). Followed by width*height 2-byte pixels (bit7 of first byte = transparent). After first draw with format B1/B3 the image is converted in place: format becomes 0xB2 and a planar PBM {w/4,h,data} is stored from offset +2.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `byte` | zero | must be 0 |
| 0x01 | `byte` | format | 0xB1 = 16-bit, 0xB3 = 16-bit + cache as sprite, 0xB2 = converted to planar PBM at +2 |
| 0x02 | `uint` | width |  |
| 0x04 | `uint` | height |  |

## PbmHeader (size 2 / 0x2)

Header of a Mode X planar bitmap (XLIB PBM) as built by sprite_load 2971:0000 etc.: followed by 4 planes of width_div4*height bytes each and one trailing byte (padding columns). Pointers to these are passed around as byte far *.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `uchar` | width_div4 | width in bytes per plane (= pixel width / 4) |
| 0x01 | `uchar` | height |  |

## BmpHeader (size 54 / 0x36)

Constant BITMAPFILEHEADER+BITMAPINFOHEADER for a 320x200x8 BMP at DS:1df3, written byte by byte by save_bmp_screenshot until the 0xFF terminator at DS:1e29.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[2]` | type | 'BM' |
| 0x02 | `dword` | file_size |  |
| 0x06 | `dword` | reserved |  |
| 0x0a | `dword` | data_offset | 0x436 |
| 0x0e | `dword` | info_size | 40 |
| 0x12 | `long` | width | 320 |
| 0x16 | `long` | height | 200 |
| 0x1a | `word` | planes |  |
| 0x1c | `word` | bit_count | 8 |
| 0x1e | `dword` | compression |  |
| 0x22 | `dword` | image_size | 64000 |
| 0x26 | `long` | x_ppm |  |
| 0x2a | `long` | y_ppm |  |
| 0x2e | `dword` | clr_used |  |
| 0x32 | `dword` | clr_important |  |

## VbeModeInfo (size 256 / 0x100)

VESA VBE mode info block (int 10h AX=4F01), filled into the caller-supplied buffer of vesa_init_mode 264d:0037 (the same buffer is first used for the VbeInfoBlock 'VESA' check, so the param is not typed). Only win_granularity (+4) and win_func_ptr (+0c) are read.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `word` | mode_attributes |  |
| 0x02 | `byte` | win_a_attributes |  |
| 0x03 | `byte` | win_b_attributes |  |
| 0x04 | `word` | win_granularity | KB; used to compute bank step |
| 0x06 | `word` | win_size |  |
| 0x08 | `word` | win_a_segment |  |
| 0x0a | `word` | win_b_segment |  |
| 0x0c | `void far *` | win_func_ptr | bank switch function, called by vesa_next_bank |
| 0x10 | `word` | bytes_per_scan_line |  |
| 0x12 | `word` | x_resolution |  |
| 0x14 | `word` | y_resolution |  |
| 0x16 | `byte` | x_char_size |  |
| 0x17 | `byte` | y_char_size |  |
| 0x18 | `byte` | number_of_planes |  |
| 0x19 | `byte` | bits_per_pixel |  |
| 0x1a | `byte` | number_of_banks |  |
| 0x1b | `byte` | memory_model |  |
| 0x1c | `byte` | bank_size |  |
| 0x1d | `byte` | number_of_image_pages |  |
| 0x1e | `byte` | reserved1 |  |

## Top10Entry (size 29 / 0x1d)

Track best-lap TOP10 record (0x1d bytes). In memory g_top10 (DS:4656) has 11 entries: [0] is the track record holder, [1..10] the list. Stored verbatim in the .SS track file at offset 8 (see TrackFileTop10Record). Written by play_race, read by top10_load/draw_top10_list.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[20]` | name | player name (from profile name table DS:2f0b); byte 19 forced to 0 on load |
| 0x14 | `int` | time | lap time; <3 / 0 = empty slot, valid if 1<t<30000 |
| 0x16 | `char` | day | date of record (DS:4797); 0 = no date shown |
| 0x17 | `char` | month | DS:4799 |
| 0x18 | `int` | year | DS:479b |
| 0x1a | `char` | car_plus1 | car type+1 (DS:4423[player]+1); 0 = none, indexes car image table DS:4827 (as DS:4823+n*4) |
| 0x1b | `int` | player_type_plus2 | player type (DS:4427: -1 human, 1 computer) + 2; bit 1 set => computer driver (icon DS:448c drawn, name shifted) |

## TrackFileTop10Record (size 32 / 0x20)

On-disk layout of one TOP10 record in a .SS track file (11 of them from file offset 8). Not in memory; documented for reference. Checksum c = sum((b^0x7b)+3) over the 29 bytes.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `Top10Entry` | entry |  |
| 0x1d | `byte[2]` | checksum_be | big-endian word c |
| 0x1f | `byte` | check_byte | (c + 0x66) & 0xff |

## TrackFileHeader (size 378 / 0x17a)

Fixed header of a .SS track file (file layout, multi-byte values are big-endian). Followed by: author string, 'Registered' string (NUL-terminated), 4 BE checksum words, BE object count + 5-byte objects (x BE word, y byte, object id, variant), BE route count + 6-byte points, BE start-position count + 11-byte entries, BE waypoint count + 4-byte entries, finally 7 bytes start info. Parsed by load_track 1413:17d9 / top10_load / top10_save.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `byte[2]` | unk_00 | 00 01 in samples |
| 0x02 | `char[2]` | magic | 'SS' |
| 0x04 | `byte` | version | 0x7d; <0x7d = old (return 1), >0x7d = too new (return 2) |
| 0x05 | `byte` | format | must be 2 (else TOP10 cleared / track rejected) |
| 0x06 | `byte[2]` | unk_06 | BE word, skipped |
| 0x08 | `TrackFileTop10Record[11]` | top10 |  |
| 0x168 | `byte[2]` | race_count_be | BE word -> DS:4795 |
| 0x16a | `byte` | top10_checksum | low byte of sum((c\|0x24)^100) |
| 0x16b | `byte[2]` | unk_16b |  |
| 0x16d | `byte[2]` | unk_16d |  |
| 0x16f | `byte` | flags | >1 => fatal (bit 0x40 selects message) |
| 0x170 | `byte[10]` | unk_170 | skipped |

## ResArchiveHeader (size 5 / 0x5)

Header of the resource archive (SLICKS.000 or appended to an .EXE): 'MF\x1a' + BE entry count; directory of ResArchiveDirEntry follows. Read by res_fopen 265a:0006.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[3]` | magic | 'MF',0x1a |
| 0x03 | `byte[2]` | count_be | big-endian entry count -> DS:1d9c |

## ResArchiveDirEntry (size 19 / 0x13)

Resource archive directory entry (file layout). Name compared case-insensitively with '?' wildcard; data at archive base (DS:1d9e) + offset.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[15]` | name | e.g. 'kirj.@f', NUL padded |
| 0x0f | `byte` | unk_0f | skipped (0) |
| 0x10 | `byte[3]` | offset_be | 24-bit big-endian offset relative to archive start |

## XmsMove (size 16 / 0x10)

Standard XMS function 0Bh extended-memory move structure, built on the stack by xms_move (2f7c:00c4) and passed to xms_move_raw. Handle 0 means the offset is a real-mode seg:off far pointer.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `ulong` | length | byte count (rounded up to even) |
| 0x04 | `uint` | src_handle |  |
| 0x06 | `ulong` | src_offset |  |
| 0x0a | `uint` | dst_handle |  |
| 0x0c | `ulong` | dst_offset |  |

## XmsImageEntry (size 8 / 0x8)

Directory entry of the XMS image store. The directory lives at the start of the XMS block (handle DS:6f8a), entry for slot n at (n-1)*8, reserved for DS:22ca entries; read with xms_move(8,...) in xms_put_image/xms_get_image/xms_draw_image/xms_image_get_size and written by xms_save_screen_rect/xms_load_image_file/xms_store_converted_image. Image data (4 planes, each width*height bytes) is at data_offset.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `ulong` | data_offset | offset of the image data within the XMS block |
| 0x04 | `int` | width | bytes per plane row = pixel width / 4 |
| 0x06 | `int` | height |  |

## SbSample (size 10 / 0xa)

Header of a Sound Blaster sample buffer farmalloc'd by snd_load_sample_data (table far ptr DS:1ef9, indexed by sample handle 1..49). The signed 8-bit PCM data follows at +10 (snd_play_sample sets the channel position to ptr+10 and the remaining length from 'length'). The 10-byte header mirrors the GUS DRAM sample header (end/loop-start/loop-end 24-bit addresses + mode byte at +9), but bytes 4..9 are unused on SB.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `ulong` | length | number of sample bytes after the header |

## BlasterCfg (size 7 / 0x7)

Layout of the blaster.cfg file read field-by-field (getw/fgetc) by snd_load_blaster_cfg (2793:1bf4). Not typed in code; documents the file format.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `int` | bios_checksum | must equal bios_date_checksum() (2703:000d) or the file is ignored |
| 0x02 | `byte` | sb_enabled | -> DS:1e59; 0 also clears ULTRASND |
| 0x03 | `int` | port | -> DS:1edf |
| 0x05 | `byte` | irq | -> DS:1ee1 |
| 0x06 | `byte` | dma | -> DS:1ee3 |

## WavHeader (size 44 / 0x2c)

Canonical 44-byte RIFF/WAVE header as parsed byte-by-byte by snd_load_wav (2793:0c71): only 'RI', riff_size, channels (must be 1), sample_rate (low word), data_tag[1]=='a' (otherwise a 12-byte 'fact' chunk is skipped when 't') and data_size are used. Not typed in code; documents the file format.

| off | type | name | comment |
|---|---|---|---|
| 0x00 | `char[4]` | riff_tag |  |
| 0x04 | `ulong` | riff_size |  |
| 0x08 | `char[4]` | wave_tag |  |
| 0x0c | `char[4]` | fmt_tag |  |
| 0x10 | `ulong` | fmt_size |  |
| 0x14 | `uint` | format |  |
| 0x16 | `uint` | channels |  |
| 0x18 | `ulong` | sample_rate |  |
| 0x1c | `ulong` | byte_rate |  |
| 0x20 | `uint` | block_align |  |
| 0x22 | `uint` | bits_per_sample |  |
| 0x24 | `char[4]` | data_tag |  |
| 0x28 | `ulong` | data_size |  |

