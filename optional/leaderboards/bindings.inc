// T6Index.LeaderboardLoad("mp" | "zm") -> the saved leaderboard text ("" when none).
static int LUI_ServerBrowser_LeaderboardLoad(lua_State *L)
{
    static char text[64 * 1024];
    const char *mode = "mp";
    if (hks_gettop(L) >= 1 && hks_lua_type(L, 1) == HKS_TSTRING)
        mode = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    text[0] = '\0';
    UNC_LeaderboardFileRead_NotRetail(mode, text, (int)sizeof(text));
    hks_pushstring(L, text);
    return 1;
}

// T6Index.LeaderboardSave("mp" | "zm", text) -> true when the file was written.
static int LUI_ServerBrowser_LeaderboardSave(lua_State *L)
{
    if (hks_gettop(L) != 2 || hks_lua_type(L, 1) != HKS_TSTRING || hks_lua_type(L, 2) != HKS_TSTRING) return 0;
    const char *mode = hks_tolstring(L, hks_index2adr(L, 1), (size_t *)0);
    const char *text = hks_tolstring(L, hks_index2adr(L, 2), (size_t *)0);
    hks_pushboolean(L, UNC_LeaderboardFileWrite_NotRetail(mode, text) != 0);
    return 1;
}
