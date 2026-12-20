/* F86 friends presence: the UNC record and its upload, the friend-service sign-in rules, restoring the native record,
   the "(UNC)" text, UNC friends shown joinable, and Join turned into a UNC join by ID. Natives are stand-ins; the
   tables have the stock indices (tdm 2, zclassic 19, mp_nuketown_2020 14, zm_highrise 47, rooftop 5). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "presence.c"
Record presence_record,presence_last;
U32 friends_count,friends_login_state;
U8 friends_info[100*0xb8],friends_presence[100*0x34];
const char*const presence_modes[]={"unknown","","dm","PRESENCE_DM","tdm","PRESENCE_TDM","dom","PRESENCE_DOM","sd","PRESENCE_SD",
 "sab","PRESENCE_SAB","ctf","PRESENCE_CTF","koth","PRESENCE_KOTH","hq","PRESENCE_HQ","twar","PRESENCE_TWAR","dem","PRESENCE_DEM",
 "oic","PRESENCE_OIC","sas","PRESENCE_SAS","gun","PRESENCE_GUN","shrp","PRESENCE_SHRP","tdef","PRESENCE_TDEF","conf","PRESENCE_CONF",
 "hack","PRESENCE_HACK","res","PRESENCE_RES","zclassic","PRESENCE_ZCLASSIC","zstandard","PRESENCE_ZSTANDARD","zrace","PRESENCE_ZRACE",
 "zmeat","PRESENCE_ZMEAT","zcleansed","PRESENCE_ZTURNED","zgrief","PRESENCE_ZGRIEF","",""};
const char*const presence_locations[]={"transit","MPUI_TRANSIT_STARTLOC","town","MPUI_TOWN","farm","MPUI_FARM","nuked","MPUI_NUKED_STARTLOC",
 "diner","MPUI_DINER","rooftop","MPUI_HIGHRISE_STARTLOC","",""};
volatile U32 session_modes;
static U32 now;U32 Sys_Milliseconds(void){return now;}
static const char*joined="";const char*unc_join_id(void){return joined;}
static struct{const char*k;char v[64];}dv[64];static int dvn;
static int find_dvar(const char*k){for(int i=0;i<dvn;++i)if(!strcmp(dv[i].k,k))return i;return -1;}
void Dvar_SetFromStringByName(const char*k,const char*v){int i=find_dvar(k);if(i<0){i=dvn++;dv[i].k=k;}snprintf(dv[i].v,sizeof dv[i].v,"%s",v);}
void*Dvar_FindVar(const char*k){int i=find_dvar(k);return i<0?0:(void*)&dv[i];}
const char*Dvar_GetString(const void*d){return ((const char*)d)+sizeof(const char*);}
int Dvar_GetBool(const void*d){return Dvar_GetString(d)[0]=='1';}
static const char*val(const char*k){int i=find_dvar(k);return i<0?"":dv[i].v;}
static int logged_in,fp_initialized=1,network_account=1,logins,native_nex,native_joins,update_rc,updates;
static GameMode sent;static char sent_text[128];static unsigned long long joined_xuid;static int joined_controller;
int HasLoggedIn__Q2_2nn2fpFv(void){return logged_in;}
int IsInitialized__Q2_2nn2fpFv(void){return fp_initialized;}
int IsNetworkAccount__Q2_2nn3actFv(void){return network_account;}
int UpdateGameMode__Q2_2nn2fpFPCQ3_2nn2fp8GameModePCw(const GameMode*g,const U16*w){
 ++updates;sent=*g;int i=0;for(;w[i]&&i<127;++i)sent_text[i]=(char)w[i];sent_text[i]=0;return update_rc;}
void saved_nex_presence(void){++native_nex;}
void saved_presence_format(const Record*r,char*out,int size){snprintf(out,(size_t)size,"Playing a%u m%u g%u l%u",r->activity,r->map,r->mode,r->location);}
static int native_status[100];int saved_friend_status(int i){return native_status[i];}
void native_join_session(int c,unsigned long long x,int f){++native_joins;joined_controller=c;joined_xuid=x;assert(!f);}
void native_friends_login(void){++logins;friends_login_state=3;}
void native_utf8to16(const char*s,U16*w,int n){for(int i=0;i<n-1&&s[i];++i)w[i]=(U8)s[i];}
int native_map_index(const char*m){return !strcmp(m,"mp_nuketown_2020")?14:!strcmp(m,"zm_highrise")?47:!strcmp(m,"zm_transit")?45:-1;}
static void put32(U8*p,U32 v){p[0]=(U8)(v>>24);p[1]=(U8)(v>>16);p[2]=(U8)(v>>8);p[3]=(U8)v;}
static void friend_at(U32 i,unsigned long long xuid,const char*id,char state){
 U8*f=friends_info+i*0xb8;put32(f+8,(U32)(xuid>>32));put32(f+12,(U32)xuid);
 U8*e=friends_presence+i*0x34;memset(e,0,0x34);put32(e+8,PRESENCE_GAME_ID);put32(e+0x14,id?unc_presence_id(id):0);
 Record r={3,0,state?'U':0,(U8)state,0,14,2,0};U8*rb=(U8*)&r;rb[7]=1;memcpy(e+0x18,&r,sizeof r); /* activity, big-endian: MP */
}
int main(void){
 /* The lobby ID survives base 36 both ways; anything else is no ID. */
 char t[7];assert(unc_presence_id("9VT4ZG")&&unc_presence_id("000000")==1&&unc_presence_id("ZZZZZZ")==2176782336u);
 unc_presence_id_text(unc_presence_id("9VT4ZG"),t);assert(!strcmp(t,"9VT4ZG"));unc_presence_id_text(unc_presence_id("000000"),t);assert(!strcmp(t,"000000"));
 assert(!unc_presence_id("9vt4zg")&&!unc_presence_id("9VT4Z")&&!unc_presence_id("9VT4ZG1")&&!unc_presence_id("")&&!unc_presence_id(0));
 unc_presence_id_text(0,t);assert(!*t);
 /* Outside UNC: nothing is touched and the native upload runs as before. */
 Record native={3,1,0,0,3,0,0,0};presence_record=native;session_modes=2;
 now+=250;unc_presence_frame();unc_nex_presence();assert(native_nex==1&&!updates&&!memcmp(&presence_record,&native,sizeof native));
 /* No network account: hosting a UNC lobby changes nothing visible to the friend service and never signs in. */
 network_account=0;Dvar_SetFromStringByName("ub_unc_host","1");Dvar_SetFromStringByName("ub_unc_host_id","9VT4ZG");
 Dvar_SetFromStringByName("ub_unc_host_listing_state","lobby");Dvar_SetFromStringByName("ui_mapname","mp_nuketown_2020");Dvar_SetFromStringByName("ui_gametype","tdm");
 for(int i=0;i<40;++i){now+=1000;unc_presence_frame();}
 assert(!logins&&!updates&&!strcmp(val("ub_fp_status"),"not_signed_in"));
 /* Leaving restores the native record. */
 Dvar_SetFromStringByName("ub_unc_host","0");now+=250;unc_presence_frame();assert(!memcmp(&presence_record,&native,sizeof native)&&!strcmp(val("ub_fp_status"),"restored"));
 /* F93: a second call inside 250 ms does nothing; the next one after 250 ms sees the change. */
 Dvar_SetFromStringByName("ub_unc_host","1");now+=250;unc_presence_frame();assert(active);
 Dvar_SetFromStringByName("ub_unc_host","0");now+=100;unc_presence_frame();assert(active);now+=150;unc_presence_frame();assert(!active);
 /* A network account not yet signed in: one sign-in attempt per boot, then the lobby is uploaded once signed in. */
 network_account=1;login_tried=0;Dvar_SetFromStringByName("ub_unc_host","1");
 now+=250;unc_presence_frame();assert(logins==1&&friends_login_state==3&&!updates);
 now+=500;unc_presence_frame();assert(logins==1);
 friends_login_state=4;logged_in=1;now+=2000;unc_presence_frame();
 assert(updates==1&&sent.matchmake==2&&sent.game_id==PRESENCE_GAME_ID&&sent.game_mode==1&&sent.group==unc_presence_id("9VT4ZG")&&!sent.join_flag&&!sent.owner);
 Record*r=(Record*)sent.arg;assert(r->kind==3&&!r->joinable&&r->unc=='U'&&r->state=='L'&&r->activity==1&&r->map==14&&r->mode==2&&!r->location);
 assert(!strcmp(sent_text,"Playing a1 m14 g2 l0 (UNC lobby)")&&!strcmp(val("ub_fp_presence"),"9VT4ZG")&&!strcmp(val("ub_fp_status"),"uploaded_lobby"));
 /* Unchanged: no upload, also through the native 15 s timer; a change uploads after 2 s at most. */
 for(int i=0;i<30;++i){now+=500;unc_presence_frame();}unc_nex_presence();assert(updates==1&&native_nex==1);
 Dvar_SetFromStringByName("ub_unc_host_listing_state","match");Dvar_SetFromStringByName("mapname","mp_nuketown_2020");Dvar_SetFromStringByName("g_gametype","tdm");
 now+=2000;unc_presence_frame();assert(updates==2&&((Record*)sent.arg)->state=='M'&&!strcmp(sent_text,"Playing a1 m14 g2 l0 (UNC)"));
 /* A failed upload is retried, not remembered. */
 update_rc=(int)0xC0000000;Dvar_SetFromStringByName("ub_unc_host_id","ABC234");now+=2000;unc_presence_frame();
 assert(updates==3&&!strcmp(val("ub_fp_status"),"update_failed"));update_rc=0;now+=15000;unc_presence_frame();assert(updates==4&&sent.group==unc_presence_id("ABC234"));
 /* Leaving UNC: the native record is back and the native upload runs at once. */
 Dvar_SetFromStringByName("ub_unc_host","0");int before=native_nex;now+=250;unc_presence_frame();
 assert(!memcmp(&presence_record,&native,sizeof native)&&native_nex==before+1&&!active);unc_nex_presence();assert(native_nex==before+2&&updates==4);
 /* Zombies as a client: Die Rise classic shows the map; an unknown Zombies map shows mode and start location. */
 session_modes=2|16;Dvar_SetFromStringByName("ub_dc_active","1");joined="SXKTV3";Dvar_SetFromStringByName("cl_ingame","1");
 Dvar_SetFromStringByName("mapname","zm_highrise");Dvar_SetFromStringByName("g_gametype","zclassic");Dvar_SetFromStringByName("ui_zm_mapstartlocation","rooftop");
 now+=20000;unc_presence_frame();r=(Record*)sent.arg;
 assert(updates==5&&r->state=='M'&&r->activity==6&&r->map==47&&r->mode==19&&r->location==5&&sent.game_mode==6&&sent.group==unc_presence_id("SXKTV3"));
 Dvar_SetFromStringByName("mapname","zm_buried");Dvar_SetFromStringByName("ui_zm_mapstartlocation","processing");now+=2000;unc_presence_frame();
 assert(updates==6&&r->activity==9&&r->map==UNKNOWN_MAP&&r->mode==19&&r->location==6);
 Dvar_SetFromStringByName("cl_ingame","0");Dvar_SetFromStringByName("ui_mapname","zm_highrise");now+=2000;unc_presence_frame();assert(updates==7&&r->state=='L');
 /* A client with no valid lobby ID publishes nothing. */
 joined="";now+=20000;unc_presence_frame();assert(!active&&updates==7);
 Dvar_SetFromStringByName("ub_dc_active","0");
 /* Our failed sign-in goes back to the native idle state: the online pump never shows its error. */
 logged_in=0;login_tried=0;friends_login_state=0;Dvar_SetFromStringByName("ub_unc_host","1");Dvar_SetFromStringByName("ub_unc_host_id","9VT4ZG");
 Dvar_SetFromStringByName("ub_unc_host_listing_state","lobby");now+=250;unc_presence_frame();assert(logins==2&&friends_login_state==3);
 friends_login_state=2;Dvar_SetFromStringByName("ub_unc_host","0");now+=250;unc_presence_frame();assert(friends_login_state==0&&!strcmp(val("ub_fp_status"),"restored")&&!login_ours);
 /* A native sign-in in progress is left alone. */
 login_tried=0;friends_login_state=3;Dvar_SetFromStringByName("ub_unc_host","1");now+=250;unc_presence_frame();assert(logins==2&&friends_login_state==3&&login_tried&&!login_ours);
 Dvar_SetFromStringByName("ub_unc_host","0");now+=250;unc_presence_frame();friends_login_state=4;
 /* The text: UNC records get the suffix, others are untouched; a small buffer stays terminated. */
 char text[64];Record u={3,0,'U','M',1,14,2,0},plain={3,1,0,0,1,14,2,0};
 unc_presence_format(&u,text,64);assert(!strcmp(text,"Playing a1 m14 g2 l0 (UNC)"));
 unc_presence_format(&plain,text,64);assert(!strcmp(text,"Playing a1 m14 g2 l0"));
 unc_presence_format(&u,text,24);assert(strlen(text)==23&&!strncmp(text,"Playing a1 m14 g2 l0 (U",23));
 /* Friends: a UNC friend in this game is joinable; a UNC record without an ID, a stock record and other states are not changed. */
 session_modes=2;friends_count=3;friend_at(0,0x1000000000000001ull,"9VT4ZG",'L');friend_at(1,0x1000000000000002ull,0,'M');friend_at(2,0x1000000000000003ull,0,0);
 native_status[0]=native_status[1]=native_status[2]=6;
 assert(unc_friend_status(0)==7&&unc_friend_status(1)==6&&unc_friend_status(2)==6);
 native_status[0]=8;assert(unc_friend_status(0)==8);native_status[0]=4;assert(unc_friend_status(0)==4);
 /* A UNC friend in the other mode is left not joinable, and their Join is left native. */
 session_modes=2|16;native_status[0]=6;assert(unc_friend_status(0)==6);int j0=native_joins;unc_friend_join(0,0x1000000000000001ull,0);assert(native_joins==j0+1);
 friends_presence[0x18+7]=9;assert(unc_friend_status(0)==7);friends_presence[0x18+7]=1;session_modes=2;
 /* Join: the UNC friend's lobby goes to the menu by ID; anyone else gets the native join, unchanged. */
 int j1=native_joins;unc_friend_join(0,0x1000000000000001ull,0);assert(native_joins==j1&&!strcmp(val("ub_friend_join_id"),"9VT4ZG")&&!strcmp(val("ub_friend_join"),"1"));
 unc_friend_join(0,0x1000000000000001ull,0);assert(!strcmp(val("ub_friend_join"),"2"));
 unc_friend_join(1,0x1000000000000002ull,0);assert(native_joins==j1+1&&joined_controller==1&&joined_xuid==0x1000000000000002ull);
 unc_friend_join(0,0x1000000000000003ull,0);unc_friend_join(0,0x2000000000000009ull,0);assert(native_joins==j1+3&&joined_xuid==0x2000000000000009ull);
 friends_count=500;unc_friend_join(0,0x2000000000000009ull,0);assert(native_joins==j1+4);
 puts("PASS: F86 friends presence: UNC lobby and match records in the stock form (MP, ZM classic, other ZM, unknown map), lobby ID in joinGroupId, "
      "(UNC)/(UNC lobby) text; no network account or no sign-in changes nothing; one sign-in per boot, a failed one back to idle, "
      "a native one left alone; uploads only on change or retry; native record restored on leaving; UNC friends in this mode joinable, Join by UNC ID, other joins (and the other mode's UNC friends) native");
 return 0;
}
