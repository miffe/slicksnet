"""Function -> source module mapping for the Open Watcom port (src/watcom/).

Run:  python3 -I re/scripts/port_modules.py   (from repo root)
Writes re/port/modules.tsv  (entry, name, module, agent)
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Whole segments -> module file
SEG = {
    '2566': 'cpu', '256c': 'xlib', '2579': 'xlib', '25b0': 'xlib', '25b9': 'xlib', '25e1': 'xlib',
    '25e8': 'xlib', '25ee': 'xlib', '2f7a': 'xlib',
    '264d': 'vesa', '3063': 'vesa',
    '265a': 'resfile', '26a3': 'mathutil', '2a55': 'mathutil',
    '2703': 'blaster', '2709': 'screenshot', '2728': 'font',
    '2793': 'sound', '2aee': 'music',
    '2963': 'syslib', '29c0': 'syslib', '29c4': 'syslib', '2d02': 'syslib', '2d08': 'syslib',
    '3060': 'syslib', '3094': 'syslib',
    '2971': 'spriteio', '29e6': 'spriteio', '2aa3': 'spriteio', '2acb': 'spriteio', '2af5': 'spriteio',
    '29d1': 'palette', '29ee': 'palette', '2a1b': 'palette', '2a27': 'palette', '2a9c': 'palette',
    '2a80': 'timer', '2afd': 'help',
    '2c45': 'image', '2c4a': 'image', '2ca2': 'image', '2cdf': 'image', '2cec': 'image',
    '2d1d': 'sprite',
    '2e14': 'kbd', '2e39': 'joymouse', '2e5d': 'joymouse',
    '2f7c': 'xms', '2f8e': 'xmsimg', '2ea1': 'xmsimg', '2ff2': 'xmsimg',
    '2a62': 'ui', '2ec3': 'ui', '3000': 'ui', '30af': 'ui', '30bc': 'ui', '309b': 'lang',
}

# Split of the two big game segments by function name
BYNAME = {
    'main': 'main', 'print_colored_text_line': 'main', 'print_exit_order_info': 'main',
    'check_free_memory': 'main', 'rnd': 'main', 'randomize_seed': 'main', 'get_time_ms': 'main',
    'show_text_screen': 'main',
    'read_player_joystick': 'controls', 'keyboard_to_controls': 'controls',
    'load_fonts': 'loadgfx', 'load_game_graphics': 'loadgfx', 'load_samples': 'loadgfx',
    'build_player_color_gradients': 'loadgfx', 'load_player_car': 'loadgfx', 'recolor_car_sprite': 'loadgfx',
    'find_car_sprite_markers': 'loadgfx', 'build_car_shadow_sprite': 'loadgfx',
    'sprite_transform_swapped': 'loadgfx', 'opl_silence_channels': 'loadgfx', 'load_slicks_dat': 'loadgfx',
    'draw_track_object_preview': 'track', 'shuffle_start_positions': 'track', 'draw_track_preview': 'track',
    'draw_dither_rect': 'track', 'smooth_track_edges': 'track', 'track_map_get': 'track',
    'precompute_line_of_sight': 'track', 'track_map_set': 'track', 'track_stamp_object_mask': 'track',
    'load_track': 'track', 'is_track_solid': 'track', 'trace_line_collision': 'track',
    'top10_load': 'top10', 'top10_save': 'top10', 'draw_top10_list': 'top10', 'top10_clear_and_save': 'top10',
    'load_saved_game': 'savegame', 'save_game_file': 'savegame', 'savegame_file_dialog': 'savegame',
    'menu_load_game': 'savegame', 'menu_save_game': 'savegame',
    'draw_player_hud_bars': 'hud', 'draw_player_hud': 'hud', 'dialog_adjust_value_0580': 'hud',
    'popup_list_select': 'hud',
    'ai_steer_to_target': 'ai', 'find_nearest_opponent': 'ai', 'ai_target_in_line_of_fire': 'ai',
    'ai_update_player': 'ai', 'find_player_near_point': 'ai',
    'next_weapon_with_ammo': 'weapons', 'damage_player': 'weapons', 'spawn_explosion_sprites': 'weapons',
    'explosion_blast': 'weapons', 'player_wall_hit_snap': 'weapons', 'apply_sign': 'weapons',
    'reset_players_race_state': 'race', 'race_main_loop': 'race', 'intermission_menu': 'race',
    'play_race': 'race',
    # 1fcc
    'frag_1fcc_0340': 'tracklist', 'tracklist_find': 'tracklist', 'tracklist_add': 'tracklist',
    'tracklist_remove': 'tracklist', 'tracklist_toggle': 'tracklist', 'tracklist_select_all': 'tracklist',
    'tracklist_shuffle': 'tracklist', 'scan_tracks': 'tracklist', 'sort_track_names': 'tracklist',
    'tracklist_file_read': 'tracklist', 'tracklist_file_write': 'tracklist', 'tracklist_menu': 'tracklist',
    'profile_copy': 'profiles', 'profile_find_next': 'profiles', 'profiles_init_defaults': 'profiles',
    'load_profiles': 'profiles', 'setup_race_players': 'profiles',
    'mainmenu_init': 'mainmenu', 'mainmenu_draw': 'mainmenu', 'load_car_images': 'mainmenu',
    'title_show_help': 'mainmenu', 'mainmenu_loop': 'mainmenu', 'show_race_results': 'mainmenu',
    'draw_time_value': 'mainmenu', 'draw_track_name_and_record': 'mainmenu',
    'draw_loading_progress': 'mainmenu', 'wait_key_or_joystick': 'mainmenu',
    'copy_settings_block': 'config', 'save_config': 'config', 'load_config': 'config',
    'load_language': 'config', 'apply_game_mode_rules': 'config', 'init_default_settings': 'config',
    'select_language_menu': 'config', 'read_current_date': 'config', 'parse_command_line': 'config',
    'parse_int': 'config',
    'car_free_weapon_capacity': 'tuning', 'player_has_upgrade_over4': 'tuning', 'tuning_part_price': 'tuning',
    'tuning_nth_available_part': 'tuning', 'ai_buy_upgrades': 'tuning', 'tuning_draw_columns': 'tuning',
    'tuning_next_human': 'tuning', 'tuning_shop': 'tuning', 'calc_player_car_stats': 'tuning',
    'init_player_offsets': 'tuning',
}

# Module -> subagent work package
AGENT = {
    'xlib': 'xlib', 'cpu': 'xlib',
    'sound': 'sound', 'music': 'sound', 'blaster': 'sound',
    'font': 'gfx', 'palette': 'gfx', 'spriteio': 'gfx', 'image': 'gfx', 'vesa': 'gfx', 'screenshot': 'gfx',
    'sprite': 'engine', 'xms': 'engine', 'xmsimg': 'engine',
    'kbd': 'system', 'joymouse': 'system', 'timer': 'system', 'syslib': 'system', 'mathutil': 'system',
    'resfile': 'system',
    'help': 'ui', 'ui': 'ui', 'lang': 'ui',
    'tracklist': 'front', 'profiles': 'front', 'mainmenu': 'front', 'config': 'front', 'tuning': 'front',
    'main': 'gameA', 'controls': 'gameA', 'loadgfx': 'gameA', 'track': 'gameA', 'top10': 'gameA',
    'savegame': 'gameA',
    'race': 'gameB', 'ai': 'gameB', 'weapons': 'gameB', 'hud': 'gameB',
}


def main():
    os.makedirs(os.path.join(ROOT, 're/port'), exist_ok=True)
    rows = []
    for line in open(os.path.join(ROOT, 're/export/protos.tsv')):
        entry, name, conv, proto = line.rstrip('\n').split('\t')
        seg = entry[:4]
        if seg == '1000':
            continue  # Borland CRT: not ported
        mod = BYNAME.get(name) or SEG.get(seg)
        if mod is None:
            raise SystemExit('unmapped function %s %s' % (entry, name))
        rows.append((entry, name, mod, AGENT[mod]))
    with open(os.path.join(ROOT, 're/port/modules.tsv'), 'w') as o:
        o.write('entry\tname\tmodule\tagent\n')
        for r in rows:
            o.write('\t'.join(r) + '\n')
    from collections import Counter
    print(Counter(r[3] for r in rows))


if __name__ == '__main__':
    main()
