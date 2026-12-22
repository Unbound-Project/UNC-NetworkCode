#include "client_kennel.h"

static int LUI_ServerBrowser_KennelReady(lua_State *L)
{
    hks_pushboolean(L, Content_KennelReady());
    return 1;
}
