#include "unc_badges.h"
/* F121: what UNC's profile means to the game (step 3 of UNC_PROGRESSION_PORT_SCOPE_20261129/SCOPE.md).

   1. Item locks, for the local player only. The game treats every item as unlocked and free outside a public online
      match (BG_UnlockablesAllItemsUnlocked, BG_UnlockablesAllItemsFree), which is what a UNC session is to it. With
      UNC's "earned" profile mounted the local player's own stats are judged by the game's real rules (rank, Prestige,
      purchases with unlock tokens); with the "unlock-all" profile everything is open, as before. This is decided by
      whose stats are being judged, never by the session: a host judging another player's stats, and the tables it
      builds from them, are the game's own in every case, so nobody's loadout is refused by a host for being locked.
      Nine calls of the two routines are rerouted, chosen by what they hold when they call:
        by buffer      unc_unlocked_for_buffer / unc_free_for_buffer   r3 is the stats being judged
                       (BG_UnlockablesIsItemLockedFromBuffer, BG_UnlockablesIsItemPurchasedFromBuffer, and
                       BG_UnlockablesIsItemPurchased once it holds the buffer)
        by controller  unc_free_for_controller                         r3 is the controller (BG_UnlockablesIsItemPurchased)
        the local view unc_local_all_unlocked / unc_local_all_free     no argument: the menu scripts' two questions,
                       the item cost, and the purchase command, all of which are the local player's
      F148 checks attachment levels in the editor and class validation against the same live local weapon XP.
      Camos and calling cards do not use the attachment test.

   2. Prestige, as the Windows build does it (LiveStats_UNCPrestige): at the top XP of the earned profile and below the
      last Prestige, in the menus only. PLEVEL up by one; RANKXP, RANK and MINXP 0; MAXXP the first rank's; every item
      unpurchased; the unlock tokens 0; the game's own challenge reset and class-warning reset. Asked for by the menu
      through the dvar ub_unc_prestige_do.

   3. The numbers for the menu, as dvars, when they change: ub_unc_level (1..55, the displayed level),
      ub_unc_prestige, ub_unc_xp, ub_unc_prestige_ok (1 when Prestige can be taken). The earned values remain
      visible when parked behind the sandbox. Only the mounted earned profile can Prestige.

   4. The rank others see, as the Windows build sends it: the userinfo key uncRank = ur1.<level 1..55>.<Prestige 0..11>
      (unc_rank_token, added to the info string by userinfo.c), and on a console that hosts, the same token appended
      as a sixth field to the player's info config string (0x143 + client), where the Windows scoreboard reads it
      (unc_sv_set_player_info, at SV_UserinfoChanged's call of SV_SetConfigstring).

   The lobby and scoreboard scripts draw these values. Weapon XP is awarded in unc_award.c. */
