"""Install the optional T6 platform icons into a separate engine source tree."""
from pathlib import Path
import argparse

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('checkout', type=Path, help='Separate T6 source checkout')
parser.add_argument('--check', action='store_true', help='Check source compatibility without writing files')
root = parser.parse_args()
check = root.check
root = root.checkout.resolve()
here = Path(__file__).resolve().parent
shared = here.parent
mods = 'Game/Client/Executable/modules/'
changes = {}
def edit(path, old, new):
    path = root / path
    data = changes.get(path, path.read_bytes())
    data = data.replace(b'\r\n', b'\n')
    if new.encode() in data:
        return
    if data.count(old.encode()) != 1:
        raise SystemExit(f'Unexpected source in {path}: {old}')
    changes[path] = data.replace(old.encode(), new.encode())

def before(path, anchor, addition):
    edit(path, anchor, addition + '\n' + anchor)

inc = '#include "unc_badges.h"\n'
before('Engine/src/CIL_library/sys_platform_io.cpp', '// ===== 006a1140: SEH_GetBindingForDirective', inc)
before('Engine/src/CIL_library/sys_platform_io.cpp', '  iVar3 = UI_GetKeyBindingLocalizedString(localClientNum,directive,result,0);', '''
  if (const UncBadge *badge = UncFindBadge(directive,true)) {
    I_strncpyz(result,(char *)badge->token,256);
    return;
  }''')
gfx = 'Engine/src/gfx/gfx_d3d_r_fonticon.cpp'
before(gfx, '// ===== 008a5e90: R_GetFontIconEntryInfo', inc)
before(gfx, '  pFVar2 = R_GetFontAliasEntry(fontIconName);', '''
  if (const UncBadge *badge = UncFindBadge(fontIconName,true)) {
    Material *m = Material_Register_FastFile((char *)badge->material,0,false,-1);
    if (m && m != rgp.defaultMaterial) {
      *iconShader = m;
      *iconHeight = badge->aspect > 1.45f ? .98f / badge->aspect : .72f;
      *iconWidth = *iconHeight * badge->aspect;
    } else {
      *iconShader = rgp.whiteMaterial;
      *iconWidth = *iconHeight = 0.f;
    }
    return;
  }''')
dv = 'Engine/src/common/dvar_cmds.cpp'
edit(dv, '"PS3", "X360", "UNK"};', '"PS3", "X360", "IOS", "VITA", "UNK"};')
before(dv, '/* What a code looks like on screen', '''
extern "C" const char *UNC_BadgeForName(const char *name, const char *id);
''')
before(dv, 'extern "C" void T6_ParsePlatformCommand(void)', inc + '''
extern "C" const char *T6_LocalPlatformCode(void);
extern "C" const char *UNC_BadgeForName(const char *name, const char *id)
{
  if (!name || !*name) return name;
  const UncBadge *b = UncFindBadge(id,false);
  return b ? va((char *)"%s %s",name,b->token) : name;
}

extern "C" const char *UNC_ScoreName(const char *name, int slot, int self)
{
  if (slot < 0 || slot >= 18) return name;
  return UNC_BadgeForName(name,slot == self ? T6_LocalPlatformCode() : g_t6ClientPlatform[slot]);
}

extern "C" const char *UNC_LobbyName(const char *name, int local, int wiiu)
{
  if (!local) return wiiu ? UNC_BadgeForName(name,"WIIU") : name;
  dvar_t *preview = Dvar_FindVar((char *)"unc_badge_preview");
  return UNC_BadgeForName(name,preview ? Dvar_GetString(preview) : T6_LocalPlatformCode());
}
''')
edit(dv,'void T6_ParsePlatformCommand(void)\n{','void T6_ParsePlatformCommand(void)\n{\n  memset((uchar *)g_t6ClientPlatform,0,sizeof(g_t6ClientPlatform));')
cg = 'Game/Client/Modules/cg_main_mp.cpp'
init = 'void __cdecl CG_Init(LocalClientNum_t param_1,int param_2,int param_3,ClientNum_t param_4)\n\n{'
edit(cg,init,'extern "C" char g_t6ClientPlatform[18][5];\n'+init+'\n  if (!param_1) memset((uchar *)g_t6ClientPlatform,0,sizeof(g_t6ClientPlatform));')
net = mods+'net_direct_pc/net_direct_client.cpp'
before(net,'// One roster line,', '''
extern "C" int UNC_IsWiiULobbyMember(int n)
{
    if (n < 0 || n >= 18) return 0;
    netadr_t *a = &g_lobbyData.partyMembers[n].platformAddr.netAddr;
    return NET_IsDirectAdr_NotRetail(a) && NetDirect_IsWiiUPeer(a->field0_0x0.inaddr,a->port);
}
''')
lobby = mods+'lui_cod_pc/lui_cod_functions_lobby_players_mp.cpp'
before(lobby,'extern "C" void LUI_CoD_CreateMemberTable(','''extern "C" const char *UNC_LobbyName(const char *, int, int);
extern "C" int UNC_IsWiiULobbyMember(int);''')
edit(lobby,'LUI_SetTableString("gamertag", text, LUI_luaVM);','LUI_SetTableString("gamertag", UNC_LobbyName(text,isLocal,!isLocal && UNC_IsWiiULobbyMember(clientNum)), LUI_luaVM);')
for file, self_id in [('lui_cod_ingame_player_list_client','cgArray[localClientNum].clientNum'),('lui_cod_seam_client','cgArray[0].clientNum')]:
    path = mods+'lui_cod_pc/'+file+'.cpp'
    before(path,'extern "C" const char *T6_PlatformPrefix(int clientNum);','extern "C" const char *UNC_ScoreName(const char *, int, int);')
    anchor = '    name = va((char *)"%s%s", T6_PlatformPrefix(row->clientNum), name);'
    if file == 'lui_cod_seam_client':
        anchor = "    if (*T6_PlatformPrefix(row->clientNum) != '\\0') " + anchor.strip()
    edit(path,anchor,'    name = UNC_ScoreName(name,row->clientNum,'+self_id+');')
