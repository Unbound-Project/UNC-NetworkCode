/* Host test of hud_heat.c (F118). The game's routines are stand-ins: a HUD event is kept as text, a weapon's
   definition is a small buffer with the three fields the code reads, and the two heat routines read the player
   state the way the game's do (the heat as a float, the overheating flag as a byte, 100 or more is overheating).
   The linked PowerPC is run against the game's own routines by verify_hud_heat.py, not here. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "hud_heat.c"

enum{HEAT=0x250,FLAG=0x25c,PS_BYTES=0x400,GUN=1,PARALYZER=2,OFFHAND=3,KNIFE=4};
static U8 defs[8][0x700],state_a[PS_BYTES],state_b[PS_BYTES];
static char events_text[4096];
static int zombies=1,root_ok=1,stock_calls,check_calls,stock_inside,stock_immediate,begins;
void*native_lui_state=(void*)0x1234;
int native_session_zm(void){return zombies;}
static int field(const U8*def,int at){int v;memcpy(&v,def+at,4);return v;}
static void set_field(U8*def,int at,int v){memcpy(def+at,&v,4);}
int native_is_overheat_weapon(const U32*w){return field(defs[*w&7],0x48)!=0;}
const U8*native_bg_weapon_def(const U32*w){return defs[*w&7];}
float native_overheat_percent(const U8*ps,const U32*w){float f;if(!field(defs[*w&7],0x48))return 0.0f;memcpy(&f,ps+HEAT,4);return f;}
int native_weapon_overheating(const U8*ps,const U32*w){float f;if(!field(defs[*w&7],0x48))return 0;memcpy(&f,ps+HEAT,4);return ps[FLAG]||f>=100.0f;}
const char*native_root_name(int controller){return controller?"root1":"root0";}
static void say(const char*s){assert(strlen(events_text)+strlen(s)<sizeof events_text);strcat(events_text,s);}
int native_lui_begin_event(const char*root,const char*name,void*state){
 char b[96];assert(state==native_lui_state);++begins;
 if(!root_ok)return 0;
 snprintf(b,sizeof b,"[%s %s",root,name);say(b);return 1;
}
void native_lui_set_int(const char*key,int value,void*state){char b[64];assert(state==native_lui_state);snprintf(b,sizeof b," %s=%d",key,value);say(b);}
void native_lui_set_bool(const char*key,int value,void*state){char b[64];assert(state==native_lui_state&&(value==0||value==1));snprintf(b,sizeof b," %s=%s",key,value?"true":"false");say(b);}
void native_lui_end_event(void*state){assert(state==native_lui_state);say("]");}
void saved_hud_update_ammo(int controller,const U8*ps,const U32*weapon,int immediate){char b[64];(void)ps;++stock_calls;snprintf(b,sizeof b,"{game ammo c=%d w=%u imm=%d}",controller,*weapon,immediate);say(b);}
static U32 current(const U8*ps){U32 w;memcpy(&w,ps+PS_WEAPON,4);return w;}
/* the game's weapon check: when the ammo or the weapon changed it calls the ammo update, which is our hook */
void native_hud_check_weapons(int controller,const U8*before,const U8*now){
 (void)before;++check_calls;say("<check>");
 if(stock_inside){U32 w=current(now);unc_hud_update_ammo(controller,now,&w,stock_immediate);}
}
static void set_state(U8*ps,U32 weapon,float heat,int flag){memset(ps,0,PS_BYTES);memcpy(ps+PS_WEAPON,&weapon,4);memcpy(ps+HEAT,&heat,4);ps[FLAG]=(U8)flag;}
static const char*take(void){static char out[4096];strcpy(out,events_text);events_text[0]=0;return out;}
static const char*ammo(int controller,U8*ps,U32 weapon,int immediate){unc_hud_update_ammo(controller,ps,&weapon,immediate);return take();}
static const char*check(int controller){unc_hud_check_weapons(controller,state_a,state_b);return take();}