#include "endpoint.h"
extern int Sys_IsMainThread(void),host_enabled(void);
extern void*Dvar_FindVar(const char*);extern const char*mm_dvar_text(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern U32 Sys_Milliseconds(void);
extern volatile U32 active,session_modes;extern U32 unc_native_userinfo_modified;
extern volatile U8 client_ui[];
extern U8*host_clients;
extern U8*unc_profile_stats(int);extern int unc_profile_owner(void),unc_profile_slot(void);
extern const U8*unc_profile_earned(void);
extern int unc_effective_unlock(void),unc_item_xp(const U8*,int);
extern void unc_reset_locked_classes(void);
extern int saved_attachment_locked(int,int,int),saved_attachment_buffer(const U8*,int,int,int,int);
extern int native_attachment_count(int),native_attachment_xp(int,int),native_local_slot(int);
extern const U8*native_gun_row(int,int);
extern int native_item_from_ref(const char*),native_item_unlock_level(int);
extern const char*unc_profile_slot_status(void);
extern int unc_achievement(const char*,int);            /* F125 */
extern int unc_link_session(void);                      /* F126 */
/* the game's */
extern int native_all_unlocked(void),native_all_free(void),native_get_player_stat(int,const char**,const U8*),native_set_player_stat(int,int,const char**,U8*,U32);
extern int native_rank_for_xp(int),native_max_xp(void),native_max_prestige(void),native_max_xp_for_rank(int),native_item_valid(int);
extern int native_set_item_purchased(int,int,int),native_unlock_path(void*,int),native_ddl_set_uint(void*,U32,U8*);
extern void native_prestige_reset_challenges(int),native_clear_class_warning(int),native_sv_set(int,const char*);
extern const char*native_info_value(const char*,const char*),*native_va(const char*,...);
extern U8 native_rank_table[];
/* F123: the client's game state, a host's system info and a player's menu response */
extern const char*native_cl_config_string(int);extern char*native_info_big(int);
extern void native_info_set_big(char*,const char*,const char*),native_sv_argv(int,char*,int),native_sv_get_configstring(int,char*,int),saved_menu_response(void*);
extern volatile U32 native_sv_cmd_args[];

enum{SYSTEM_LINK=2,ONLINE=4,ZOMBIES=16,EARNED=0,UNLOCK_ALL=1,RANK_TABLE_VALID=0xc04,ITEMS=256,UNLOCK_SLOTS=20,
     PLAYER_INFO=0x143,SLOTS=18,SV_CLIENT=0x4e100,SV_USERINFO=0x730,PUBLISH_MS=500,SYSTEM_INFO=1,MENU_NAMES=0x80a,SV_ARGC=0x21};
typedef struct{U32 words[8];}State;
static U32 by_buffer,by_controller,local_view,prestiges,forwarded,last_publish,locks_sent,locks_refused,kicks_refused;
static int shown_level=-2,shown_prestige=-2,shown_ok=-2,shown_owner=-2,shown_xp_kind=-1;static U32 shown_xp;      /* kind: -1 nothing set yet, 0 empty, 1 a number */
static void*request;
static char status_text[320],token_text[24];
static char*put(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*dec(char*p,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}

/* ---- item locks ---- */
static int rules(void){return unc_profile_slot()>=0&&!(session_modes&(ONLINE|ZOMBIES));}
static int ours(const U8*stats){return stats&&(stats==unc_profile_stats(0)||stats==unc_profile_stats(2));}
int unc_unlocked_for_buffer(const U8*stats){
 if(rules()&&ours(stats)){++by_buffer;return unc_profile_slot()==UNLOCK_ALL;}
 return native_all_unlocked();
}
int unc_free_for_buffer(const U8*stats){
 if(rules()&&ours(stats)){++by_buffer;return unc_profile_slot()==UNLOCK_ALL;}
 return native_all_free();
}
int unc_free_for_controller(int controller){
 if(rules()&&controller==unc_profile_owner()){++by_controller;return unc_profile_slot()==UNLOCK_ALL;}
 return native_all_free();
}
int unc_local_all_unlocked(void){
 if(rules()){++local_view;return unc_profile_slot()==UNLOCK_ALL;}
 return native_all_unlocked();
}
int unc_local_all_free(void){
 if(rules()){++local_view;return unc_profile_slot()==UNLOCK_ALL;}
 return native_all_free();
}

/* Native gun levels are eight-byte rows. The first two bytes hold the big-endian XP floor,
   and the seventh identifies the owning item. The capped lookup at INT_MAX selects the last level. */
int unc_gun_cap(int item){
 if((U32)item>=ITEMS||!native_item_valid(item))return 0;
 const U8*row=native_gun_row(item,0x7fffffff);
 return row&&row[6]==item?((int)row[0]<<8)|row[1]:0;
}
static int attachment_locked(int item,int attachment){
 if(unc_effective_unlock()||!attachment)return 0; /* attachment zero is the empty slot */
 if((U32)item>=ITEMS||!native_item_valid(item)||attachment<0||attachment>=native_attachment_count(item))return 1;
 int need=native_attachment_xp(item,attachment);
 const U8*stats=unc_profile_earned();
 return need>0&&(!stats||unc_item_xp(stats,item)<need);
}
int unc_attachment_locked(int controller,int item,int attachment){
 if(rules()&&controller==unc_profile_owner())return attachment_locked(item,attachment);
 return saved_attachment_locked(controller,item,attachment);
}
int unc_attachment_buffer(const U8*stats,int item,int attachment,int prestige,int rank){
 if(rules()&&ours(stats))return attachment_locked(item,attachment);
 return saved_attachment_buffer(stats,item,attachment,prestige,rank);
}

/* ---- the earned profile's numbers ---- */
static const char*const LIST="PlayerStatsList",*const VALUE="StatValue";
static U32 stat(const U8*stats,const char*name){const char*p[3]={LIST,name,VALUE};return (U32)native_get_player_stat(3,p,stats);}
static int set(U8*stats,const char*name,U32 v){const char*p[3]={LIST,name,VALUE};return native_set_player_stat(unc_profile_owner(),3,p,stats,v);}
static int level_of(const U8*stats){
 if(!stats||!native_rank_table[RANK_TABLE_VALID])return 0;
 int xp=(int)stat(stats,"RANKXP");
 if(xp<=0){U32 rank=stat(stats,"RANK");return rank<=54?(int)rank+1:1;}
 int rank=native_rank_for_xp(xp);
 return (U32)rank<=54?rank+1:0;
}
/* The same floor drives both the frontend and the one-time check on loaded earned classes. */
int unc_class_editor_lock(void){
 if(!rules())return -1;
 if(unc_profile_slot()==UNLOCK_ALL)return 0;
 int level=level_of(unc_profile_earned());
 if(!level)return -1;
 int required=5,item=native_item_from_ref("feature_cac");
 if((U32)item<ITEMS&&native_item_valid(item)){
  int threshold=native_item_unlock_level(item)+1;
  if(threshold>required)required=threshold;
 }
 return level<required?required:0;
}
static int can_prestige(const U8*stats){
 if(!stats||!native_rank_table[RANK_TABLE_VALID])return 0;
 int max=native_max_xp(),top=native_max_prestige()-1;
 return max>0&&stat(stats,"RANKXP")>=(U32)max&&top>0&&stat(stats,"PLEVEL")<(U32)top;
}
static int in_match(void){for(U32 i=0;i<4;++i)if(*(volatile U32*)(client_ui+i*0x464+8)==10)return 1;return 0;}
static void prestige(U8*stats){
 int owner=unc_profile_owner();
 U32 before=stat(stats,"PLEVEL");
 if(!set(stats,"PLEVEL",before+1))return;
 set(stats,"RANKXP",0);set(stats,"RANK",0);set(stats,"MINXP",0);set(stats,"MAXXP",(U32)native_max_xp_for_rank(0));
 for(int item=0;item<ITEMS;++item)if(native_item_valid(item))native_set_item_purchased(owner,item,0);
 for(int slot=0;slot<UNLOCK_SLOTS;++slot){State s;if(native_unlock_path(&s,slot))native_ddl_set_uint(&s,0,stats);}
 native_prestige_reset_challenges(owner);
 native_clear_class_warning(owner);
 unc_reset_locked_classes();
 ++prestiges;unc_native_userinfo_modified|=2;
 if(!before)unc_achievement("MP_MISC_2",-1);                  /* F125: the first Prestige, as the Windows build's LiveStats_UNCPrestige */
}
static void number(const char*name,int*shown,int v){
 if(*shown==v)return;
 char b[12];if(v<0)b[0]=0;else dec(b,(U32)v);
 *shown=v;Dvar_SetFromStringByName(name,b);
}
static void publish_match(int);
void unc_progress_frame(void){
 if(!Sys_IsMainThread())return;
 unc_badge_frame();
 U32 now=Sys_Milliseconds();
 if(last_publish&&now-last_publish<PUBLISH_MS)return;
 last_publish=now?now:1;
 int match=in_match();
 publish_match(match);                    /* F123: the match's ranks and team lock, for the in-match menus */
 const U8*stats=unc_profile_earned();
 int menu=stats&&!match&&!active&&!host_enabled()&&unc_profile_slot()==EARNED;
 if(!request)request=Dvar_FindVar("ub_unc_prestige_do");
 const char*s=request?mm_dvar_text(request):0;
 if(s&&s[0]=='1'&&!s[1]){
  /* Consume denied requests too. They must not fire after returning from a match or a sandbox. */
  Dvar_SetFromStringByName("ub_unc_prestige_do","0");
  if(menu&&can_prestige(stats))prestige(unc_profile_stats(0));
 }
 static int shown_cac=-2;
 number("ub_unc_cac_lock",&shown_cac,unc_class_editor_lock());
 int level=stats?level_of(stats):-1,p=stats?(int)stat(stats,"PLEVEL"):-1,ok=stats?menu&&can_prestige(stats):-1;
 U32 xp=stats?stat(stats,"RANKXP"):0;int kind=stats!=0;
 number("ub_unc_level",&shown_level,level);number("ub_unc_prestige",&shown_prestige,p);number("ub_unc_prestige_ok",&shown_ok,ok);
 number("ub_unc_owner",&shown_owner,stats?unc_profile_owner():-1);        /* F123: the controller whose scoreboard row is the profile's own */
 if(kind!=shown_xp_kind||xp!=shown_xp){char b[12];if(stats)dec(b,xp);else b[0]=0;shown_xp=xp;shown_xp_kind=kind;Dvar_SetFromStringByName("ub_unc_xp",b);}
}

/* ---- the rank others see ---- */
static int read_token(const char*s,int*level,int*prestige_out){
 if(!s||s[0]!='u'||s[1]!='r'||s[2]!='1'||s[3]!='.')return 0;
 s+=4;int l=0,p=0,n=0;
 for(;*s>='0'&&*s<='9'&&n<3;++s,++n)l=l*10+*s-'0';
 if(!n||*s!='.')return 0;
 ++s;n=0;
 for(;*s>='0'&&*s<='9'&&n<3;++s,++n)p=p*10+*s-'0';
 if(!n||*s||l<1||l>55||p>11)return 0;
 *level=l;*prestige_out=p;return 1;
}
/* the token of the local player's earned profile in a Multiplayer System Link session, or 0 */
const char*unc_rank_token(void){
 const U8*stats=unc_profile_earned();
 if(!stats||!unc_link_session()||!native_rank_table[RANK_TABLE_VALID])return 0;
 int level=level_of(stats);U32 p=stat(stats,"PLEVEL");
 if(level<1||level>55||p>11)return 0;
 char*q=put(token_text,"ur1.");q=dec(q,(U32)level);*q++='.';dec(q,p);
 return token_text;
}
/* a rank-up or a Prestige: the info string goes out again */
void unc_rank_changed(void){unc_native_userinfo_modified|=2;}
void unc_sv_set_player_info(int index,const char*text){
 int client=index-PLAYER_INFO,level,p;
 if(host_clients&&(U32)client<SLOTS)
  unc_badge_sv_info(client,text&&*text?(const char*)(host_clients+(U32)client*SV_CLIENT+SV_USERINFO):0);
 if(text&&host_clients&&(U32)client<SLOTS&&(session_modes&SYSTEM_LINK)&&!(session_modes&(ONLINE|ZOMBIES))){
  const char*token=native_info_value((const char*)(host_clients+(U32)client*SV_CLIENT+SV_USERINFO),"uncRank");
  if(host_enabled()&&native_local_slot(client))token=unc_rank_token();
  if(read_token(token,&level,&p)){
   ++forwarded;native_sv_set(index,native_va("%s ur1.%d.%d",text,level,p));return;
  }
 }
 native_sv_set(index,text);
}
/* ---- F123: what a match shows of all this ----
   The Windows build's in-match scoreboard asks a native routine for a row's level (the sixth field of the player's info
   config string, ur1.<level>.<Prestige>) and its class menu asks whether the host has locked the teams (the key uncMM of
   the system info config string). The menu script cannot be given new native routines here, so the same answers are
   published as two dvars, twice a second, while this console is in a UNC Multiplayer match (joined through UNC, or
   hosting one):
     ub_unc_ranks    "" when the scoreboard is the game's own business; otherwise "u;" followed by
                     <client>=<level>.<Prestige>; for every player whose info carries a valid token
     ub_unc_mm_lock  1 while the host's system info says uncMM\1, else 0
   The local player's own row is the menu's business (ub_unc_level and ub_unc_prestige, kept current during a match
   since F123), as on Windows. Not done here: the Windows reader also compares the XUID in the string's first field
   with the scoreboard row's; here both come from the same config string of that slot. */
static char ranks_shown[SLOTS*9+4];static int lock_shown=-1;
static const char*sixth_field(const char*s){
 if(!s)return 0;
 for(int i=0;i<5;++i){while(*s==' ')++s;if(!*s)return 0;while(*s&&*s!=' ')++s;}
 while(*s==' ')++s;
 return *s?s:0;
}
static void publish_match(int match){
 char b[sizeof ranks_shown];char*q=b;int lock=0;b[0]=0;
 if(match&&(active||host_enabled())&&unc_link_session()&&!(session_modes&ZOMBIES)){
  q=put(q,"u;");
  for(int c=0;c<SLOTS;++c){
   int level,p;
   if(read_token(sixth_field(native_cl_config_string(PLAYER_INFO+c)),&level,&p)){q=dec(q,(U32)c);*q++='=';q=dec(q,(U32)level);*q++='.';q=dec(q,(U32)p);*q++=';';*q=0;}
  }
  const char*v=native_info_value(native_cl_config_string(SYSTEM_INFO),"uncMM");
  lock=v&&v[0]=='1';
 }
 int same=1;for(U32 i=0;;++i){if(b[i]!=ranks_shown[i]){same=0;break;}if(!b[i])break;}
 if(!same){put(ranks_shown,b);Dvar_SetFromStringByName("ub_unc_ranks",b);}
 if(lock!=lock_shown){lock_shown=lock;Dvar_SetFromStringByName("ub_unc_mm_lock",lock?"1":"0");}
}
/* The host's side of the team lock, as the Windows build's SV_IsUNCMPMatchmaking: a Multiplayer System Link session that
   is not online, with net_matchmaking_playlist set. Both routines below only run on a console that hosts. */
static int teams_locked(void){
 if(!(session_modes&SYSTEM_LINK)||(session_modes&(ONLINE|ZOMBIES)))return 0;
 static void*d;if(!d)d=Dvar_FindVar("net_matchmaking_playlist");
 const char*s=d?mm_dvar_text(d):0;
 return s&&*s;
}
/* SV_WriteConfigStrings builds the system info for every game state it sends (its call at 0x0245e368). The key is added
   there and never stored, as on Windows, so each joining player's game state carries the host's policy of that moment. */
char*unc_info_big(int bits){
 char*value=native_info_big(bits);
 if(value&&teams_locked()){native_info_set_big(value,"uncMM","1");++locks_sent;}
 if(value&&host_enabled()&&(session_modes&SYSTEM_LINK)&&!(session_modes&ONLINE)){
  native_info_set_big(value,"uncVer","1");
  if(!(session_modes&ZOMBIES)&&unc_effective_unlock())native_info_set_big(value,"uncUnlock","1");
 }
 return value;
}
/* Cmd_MenuResponse_f(entity): the player's command "mr <server id> <menu> <response>". With the lock on, a response to
   the team menu, or the response "changeteam" from any menu, goes no further: no script callback and no reply, as on
   Windows. Everything else, class choice among it, is the game's routine. The menu word is a number below 32 for a
   menu the scripts precached (config string 0x80a + number), read the way the game's own routine reads it. The
   scripts' own team assignment at connect does not come through here. */
static int same_word(const char*a,const char*b){for(;;++a,++b){int x=*a,y=*b;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;if(!x)return 1;}}
static int whole(const char*s){while(*s==' '||(*s>=9&&*s<=13))++s;int neg=*s=='-';if(*s=='-'||*s=='+')++s;int n=0;while(*s>='0'&&*s<='9')n=n*10+(*s++-'0');return neg?-n:n;}
void unc_menu_response(void*entity){
 if(teams_locked()&&native_sv_cmd_args[SV_ARGC+native_sv_cmd_args[0]]==4){
  static char menu[0x400],response[0x400];
  native_sv_argv(2,menu,sizeof menu);
  U32 n=(U32)whole(menu);
  if(n<0x20)native_sv_get_configstring(MENU_NAMES+(int)n,menu,sizeof menu);
  native_sv_argv(3,response,sizeof response);
  if(same_word(menu,"team_marinesopfor")||same_word(response,"changeteam")){++locks_refused;return;}
 }
 saved_menu_response(entity);
}
/* ---- F133: no host kick in a UNC matchmaking session ----
   The Windows lane (section 7 of HANDOFF_WIIU_REPLY_F130_LIVE_TEST_20261130.md): in a Find Match session nobody kicks, and the
   refusal is the engine's, judged when the kick is executed, also after a migration. PartyHost_KickPlayer(party, member, reason)
   is where a player's own kick ends: its two callers are the command "kickplayer <xuid>" (UI_KickPlayer_f: what the stock
   player popup's confirmation runs, for the private party or the game lobby) and the old menu-script action
   (Script_KickPlayer). In a System Link session that is not online with net_matchmaking_playlist set, Multiplayer or
   Zombies, it returns without removing anyone. An ordinary hosted lobby has no playlist and is the game's. Not through
   here, and so untouched: mute, the server's own drops (a disconnect, a timeout, a ban), and UNC's moderation. */
extern void saved_kick_player(void*,int,const char*);
static int kick_locked(void){
 if(!(session_modes&SYSTEM_LINK)||(session_modes&ONLINE))return 0;
 static void*d;if(!d)d=Dvar_FindVar("net_matchmaking_playlist");
 const char*s=d?mm_dvar_text(d):0;
 return s&&*s;
}
void unc_kick_player(void*party,int member,const char*reason){
 if(kick_locked()){++kicks_refused;return;}
 saved_kick_player(party,member,reason);
}
/* for the support log: profile= pref= switches= resets= level= prestige= xp= ok= prestiges= rules=<by buffer>/<by controller>/<local> rank_sent= */
const char*unc_progress_status(void){
 char*p=put(status_text,unc_profile_slot_status());
 p=put(p," level=");p=dec(p,shown_level<0?0:(U32)shown_level);p=put(p," prestige=");p=dec(p,shown_prestige<0?0:(U32)shown_prestige);
 p=put(p," xp=");p=dec(p,shown_xp);p=put(p," ok=");p=dec(p,shown_ok>0);p=put(p," prestiges=");p=dec(p,prestiges);
 p=put(p," rules=");p=dec(p,by_buffer);*p++='/';p=dec(p,by_controller);*p++='/';p=dec(p,local_view);
 p=put(p," forwarded=");p=dec(p,forwarded);p=put(p," locks=");p=dec(p,locks_sent);*p++='/';p=dec(p,locks_refused);p=put(p," kicks=");dec(p,kicks_refused);
 return status_text;
}
