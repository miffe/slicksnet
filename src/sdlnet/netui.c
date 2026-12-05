/*
 * netui.c - network game menus (sdlnet): NETWORK menu, LAN host list, lobby.
 * Drawn on the main-menu background like the other menus; the match itself runs in netgame.c.
 */
#include "slicks.h"
#include "netproto.h"
#include "netclient.h"

#define KEY_ESC     0x01
#define KEY_ENTER   0x1c
#define KEY_SPACE   0x39
#define KEY_UP      0x48
#define KEY_DOWN    0x50

#define PANEL_X1    40
#define PANEL_Y1    40
#define PANEL_X2    280
#define PANEL_Y2    176

static byte s_col_text, s_col_hi, s_col_dim;

/* background + panel + title on the hidden page */
static void screen_begin(const char *title)
{
    xms_get_image(g_track_height_map, g_447c);
    x_put_pbm(0, 0, g_track_height_map, g_x_hidden_page_offs);
    tint_screen_rect(PANEL_X1, PANEL_Y1, PANEL_X2, PANEL_Y2, 10, 10, 25, 60, g_palette_partii,
                     g_x_hidden_page_offs);
    s_col_text = palette_find_nearest(55, 55, 60, g_cur_palette);
    s_col_hi = palette_find_nearest(63, 55, 20, g_cur_palette);
    s_col_dim = palette_find_nearest(35, 35, 40, g_cur_palette);
    font_set_color(s_col_hi, g_font_3, 0);
    font_print(160, PANEL_Y1 + 6, title, g_font_3, 5, g_x_hidden_page_offs);
}

static void line(i16 y, const char *text, byte color)
{
    font_set_color(color, g_font_main, 0);
    font_print(160, y, text, g_font_main, 1, g_x_hidden_page_offs);
}

static void screen_end(void)
{
    x_page_flip(0, 0);
}

static void show_message(const char *text)
{
    screen_begin("NETWORK GAME");
    line(100, text, s_col_text);
    line(PANEL_Y2 - 12, "PRESS A KEY", s_col_dim);
    screen_end();
    kbd_wait_key(0);
}

/* a vertical menu; returns the chosen index, -1 for Esc */
static i16 menu(const char *title, const char **items, i16 n, i16 sel)
{
    for (;;) {
        i16 i, key;
        screen_begin(title);
        for (i = 0; i < n; i++) {
            if (i == sel)
                draw_bevel_panel(90, 70 + i * 14 - 3, 140, 13, 50, 10, 10, g_x_hidden_page_offs);
            line(70 + i * 14, items[i], i == sel ? s_col_hi : s_col_text);
        }
        screen_end();
        plat_idle();
        key = kbd_get_key(2);
        if (key == KEY_UP && sel > 0)
            sel--;
        else if (key == KEY_DOWN && sel < n - 1)
            sel++;
        else if (key == KEY_ENTER || key == KEY_SPACE)
            return sel;
        else if (key == KEY_ESC)
            return -1;
    }
}

/* ---- lobby ------------------------------------------------------------------------------------ */
static i16 s_auto_start;            /* SLICKS_NETAUTO=host:N - owner starts with N humans */

static void lobby(void)
{
    byte buf[NETC_MSG_MAX];
    u32 len;
    byte mtype;
    u32 drawn = 0xffffffffu, t_draw = 0;

    for (;;) {
        NetLobby l;
        u32 ver = netclient_lobby(&l);
        int st = netclient_state();
        i16 key;

        if (st == NC_REFUSED || st == NC_LOST || st == NC_NONE) {
            char msg[80];
            snprintf(msg, sizeof msg, "%s", st == NC_NONE ? net_status() : netclient_reason());
            net_leave();
            show_message(msg[0] ? msg : "Disconnected");
            return;
        }
        while (netclient_recv(&mtype, buf, &len, sizeof buf)) {
            if (mtype == NETM_MATCH) {
                music_stop();
                net_match_run(buf, len);
                if (!g_net_online) {
                    show_message(net_status()[0] ? net_status() : "The game has ended");
                    return;
                }
                g_net_abort = 0;
                mainmenu_init();
                palette_fade(0, 100, 2, g_palette_partii);
                drawn = 0xffffffffu;
            } else if (mtype == NETM_DESYNC) {
                /* (outside a race: ignore) */
            }
        }
        if (ver != drawn || plat_ticks_ms() - t_draw > 500) {
            i16 s;
            screen_begin("NETWORK LOBBY");
            if (st == NC_JOINING) {
                line(90, "CONNECTING...", s_col_text);
            } else {
                for (s = 0; s < 4; s++) {
                    char text[48];
                    byte col = s_col_text;
                    if (l.type[s] == NETP_SLOT_HUMAN) {
                        snprintf(text, sizeof text, "%d. %.20s%s", s + 1, (const char *)l.player[s],
                                 l.peer[s] == l.owner ? "  (HOST)" : "");
                        if (net_slot_local(s))
                            col = s_col_hi;
                    } else {
                        snprintf(text, sizeof text, "%d. -", s + 1);
                        col = s_col_dim;
                    }
                    line(70 + s * 14, text, col);
                }
                if (net_is_owner())
                    line(PANEL_Y2 - 26, "ENTER: START   ESC: LEAVE", s_col_hi);
                else
                    line(PANEL_Y2 - 26, "WAITING FOR THE HOST...   ESC: LEAVE", s_col_dim);
                line(PANEL_Y2 - 12, "TRACKS, OPTIONS AND COMPUTERS: THE HOST'S", s_col_dim);
            }
            screen_end();
            drawn = ver;
            t_draw = plat_ticks_ms();
        }
        plat_idle();
        key = kbd_get_key(2);
        if (key == KEY_ESC) {
            net_leave();
            return;
        }
        if ((key == KEY_ENTER || key == KEY_SPACE) && st == NC_JOINED && net_is_owner())
            net_send_match();
        if (s_auto_start && st == NC_JOINED && net_is_owner() && l.state == 0) {
            i16 s, humans = 0;
            for (s = 0; s < 4; s++)
                if (l.type[s] == NETP_SLOT_HUMAN)
                    humans++;
            if (humans >= s_auto_start) {
                net_send_match();
                s_auto_start = 0;
            }
        }
    }
}