int main(void){
 set_field(defs[PARALYZER],0x48,1);
 set_field(defs[OFFHAND],0x48,1);set_field(defs[OFFHAND],0x64,4);
 set_field(defs[KNIFE],0x64,4);
 assert(!strcmp(hud_heat_status(),"events=0 ammo=0 heat=0 noroot=0 last=-"));

 /* ---- the ammo update ---- */
 set_state(state_a,GUN,0,0);
 assert(!strcmp(ammo(0,state_a,GUN,1),"{game ammo c=0 w=1 imm=1}")&&stock_calls==1&&!begins);            /* any other weapon: the game's routine, with its arguments */
 set_state(state_a,PARALYZER,42.7f,0);
 assert(!strcmp(ammo(0,state_a,PARALYZER,1),"[root0 hud_update_overheat immediate=true controller=0 heatPercent=42 overheat=false]")&&stock_calls==1);
 assert(!strcmp(ammo(0,state_a,PARALYZER,0),"[root0 hud_update_overheat controller=0 heatPercent=42 overheat=false]"));   /* immediate only when asked for */
 assert(!strcmp(ammo(1,state_a,PARALYZER,0),"[root1 hud_update_overheat controller=1 heatPercent=42 overheat=false]"));   /* the controller's own HUD */
 assert(!strcmp(ammo(0,state_a,0x500|PARALYZER,0),"[root0 hud_update_overheat controller=0 heatPercent=42 overheat=false]"));   /* a weapon with attachment bits: its low byte is the weapon */
 assert(stock_calls==1&&!strcmp(hud_heat_status(),"events=4 ammo=4 heat=0 noroot=0 last=2:42:0"));
 /* the whole part, held to 0..100; overheating by the flag, or by 100 */
 set_state(state_a,PARALYZER,99.99f,0);assert(strstr(ammo(0,state_a,PARALYZER,0),"heatPercent=99 overheat=false]"));
 set_state(state_a,PARALYZER,100.0f,0);assert(strstr(ammo(0,state_a,PARALYZER,0),"heatPercent=100 overheat=true]"));
 set_state(state_a,PARALYZER,250.0f,0);assert(strstr(ammo(0,state_a,PARALYZER,0),"heatPercent=100 overheat=true]"));
 set_state(state_a,PARALYZER,-5.0f,0);assert(strstr(ammo(0,state_a,PARALYZER,0),"heatPercent=0 overheat=false]"));
 set_state(state_a,PARALYZER,61.0f,1);assert(strstr(ammo(0,state_a,PARALYZER,0),"heatPercent=61 overheat=true]"));
 assert(!strcmp(hud_heat_status(),"events=9 ammo=9 heat=0 noroot=0 last=2:61:1"));
 /* not a Zombies session: the game's routine, for every weapon */
 zombies=0;assert(!strcmp(ammo(0,state_a,PARALYZER,1),"{game ammo c=0 w=2 imm=1}")&&stock_calls==2);zombies=1;
 /* no weapon, and a weapon number whose low byte is 0: the game's routine (it leaves at once) */
 assert(!strcmp(ammo(0,state_a,0,0),"{game ammo c=0 w=0 imm=0}")&&!strcmp(ammo(0,state_a,0x100,0),"{game ammo c=0 w=256 imm=0}")&&stock_calls==4);
 /* a specific-use offhand weapon: the game's routine sends nothing for it, so it is left to that routine; with the byte set it is a weapon like another */
 set_state(state_a,OFFHAND,30.0f,0);
 assert(!strcmp(ammo(0,state_a,OFFHAND,0),"{game ammo c=0 w=3 imm=0}")&&stock_calls==5);
 defs[OFFHAND][0x637]=1;assert(strstr(ammo(0,state_a,OFFHAND,0),"hud_update_overheat controller=0 heatPercent=30"));defs[OFFHAND][0x637]=0;
 assert(!strcmp(ammo(0,state_a,KNIFE,0),"{game ammo c=0 w=4 imm=0}"));                                   /* an offhand weapon that is no overheat weapon */
 /* no live HUD root: nothing is added to an event that was not begun */
 {U32 b=(U32)begins;set_state(state_a,PARALYZER,10.0f,0);root_ok=0;assert(!strcmp(ammo(0,state_a,PARALYZER,1),"")&&(U32)begins==b+1);root_ok=1;}
 assert(!strcmp(hud_heat_status(),"events=10 ammo=11 heat=0 noroot=1 last=3:30:0"));

 /* ---- the weapon check of a new snapshot ---- */
 {int s=stock_calls;
  set_state(state_a,PARALYZER,42.2f,0);set_state(state_b,PARALYZER,42.2f,0);
  assert(!strcmp(check(0),"<check>")&&check_calls==1);                                                   /* the game's check runs; nothing moved: nothing more */
  set_state(state_b,PARALYZER,42.9f,0);assert(!strcmp(check(0),"<check>"));                              /* within one percent */
  set_state(state_b,PARALYZER,43.0f,0);
  assert(!strcmp(check(0),"<check>[root0 hud_update_overheat controller=0 heatPercent=43 overheat=false]"));   /* a percent passed: the new state's heat, after the game's check, never "immediate" */
  set_state(state_a,PARALYZER,43.0f,0);set_state(state_b,PARALYZER,41.5f,0);
  assert(strstr(check(0),"heatPercent=41 overheat=false]"));                                             /* cooling counts as well */
  set_state(state_a,PARALYZER,60.0f,0);set_state(state_b,PARALYZER,60.0f,1);
  assert(strstr(check(1),"[root1 hud_update_overheat controller=1 heatPercent=60 overheat=true]"));      /* the flag alone */
  set_state(state_a,PARALYZER,60.0f,1);set_state(state_b,PARALYZER,60.0f,0);
  assert(strstr(check(0),"heatPercent=60 overheat=false]"));
  /* the game's check sent the heat itself (the ammo moved too): one event, not two */
  set_state(state_a,PARALYZER,10.0f,0);set_state(state_b,PARALYZER,20.0f,0);stock_inside=1;stock_immediate=0;
  assert(!strcmp(check(0),"<check>[root0 hud_update_overheat controller=0 heatPercent=20 overheat=false]"));
  /* ... and when that one found no live root, no second attempt in the same snapshot */
  {U32 b=(U32)begins;root_ok=0;assert(!strcmp(check(0),"<check>")&&(U32)begins==b+1);root_ok=1;}
  /* a switch to the overheat weapon: the game's check calls the ammo update with "immediate" */
  set_state(state_a,GUN,0,0);set_state(state_b,PARALYZER,5.0f,0);stock_immediate=1;
  assert(!strcmp(check(0),"<check>[root0 hud_update_overheat immediate=true controller=0 heatPercent=5 overheat=false]"));
  stock_inside=0;
  /* the weapon changed and the game's check sent nothing: the heat is sent all the same */
  assert(!strcmp(check(0),"<check>[root0 hud_update_overheat controller=0 heatPercent=5 overheat=false]"));
  /* the new state's weapon is no overheat weapon: nothing, whatever the old one was */
  set_state(state_a,PARALYZER,50.0f,0);set_state(state_b,GUN,0,0);assert(!strcmp(check(0),"<check>"));
  stock_inside=1;stock_immediate=1;assert(!strcmp(check(0),"<check>{game ammo c=0 w=1 imm=1}"));stock_inside=0;   /* ... and its ammo event is the game's */
  /* a specific-use offhand overheat weapon: nothing here either, as in the ammo update */
  set_state(state_a,OFFHAND,1.0f,0);set_state(state_b,OFFHAND,9.0f,0);assert(!strcmp(check(0),"<check>"));
  /* not a Zombies session */
  set_state(state_a,PARALYZER,10.0f,0);set_state(state_b,PARALYZER,90.0f,1);zombies=0;assert(!strcmp(check(0),"<check>"));zombies=1;
  assert(stock_calls==s+1&&check_calls==14);
 }
 assert(!strcmp(hud_heat_status(),"events=17 ammo=14 heat=5 noroot=2 last=2:5:0"));
 puts("PASS: an overheat weapon's heat for the HUD (F118): hud_update_overheat in place of the ammo event in a Zombies session, the game's routine for every other weapon and session, the heat as a whole percent, one event per percent passed or flag change after the game's weapon check, never two in one snapshot, counters");
 return 0;
}