lua = mods+'lui_pc/server_browser/pc_index_browser.lua'
inject = mods+'lui_pc/lui_inject_server_browser.cpp'
# Optional final field. Older histories stop at hostname, older readers skip trailing fields.
edit(net,'TAB <mapname> TAB <hostname>', 'TAB <mapname> TAB <hostname> [TAB <platform>]')
edit(net,'    char hostname[64];\n} NetDirectRecent;', '    char hostname[64];\n    char platform[12];\n} NetDirectRecent;')
for field, extra in [
    ('NetDirect_RecentField(r->hostname, (int)sizeof(r->hostname), &p);','        '),
    ('NetDirect_RecentValue(entry.hostname, (int)sizeof(entry.hostname), netdirect_browser[i].info, "hostname");','    '),
    ('I_strncpyz(mapname, netdirect_recent[i].mapname, mapnameSize);','        '),
]:
    other = field.replace('hostname','platform').replace('"platform"','"plat"').replace('mapname','platform')
    edit(net,field,field+'\n'+extra+other)
edit(net,r'"%s\t%s\t%s\t%s\t%s\n", netdirect_recent[i].mode',r'"%s\t%s\t%s\t%s\t%s\t%s\n", netdirect_recent[i].mode')
edit(net,'netdirect_recent[i].hostname);','netdirect_recent[i].hostname, netdirect_recent[i].platform);')
for source in [net,inject]:
    sig = 'int gametypeSize, char *mapname, int mapnameSize)'
    edit(source,sig,sig[:-1]+', char *platform, int platformSize)')
edit(inject,'static int LUI_ServerBrowser_Recent(lua_State *L)\n{','static int LUI_ServerBrowser_Recent(lua_State *L)\n{\n    char platform[12];')
edit(inject,'(int)sizeof(gametype), mapname, (int)sizeof(mapname)))','(int)sizeof(gametype), mapname, (int)sizeof(mapname), platform, (int)sizeof(platform)))')
edit(inject,'hks_pushstring(L, mapname);\n    return 4;', 'hks_pushstring(L, mapname);\n    hks_pushstring(L, platform);\n    return 5;')
before(lua,'local function platText(s)',(shared/'host-icons.lua').read_text().strip())
edit(lua,'if s.plat~="" and s.plat~="pc" then name=name.."  ["..platText(s).."]" end',
     'local icon=IX.hostPrefix(s)\n\t\tif icon=="" and s.plat~="" then name=name.."  ["..platText(s).."]" end')
edit(lua,'local values={"","",cut(name,30),mapText(s)', '''if icon ~= "" then
            local _, _, right = GetTextDimensions(icon, CoD.UnboundPCServerListButton.Font,
                CoD.UnboundPCServerListButton.TextHeight)
            moddedReserve = moddedReserve + math.abs(right) + 2
        end
        local values={"","",name,mapText(s)''')
before(lua,'\t\t\t\tif c == 3 and s.modded then text = text ..','\t\t\t\tif c == 3 then text = icon .. text end')
edit(lua,'(s.lock and "[PIN] " or "") .. s.host ..','(s.lock and "[PIN] " or "") .. IX.hostPrefix(s) .. s.host ..')
edit(lua,'local function quickHostName(text)','local function quickHostName(text, icon)')
edit(lua,'GetTextDimensions(value, CoD.fonts.Default, 23)','GetTextDimensions(icon .. value, CoD.fonts.Default, 23)')
edit(lua,'b.name:setText(quickHostName(s.host))','local icon = IX.hostPrefix(live or s)\n\t\tb.name:setText(icon .. quickHostName(s.host, icon))')
edit(lua,'if live and platText(live) ~= "" then','if icon == "" and live and platText(live) ~= "" then')
edit(lua,'local id, name, gametype, map = T6Index.Recent(i)','local id, name, gametype, map, platform = T6Index.Recent(i)')
edit(lua,'show(p.recent[n], {host = name, map =','show(p.recent[n], {host = name, plat = platform, map =')
for host in ('s.host','s.host or ""'):
    old = '"Joining "..string.sub('+host+',1,24)'
    edit(lua,old,old.replace('..string.sub','..IX.hostPrefix(s)..string.sub'))
marker = '-- Append inside pc_index_browser.lua'
preview = (here/'preview.lua').read_text().strip()
text = (root/lua).read_text()
start = preview.splitlines()[0]
if start in text:
    edit(lua,text[text.index(start):text.index(marker)],preview+'\n')
else:
    before(lua,marker,preview)
changes[root/'Engine/Include/unc_badges.h'] = (shared/'unc_badges.h').read_bytes()
for path, data in changes.items():
    if not path.exists() or path.read_bytes() != data:
        if not check:
            path.write_bytes(data)
        print(path.name)
