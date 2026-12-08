/* F86: Nintendo friends presence for UNC. The friends list is the game's own: nn::fp friends, each with a 20-byte
   presence record (WiiUPresenceData) that NEX_Update_Presence uploads with nn::fp::UpdateGameMode and
   Friends_GetFriendInfo reads back for every friend, both formatting it with Live_FormatPresenceStatus. The native
   setters only write the record while connected online (Live_Base_IsConnected), so a UNC lobby or match never showed.

   While this console hosts or plays in a UNC lobby or match, and only if it is signed in to the friend service, the
   record says what it is playing in the stock form (activity, map, mode and Zombies start location as stock table
   indices), so any copy of the game shows "Playing <mode> on <map>". Byte 1, the stock joinable flag, stays 0: a game
   without this build offers no Join it could not complete. Bytes 2 and 3 (never written natively) carry 'U' and 'L' or
   'M', lobby or match, and GameMode.joinGroupId carries the UNC lobby ID in base 36. This build then shows the friend
   as "... (UNC)" or "... (UNC lobby)", joinable, and turns Join into a UNC join by ID (ub_friend_join, picked up by
   the menu). Leaving UNC puts the native record back. With no network account, or no friend-service sign-in, nothing
   here runs: the game behaves as before. ub_fp_status records the last step. */
#include "endpoint.h"
typedef unsigned short U16;
typedef struct {U32 join_flag,matchmake,game_id,game_mode,owner,group;U8 arg[20];} GameMode;
typedef struct {U8 kind,joinable,unc,state;U32 activity,map,mode,location;} Record;
_Static_assert(sizeof(GameMode)==0x2c,"nn::fp::GameMode");
_Static_assert(sizeof(Record)==20,"WiiUPresenceData");
extern int HasLoggedIn__Q2_2nn2fpFv(void);
extern int IsInitialized__Q2_2nn2fpFv(void);
extern int IsNetworkAccount__Q2_2nn3actFv(void);
extern int UpdateGameMode__Q2_2nn2fpFPCQ3_2nn2fp8GameModePCw(const GameMode*,const U16*);
extern void saved_nex_presence(void);
extern void saved_presence_format(const Record*,char*,int);
extern int saved_friend_status(int);
extern void native_join_session(int,unsigned long long,int);
extern void native_friends_login(void);
extern void native_utf8to16(const char*,U16*,int);
extern int native_map_index(const char*);
/* Native storage, audited on the hash-locked baseline (NEX_Update_Presence, Friends_GetFriendInfo, __XFriendStatus,
   Friends_Start_NEX_Login, Live_GetMapnameFromPresence, Live_SetGametype, Live_SetZmLocationContext). */
