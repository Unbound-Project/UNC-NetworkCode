// T6Index.ClaimTokens(index, tokens) -> 1 claimed, 0 already claimed/unavailable, -1 no profile.
static int LUI_ServerBrowser_ClaimTokens(lua_State *L)
{
    if (hks_gettop(L) != 2 || hks_lua_type(L, 1) != HKS_TNUMBER || hks_lua_type(L, 2) != HKS_TNUMBER) return 0;
    const int index = (int)hks_tonumber_obj(L, hks_index2adr(L, 1));
    const int tokens = (int)hks_tonumber_obj(L, hks_index2adr(L, 2));
    hks_pushnumber(L, (float)UNC_ClaimAchievementTokens(index, tokens));
    return 1;
}

// T6Index.TokensClaimed(index) -> true when this achievement was already redeemed.
static int LUI_ServerBrowser_TokensClaimed(lua_State *L)
{
    if (hks_gettop(L) != 1 || hks_lua_type(L, 1) != HKS_TNUMBER) return 0;
    hks_pushboolean(L, UNC_AchievementTokenMarkerRead_NotRetail((int)hks_tonumber_obj(L, hks_index2adr(L, 1))) != 0);
    return 1;
}
