/* F118: an overheat weapon's heat goes to the HUD, in a Zombies session.

   The Zombies HUD scripts treat a weapon whose WeaponDef has overheatWeapon set (the Paralyzer; Tranzit's Jet Gun)
   as a weapon without a clip: on hud_update_weapon they hide the ammo digits, and they wait for an event named
   hud_update_overheat with the fields heatPercent (a whole number) and overheat (a boolean). The console's game
   has no such event. Its LUI_CoD_HUD_UpdateAmmo sends hud_update_ammo for every weapon, and that event's handler
   draws the clip digits again: after every weapon switch and every shot the Paralyzer showed "1/1" or "0/1"
   (the PM's paralyzer-hud lane, PACKET_pm/PARALYZER_HUD_20261129). The Multiplayer game on PC has the console's
   shape, so nothing changes outside a Zombies session.

   Two places:
   - unc_hud_update_ammo      entry hook on LUI_CoD_HUD_UpdateAmmo(controller, player state, weapon, immediate),
                              which the game calls from LUI_CoD_HUD_UpdateWeapon, LUI_CoD_HUD_ForceRefresh and its
                              weapon check. For an overheat weapon: hud_update_overheat, and the game's routine is
                              not run. Every other weapon: the game's routine, untouched.
   - unc_hud_check_weapons    stands at LUI_CoD_HUD_UpdateFromSnapshot's one call of the weapon check
                              (controller, the player state the HUD last saw, the new one). The game's check runs
                              first. Heat moves without the ammo moving, so afterwards, when that check sent no
                              heat itself and the new state's current weapon is an overheat weapon, the event is
                              sent if the weapon changed, or its whole-percent heat or its overheating flag differs
                              between the two states. At most one event for each percent the heat passes.

   The game's two heat routines answer for the player state's CURRENT weapon whatever weapon they are given; the
   given one only decides "is an overheat weapon". Both places hand them the current weapon or the weapon the game
   is updating the HUD for, which the game makes the current one.

   A weapon the game's routine sends nothing for (a specific-use offhand weapon: WeaponDef+0x64 == 4 with the byte
   at +0x637 clear) is left to the game's routine in both places.

   Not done: hud_update_fuel for a fuel-tank weapon. It stays on hud_update_ammo. */
#include "endpoint.h"
extern int native_session_zm(void);
extern int native_is_overheat_weapon(const U32*weapon);                    /* BG_IsOverheatingWeapon: WeaponDef+0x48 != 0 */
extern int native_weapon_overheating(const U8*ps,const U32*weapon);        /* BG_PlayerWeaponOverheating */
extern float native_overheat_percent(const U8*ps,const U32*weapon);        /* BG_PlayerWeaponOverheatPercent */
extern const U8*native_bg_weapon_def(const U32*weapon);
extern const char*native_root_name(int controller);                        /* LUI_CoD_GetRootNameForController */
extern int native_lui_begin_event(const char*root,const char*name,void*state);
extern void native_lui_set_int(const char*key,int value,void*state),native_lui_set_bool(const char*key,int value,void*state);
extern void native_lui_end_event(void*state);
extern void*native_lui_state;                                              /* the game's menu VM */
extern void saved_hud_update_ammo(int controller,const U8*ps,const U32*weapon,int immediate);
extern void native_hud_check_weapons(int controller,const U8*before,const U8*now);
enum{PS_WEAPON=0x1b8,DEF_OFFHAND_SLOT=0x64,DEF_SPECIFIC_USE=0x637,OFFHAND_SPECIFIC_USE=4};

static U32 attempts,events,from_ammo,from_heat,no_root,last_weapon,last_percent,last_flag;
static int have_last;
static char status_text[96];

/* A Zombies session, a weapon, its WeaponDef says overheat weapon, and the game's routine would send an ammo event for it. */
static int heat_weapon(U32 weapon){
 if(!weapon||!(weapon&0xff)||!native_session_zm()||!native_is_overheat_weapon(&weapon))return 0;
 const U8*def=native_bg_weapon_def(&weapon);
 return *(const int*)(def+DEF_OFFHAND_SLOT)!=OFFHAND_SPECIFIC_USE||def[DEF_SPECIFIC_USE]!=0;
}
/* The heat as the scripts want it: a whole number, 0 to 100. */
static int percent_of(const U8*ps,U32 weapon){
 float heat=native_overheat_percent(ps,&weapon);
 if(!(heat>0.0f))return 0;
 if(heat>=100.0f)return 100;
 return (int)heat;
}
static int overheating(const U8*ps,U32 weapon){return native_weapon_overheating(ps,&weapon)!=0;}
static void publish(int controller,const U8*ps,U32 weapon,int immediate){
 int percent=percent_of(ps,weapon),flag=overheating(ps,weapon);
 ++attempts;
 if(!native_lui_begin_event(native_root_name(controller),"hud_update_overheat",native_lui_state)){++no_root;return;}
 if(immediate)native_lui_set_bool("immediate",1,native_lui_state);          /* as the game's ammo event: there only when asked for */
 native_lui_set_int("controller",controller,native_lui_state);
 native_lui_set_int("heatPercent",percent,native_lui_state);
 native_lui_set_bool("overheat",flag,native_lui_state);
 native_lui_end_event(native_lui_state);
 ++events;last_weapon=weapon&0xff;last_percent=(U32)percent;last_flag=(U32)flag;have_last=1;
}

/* LUI_CoD_HUD_UpdateAmmo, entry hook. */
void unc_hud_update_ammo(int controller,const U8*ps,const U32*weapon,int immediate){
 U32 w=*weapon;
 if(heat_weapon(w)){++from_ammo;publish(controller,ps,w,immediate);return;}
 saved_hud_update_ammo(controller,ps,weapon,immediate);
}
/* LUI_CoD_HUD_UpdateFromSnapshot's call of the game's weapon check. */
void unc_hud_check_weapons(int controller,const U8*before,const U8*now){
 U32 seen=attempts;
 native_hud_check_weapons(controller,before,now);
 U32 w=*(const U32*)(now+PS_WEAPON);
 if(attempts!=seen||!heat_weapon(w))return;                                 /* the game's check sent the heat itself, or no heat to send */
 if(*(const U32*)(before+PS_WEAPON)==w&&percent_of(before,w)==percent_of(now,w)&&overheating(before,w)==overheating(now,w))return;
 ++from_heat;publish(controller,now,w,0);
}

/* For the support log: events sent, how many came from an ammo update and how many from a heat change, attempts
   with no live HUD root, and the last one sent as weapon index:percent:overheating. */
static char*number(char*p,U32 v){char t[10];int n=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)*p++=t[--n];return p;}
static char*text(char*p,const char*s){while(*s)*p++=*s++;return p;}
const char*hud_heat_status(void){
 char*p=status_text;
 p=number(text(p,"events="),events);p=number(text(p," ammo="),from_ammo);p=number(text(p," heat="),from_heat);p=number(text(p," noroot="),no_root);
 p=text(p," last=");
 if(have_last){p=number(p,last_weapon);*p++=':';p=number(p,last_percent);*p++=':';p=number(p,last_flag);}
 else *p++='-';
 *p=0;
 return status_text;
}
