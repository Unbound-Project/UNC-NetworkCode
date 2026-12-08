/* Main-thread recovery for an owned UNC game party. A natural game end can
 * publish a lobby without dispatching UI_SetupLobby into a live root. */
extern U8 client_ui[];
extern int client_controller(int);
extern const char *native_root_name(int controller);
extern void native_lobby_catcher(int local, int enable), pc_log_write(void);

/* F98. The host waited 60 s from the end of its match for the menus to come back and take the lobby. A host still
 * on the after-match screens when that ran out was left without its lobby, and its players could not follow.
 * Nothing is done while waiting but a check every 200 ms, so the wait is now five minutes. */
#define POSTGAME_WAIT_MS 300000u
static struct {
    int saw_match, waiting, offered, woke;
    U32 generation, since, poll;
    char token[12];
} postgame;

static void pg_status(const char *s) {
    Dvar_SetFromStringByName("ub_unc_pg_status", s);
    pc_log_write();
}

static void pg_finish(const char *s) {
    Dvar_SetFromStringByName("ub_unc_pg_token", "0");
    postgame.waiting = postgame.offered = postgame.woke = 0;
    pg_status(s);
}

static void host_postgame_frame(int ready_match) {
    if (host_enabled()) {
        if (postgame.waiting) pg_finish("new_match");
        if (ready_match && owns()) postgame.saw_match = 1;
        return;
    }
    if (!postgame.saw_match && !postgame.waiting) return;

    int lan = (session_modes & 2) && !(session_modes & 4);
    U32 now = Sys_Milliseconds();
    if (!lan || active || !eq(get("ub_unc_host"), "1") || (member() && !owns())) {
        postgame.saw_match = 0;
        if (postgame.waiting) pg_finish("cancelled");
        return;
    }
    if (postgame.saw_match) {
        postgame.saw_match = 0;
        postgame.waiting = 1;
        postgame.since = postgame.poll = now;
        pg_status("waiting_for_disconnect");
    }
    if ((U32)(now - postgame.since) >= POSTGAME_WAIT_MS) {
        pg_finish(postgame.woke ? "deadline_no_menu" :
                  postgame.offered ? "deadline_no_live_root" : "deadline_no_frontend");
        return;
    }
    if ((int)(now - postgame.poll) < 0) return;
    postgame.poll = now + 200;
    /* Never create/reclaim a party, interrupt a live map, or wake a party
       whose ownership the game cleared during teardown. */
    if (!owns() || is_server_running() || *(const U32 *)(client_ui + 8) != 0) return;
    if (!postgame.offered) {
        int controller = client_controller(0);
        if (controller < 0 || controller >= 4) return;
        const char *root = native_root_name(controller);
        if (!root || !*root || len(root) > 64) return;
        char controller_text[12];
        if (!++postgame.generation) ++postgame.generation;
        decimal(postgame.token, postgame.generation);
        decimal(controller_text, (U32)controller);
        Dvar_SetFromStringByName("ub_unc_pg_ready", "0");
        Dvar_SetFromStringByName("ub_unc_pg_wake", "0");
        Dvar_SetFromStringByName("ub_unc_pg_ack", "0");
        Dvar_SetFromStringByName("ub_unc_pg_controller", controller_text);
        Dvar_SetFromStringByName("ub_unc_pg_root", root);
        native_lobby_catcher(0, 1);
        postgame.offered = 1;
        Dvar_SetFromStringByName("ub_unc_pg_token", postgame.token);
        pg_status("waiting_for_live_root");
        return;
    }
    if (postgame.woke) {
        if (eq(get("ub_unc_pg_ack"), postgame.token)) pg_finish("menu_attached");
        return;
    }
    if (!eq(get("ub_unc_pg_ready"), postgame.token)) return;
    /* NULL menu name skips the stock open_menu broadcast. Lua adds the
       appropriate UNC menu directly to the confirmed root and acknowledges
       only when input is connected. Already-awake parties need no re-setup. */
    if (!native_party_in(native_lobby)) {
        native_setup_lobby(0, 0, 0, 1, return_max, return_local_max, 0);
    }
    native_lobby_catcher(0, 1);
    postgame.woke = 1;
    Dvar_SetFromStringByName("ub_unc_pg_wake", postgame.token);
    pg_status("waiting_for_attached_menu");
}
