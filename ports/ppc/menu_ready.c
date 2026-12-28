/* F116: is the menu script loaded in the game's menu VM right now.

   Why it is asked: every menu of ours (the UNC lobbies among them) is defined by modsmenu.lua. The inherited loader
   runs that script on the first frame after the game has made a menu VM. The game makes a new VM whenever it moves
   between the front end and a match, and it can act on the new one before that frame: after a match it asks the new
   front end to open the lobby straight away. Code that names one of our menus to the game has to know whether the
   script has run in the VM that is there now (host_index.c, unc_return_setup).

   Two entry hooks, each at the game routine's first instruction:
   - LUI_ForceLoadLuaFile(name, VM): the game's own routine runs first. When it succeeds and the name is exactly
     "modsmenu.lua", that VM is remembered as the one the script is loaded in.
   - LUI_Shutdown(): the routine that closes the menu VM (and the only caller of lua_close on it). The remembered VM
     is forgotten first, then the game's own routine runs.

   menu_script_ready() is true when a VM is remembered and the game's menu VM (the word at 0x1016006c) is that one.
   A new VM at the same address cannot pass for the old one: the old one was closed through LUI_Shutdown. */
extern int saved_lui_load(const char*name,void*state);
extern void saved_lui_shutdown(void);
extern void*native_lui_state;                 /* the game's menu VM, 0 while there is none */

static void*script_state;

static int menu_script(const char*name){
 static const char want[]="modsmenu.lua";
 unsigned i=0;
 for(;want[i];++i)if(name[i]!=want[i])return 0;
 return !name[i];
}
int unc_lui_load(const char*name,void*state){
 extern void atlas_enter(void);
 if(state && name && menu_script(name))atlas_enter();
 int ok=saved_lui_load(name,state);
 if(ok&&state&&name&&menu_script(name))script_state=state;
 return ok;
}
void unc_lui_shutdown(void){
 extern void atlas_detach(void);
 atlas_detach();
 script_state=0;
 saved_lui_shutdown();
}
int menu_script_ready(void){
 return script_state&&native_lui_state==script_state;
}