/* ---- LAN games ---------------------------------------------------------------------------------- */
static void browse_lan(void)
{
    NetHostInfo hosts[8];
    i16 n = 0, sel = 0;

    if (plat_net_init() != 0 || netclient_discover_start() != 0) {
        show_message(plat_net_error());
        return;
    }
    for (;;) {
        i16 i, key;
        n = (i16)netclient_discover_poll(hosts, 8, plat_ticks_ms());
        if (sel >= n)
            sel = n > 0 ? n - 1 : 0;
        screen_begin("LAN GAMES");
        if (n == 0)
            line(90, "SEARCHING...", s_col_dim);
        for (i = 0; i < n; i++) {
            char text[48];
            snprintf(text, sizeof text, "%.24s  %d/4%s", hosts[i].name, hosts[i].humans,
                     hosts[i].state ? "  (PLAYING)" : "");
            if (i == sel)
                draw_bevel_panel(60, 70 + i * 14 - 3, 200, 13, 50, 10, 10, g_x_hidden_page_offs);
            line(70 + i * 14, text, i == sel ? s_col_hi : s_col_text);
        }
        line(PANEL_Y2 - 12, "ENTER: JOIN   ESC: BACK", s_col_dim);
        screen_end();
        plat_idle();
        key = kbd_get_key(2);
        if (key == KEY_UP && sel > 0)
            sel--;
        else if (key == KEY_DOWN && sel < n - 1)
            sel++;
        else if (key == KEY_ESC)
            break;
        else if ((key == KEY_ENTER || key == KEY_SPACE) && n > 0) {
            netclient_discover_stop();
            if (net_join(hosts[sel].addr.ip, hosts[sel].addr.port) != 0)
                show_message(net_status());
            else
                lobby();
            return;
        }
    }
    netclient_discover_stop();
}

/* ---- test automation: SLICKS_NETAUTO=host:N | join ---------------------------------------------- */
void net_auto(void)
{
    const char *a = getenv("SLICKS_NETAUTO");

    if (!a)
        return;
    if (strncmp(a, "host", 4) == 0) {
        s_auto_start = (i16)(a[4] == ':' ? atoi(a + 5) : 2);
        if (net_start_host() != 0)
            fatal_error(net_status());
        lobby();
    } else if (strncmp(a, "join:", 5) == 0) {
        u32 ip;
        if (plat_net_resolve(a + 5, &ip) != 0 || net_join(ip, NETP_PORT) != 0)
            fatal_error("SLICKS_NETAUTO: can't join that address");
        lobby();
    } else if (strcmp(a, "join") == 0) {
        NetHostInfo h;
        u32 t0 = plat_ticks_ms();
        if (plat_net_init() != 0 || netclient_discover_start() != 0)
            fatal_error(plat_net_error());
        while (netclient_discover_poll(&h, 1, plat_ticks_ms()) == 0) {
            if (plat_ticks_ms() - t0 > 15000)
                fatal_error("SLICKS_NETAUTO: no LAN game found");
            plat_idle();
        }
        netclient_discover_stop();
        if (net_join(h.addr.ip, h.addr.port) != 0)
            fatal_error(net_status());
        lobby();
    }
}

/* ---- NETWORK menu (main menu item) -------------------------------------------------------------- */
/* host name or address typed by the player, remembered in NET.CFG */
static void join_address(void)
{
    static char addr[40];
    FILE *fp;
    u32 ip;

    if (!addr[0] && (fp = fopen("NET.CFG", "r")) != NULL) {
        if (fgets(addr, sizeof addr, fp))
            addr[strcspn(addr, "\r\n")] = 0;
        fclose(fp);
    }
    screen_begin("JOIN BY ADDRESS");
    line(70, "HOST NAME OR IP ADDRESS:", s_col_text);
    screen_end();
    x_page_flip(0, 0);              /* the input is drawn on the visible page */
    if (text_input_dialog(70, 90, "", addr, 32, g_font_main, TI_KEEP_TEXT) < 0 || !addr[0])
        return;
    if ((fp = fopen("NET.CFG", "w")) != NULL) {
        fprintf(fp, "%s\n", addr);
        fclose(fp);
    }
    if (plat_net_init() != 0 || plat_net_resolve(addr, &ip) != 0) {
        show_message(plat_net_error());
        return;
    }
    if (net_join(ip, NETP_PORT) != 0)
        show_message(net_status());
    else
        lobby();
}

void net_menu(void)
{
    static const char *items[] = { "HOST A GAME", "JOIN A LAN GAME", "JOIN BY ADDRESS", "BACK" };
    i16 sel = 0;

    for (;;) {
        sel = menu("NETWORK GAME", items, 4, sel);
        if (sel < 0 || sel == 3)
            return;
        if (sel == 0) {
            if (net_start_host() != 0)
                show_message(net_status());
            else
                lobby();
        } else if (sel == 1) {
            browse_lan();
        } else {
            join_address();
        }
    }
}
