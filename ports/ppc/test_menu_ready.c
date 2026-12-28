/* Host test of menu_ready.c (F116). The game's two routines are stand-ins: the loader answers what the test tells it,
   and the shutdown clears the game's menu VM word, as the game's does. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu_ready.c"

void*native_lui_state;
static int load_answer=1,loads,shutdowns,ready_during_shutdown;
static const char*loaded_name;
int saved_lui_load(const char*name,void*state){(void)state;++loads;loaded_name=name;return load_answer;}
void saved_lui_shutdown(void){++shutdowns;ready_during_shutdown=menu_script_ready();native_lui_state=0;}

int main(void){
 int a,b;void*first=&a,*second=&b;
 /* nothing loaded yet, with or without a menu VM */
 assert(!menu_script_ready());
 native_lui_state=first;assert(!menu_script_ready());
 /* another file, a failed load and a load with no VM do not count; the game's routine always runs and its answer is passed on */
 assert(unc_lui_load("ffotd.lua",first)==1&&!menu_script_ready()&&loads==1&&!strcmp(loaded_name,"ffotd.lua"));
 assert(unc_lui_load("modsmenu.luac",first)==1&&unc_lui_load("modsmenu.lu",first)==1&&unc_lui_load("Modsmenu.lua",first)==1&&!menu_script_ready());
 load_answer=0;assert(unc_lui_load("modsmenu.lua",first)==0&&!menu_script_ready());
 load_answer=1;assert(unc_lui_load("modsmenu.lua",0)==1&&unc_lui_load(0,first)==1&&!menu_script_ready()&&loads==7);
 /* the script loaded into the game's menu VM */
 assert(unc_lui_load("modsmenu.lua",first)==1&&menu_script_ready());
 assert(unc_lui_load("mods/x/custom.lua",first)==1&&menu_script_ready());              /* a later file changes nothing */
 /* only while the game's VM is that one */
 native_lui_state=second;assert(!menu_script_ready());
 native_lui_state=0;assert(!menu_script_ready());
 native_lui_state=first;assert(menu_script_ready());
 /* closing the VM forgets it before the game's routine runs; a new VM at the same address is not the old one */
 unc_lui_shutdown();assert(shutdowns==1&&!ready_during_shutdown&&!menu_script_ready());
 native_lui_state=first;assert(!menu_script_ready());
 assert(unc_lui_load("modsmenu.lua",first)==1&&menu_script_ready());
 /* a script loaded into a VM that is not the game's current one */
 unc_lui_shutdown();native_lui_state=second;
 assert(unc_lui_load("modsmenu.lua",first)==1&&!menu_script_ready());
 native_lui_state=first;assert(menu_script_ready());
 puts("PASS: menu script ready (F116): load, other files, failed load, another VM, shutdown, same address again");
 return 0;
}

void atlas_enter(void){} void atlas_detach(void){}