extern Record presence_record,presence_last;
extern U32 friends_count,friends_login_state;
extern U8 friends_info[],friends_presence[];
extern const char*const presence_modes[],*const presence_locations[];
extern void*Dvar_FindVar(const char*);
extern const char*Dvar_GetString(const void*);
extern int Dvar_GetBool(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern U32 Sys_Milliseconds(void);
extern volatile U32 session_modes;
extern const char*unc_join_id(void);
void unc_presence_format(const Record*,char*,int);
#define PRESENCE_GAME_ID 0x1010cf00u /* NEX_Update_Presence's joinGameId; __XFriendStatus requires it */
#define UNKNOWN_MAP 49u /* Live_GetMapCount: the row after the last map is PRESENCE_UNKNOWN_MAP */
#define MAX_FRIENDS 100u /* Friends_GetFriendInfo's GetFriendListAll limit */
static Record native_saved;
static int active,pending,login_tried,login_ours;
static U32 group,last_group,last_upload;
static const char*get(const char*k){void*d=Dvar_FindVar(k);const char*s=d?Dvar_GetString(d):0;return s?s:"";}
static int eq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static int same(const void*a,const void*b,U32 n){const U8*x=a,*y=b;for(U32 i=0;i<n;++i)if(x[i]!=y[i])return 0;return 1;}
static void status(const char*s){Dvar_SetFromStringByName("ub_fp_status",s);}
static void bump(const char*k){U32 n=0;for(const char*s=get(k);*s>='0'&&*s<='9';++s)n=n*10+(U32)(*s-'0');++n;
 char b[12],t[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
/* A UNC lobby ID (six of A-Z0-9) in base 36, plus one so 0 means none: at most 36^6 = 2,176,782,336. */
U32 unc_presence_id(const char*s){
 U32 v=0;int n=0;
 for(;s&&s[n];++n){char c=s[n];U32 d=c>='0'&&c<='9'?(U32)(c-'0'):c>='A'&&c<='Z'?(U32)(c-'A'+10):36;if(d>35||n>5)return 0;v=v*36+d;}
 return n==6?v+1:0;
}
void unc_presence_id_text(U32 v,char out[7]){
 if(!v||v>2176782336u){out[0]=0;return;}
 --v;for(int i=5;i>=0;--i){U32 d=v%36;v/=36;out[i]=(char)(d<10?'0'+d:'A'+d-10);}out[6]=0;
}
/* Stock (name, text) pairs end with an empty name; an unknown name maps to row 0 (modes) or the end row (locations). */
static U32 row(const char*const*pairs,const char*name,int end_if_missing){
 U32 i=0;for(;i<64&&pairs[2*i]&&*pairs[2*i];++i)if(eq(pairs[2*i],name))return i;
 return end_if_missing?i:0;
}
static int unc_record(const Record*r){return r&&r->kind==3&&r->unc=='U'&&(r->state=='L'||r->state=='M');}
/* The UNC browser lists one mode's servers, so only a friend in this mode (ZM records are activity 6 or 9) can be joined. */
static int this_mode(const Record*r){U8 a=((const U8*)r)[7];return ((a==6||a==9)?16u:0u)==(session_modes&16);}
/* 'L' in a UNC lobby, 'M' in a UNC match, 0 neither; the lobby ID in id. */
static int unc_state(char id[7]){
 if(eq(get("ub_unc_host"),"1")){
  const char*h=get("ub_unc_host_id"),*s=get("ub_unc_host_listing_state");
  if(unc_presence_id(h)&&(eq(s,"lobby")||eq(s,"match"))){for(int i=0;i<7;++i)id[i]=h[i];return eq(s,"match")?'M':'L';}
  return 0;
 }
 if(eq(get("ub_dc_active"),"1")){
  const char*j=unc_join_id();
  if(unc_presence_id(j)){for(int i=0;i<7;++i)id[i]=j[i];void*d=Dvar_FindVar("cl_ingame");return d&&Dvar_GetBool(d)?'M':'L';}
 }
 return 0;
}
static void fill(Record*r,int state){
 int zm=(session_modes&16)!=0,match=state=='M';
 const char*map=get(match?"mapname":"ui_mapname"),*mode=get(match?"g_gametype":"ui_gametype");
 if(!*map)map=get("ui_mapname");if(!*mode)mode=get("ui_gametype");
 int m=native_map_index(map);U32 index=m>=0&&(U32)m<UNKNOWN_MAP?(U32)m:UNKNOWN_MAP;
 /* As Live_SetCurrentMapname: 1 is MP (mode and map), 6 ZM classic (map), 9 ZM (mode and start location). An unknown
    Zombies map uses 9, so no friend reads "unknown map". */
 U32 activity=zm?(index<UNKNOWN_MAP&&eq(mode,"zclassic")?6u:9u):1u;
 r->kind=3;r->joinable=0;r->unc='U';r->state=(U8)state;r->activity=activity;r->map=index;
 r->mode=row(presence_modes,mode,0);r->location=zm?row(presence_locations,get("ui_zm_mapstartlocation"),1):0;
}
/* NEX_Update_Presence for a UNC record: the same GameMode, plus the lobby ID in joinGroupId. */
static void upload(void){
 if(!HasLoggedIn__Q2_2nn2fpFv()){status("not_signed_in");return;}
 if(same(&presence_record,&presence_last,sizeof(Record))&&group==last_group){pending=0;return;}
 GameMode gm={0};gm.matchmake=2;gm.game_id=PRESENCE_GAME_ID;gm.game_mode=presence_record.activity;gm.group=group;
 const U8*src=(const U8*)&presence_record;for(U32 i=0;i<sizeof(Record);++i)gm.arg[i]=src[i];
 char text[128];text[0]=0;unc_presence_format(&presence_record,text,(int)sizeof(text));
 U16 wide[128];for(U32 i=0;i<128;++i)wide[i]=0;native_utf8to16(text,wide,128);
 if(UpdateGameMode__Q2_2nn2fpFPCQ3_2nn2fp8GameModePCw(&gm,wide)<0){status("update_failed");return;}
 presence_last=presence_record;last_group=group;pending=0;
 char id[7];unc_presence_id_text(group,id);Dvar_SetFromStringByName("ub_fp_presence",id);status(presence_record.state=='M'?"uploaded_match":"uploaded_lobby");
}
/* Sign in to the friend service once per boot for a network account that hasn't (online sign-in normally does this).
   A failed attempt goes back to the native idle state, so the online pump never shows an error for it. */
static void login_settle(void){
 if(!login_ours||friends_login_state==3)return;
 if(friends_login_state==2){friends_login_state=0;status("login_failed");}
 login_ours=0;
}
static void login(void){
 if(login_tried||HasLoggedIn__Q2_2nn2fpFv())return;
 login_tried=1;
 if(!IsInitialized__Q2_2nn2fpFv()||!IsNetworkAccount__Q2_2nn3actFv()){status("no_network_account");return;}
 if(friends_login_state!=0){status("native_login_busy");return;}
 login_ours=1;native_friends_login();status("login_started");
}
void unc_presence_frame(void){
 login_settle();
 /* F93: building the record reads six dvars by name and looks the map up in the map table, and the F92 profile
    put that at 1.4 ms a frame in a UNC match. Uploads are at most every 2 s, so four checks a second lose nothing. */
 static U32 checked,checked_once;U32 frame_now=Sys_Milliseconds();
 if(checked_once&&frame_now-checked<250u)return;
 checked=frame_now;checked_once=1;
 char id[7];int state=unc_state(id);
 if(!state){
  if(!active)return;
  active=pending=0;group=last_group=0;presence_record=native_saved;
  for(U32 i=0;i<sizeof(Record);++i)((U8*)&presence_last)[i]=0;
  if(HasLoggedIn__Q2_2nn2fpFv())saved_nex_presence();
  status("restored");return;
 }
 U32 now=Sys_Milliseconds();
 if(!active){
  native_saved=presence_record;active=1;last_upload=now-15000u;
 }
 login();
 Record r;fill(&r,state);U32 g=unc_presence_id(id);
 if(!same(&r,&presence_record,sizeof(Record))||g!=group)pending=1;
 presence_record=r;group=g;
 /* A change (or a send that failed or found no sign-in) goes out within 2 s; otherwise every 15 s, as native. */
 if((pending&&now-last_upload>=2000u)||now-last_upload>=15000u){last_upload=now;upload();}
}
/* Hooks. NEX_Update_Presence keeps its native body outside UNC. */
void unc_nex_presence(void){if(active)upload();else saved_nex_presence();}
void unc_presence_format(const Record*r,char*out,int size){
 saved_presence_format(r,out,size);
 if(!unc_record(r)||!out||size<16)return;
 const char*tail=r->state=='L'?" (UNC lobby)":" (UNC)";
 int n=0;while(n<size-1&&out[n])++n;
 for(;*tail&&n<size-1;++tail)out[n++]=*tail;out[n]=0;
}
static const U8*friend_presence(U32 i){return friends_presence+i*0x34u;}
static U32 friend_group(U32 i){const U8*e=friend_presence(i);return (U32)e[0x14]<<24|(U32)e[0x15]<<16|(U32)e[0x16]<<8|e[0x17];}
static const Record*friend_record(U32 i){return (const Record*)(friend_presence(i)+0x18);}
/* __XFriendStatus: 6 is in this game, not joinable; 7 joinable. A UNC friend in this mode with a lobby ID is joinable here. */
int unc_friend_status(int i){
 int s=saved_friend_status(i);
 if(s==6&&i>=0&&(U32)i<MAX_FRIENDS&&unc_record(friend_record((U32)i))&&this_mode(friend_record((U32)i))&&friend_group((U32)i))return 7;
 return s;
}
/* joinplayersessionbyxuid: a UNC friend's lobby goes to the menu's UNC join; every other join stays native. */
void unc_friend_join(int controller,unsigned long long xuid,int flag){
 U32 n=friends_count<MAX_FRIENDS?friends_count:MAX_FRIENDS;
 for(U32 i=0;i<n;++i){
  const U8*f=friends_info+i*0xb8u;
  U32 hi=(U32)f[8]<<24|(U32)f[9]<<16|(U32)f[10]<<8|f[11],lo=(U32)f[12]<<24|(U32)f[13]<<16|(U32)f[14]<<8|f[15];
  if(hi!=(U32)(xuid>>32)||lo!=(U32)xuid)continue;
  U32 g=friend_group(i);
  if(unc_record(friend_record(i))&&this_mode(friend_record(i))&&g){
   char id[7];unc_presence_id_text(g,id);
   if(*id){Dvar_SetFromStringByName("ub_friend_join_id",id);bump("ub_friend_join");status("friend_join");return;}
  }
  break;
 }
 native_join_session(controller,xuid,flag);
}
