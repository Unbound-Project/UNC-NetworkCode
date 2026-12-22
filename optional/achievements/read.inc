static int LUI_ServerBrowser_Achievement(lua_State *L)
{
    if (hks_gettop(L) != 1 || hks_lua_type(L, 1) != HKS_TNUMBER) return 0;
    double index = hks_tonumber_obj(L, hks_index2adr(L, 1));
    if (!(index >= 1 && index <= ACH_COUNT) || index != (int)index) return 0;
    bool earned = false;
    const char *name = UNC_GetAchievement((int)index - 1, &earned);
    if (!name) return 0;
    hks_pushstring(L, name);
    hks_pushboolean(L, earned);
    return 2;
}
