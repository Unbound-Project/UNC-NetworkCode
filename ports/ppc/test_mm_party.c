#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mm_party.c"
U8 native_lobby[0xb400] __attribute__((aligned(4)));
volatile U32 active,session_modes;
static MMPlaylist pool={"tdm","Team Deathmatch","tdm,dom","mp_hydro,mp_skate",""};
static U32 generation=1,clock_ms=100;static char revision[17]="0123456789abcdef";
int mm_vote_remote(int*a,int*b){return 0;}
static int missing_skate;int mm_map_available(const char*m){return !missing_skate||strcmp(m,"mp_skate");}
static int host_flag=1,members=1,ready=1,teams=1,locals=1,winner=1,stock,started,changed;
typedef struct{char key[64],value[128];}Var;static Var vars[32];static int used;
void*Dvar_FindVar(const char*k){for(int i=0;i<used;++i)if(!strcmp(k,vars[i].key))return vars+i;return 0;}
const char*Dvar_GetString(const void*d){return ((const Var*)d)->value;}
const char*mm_dvar_text(const void*d){return Dvar_GetString(d);}
int Dvar_GetBool(const void*d){return strcmp(Dvar_GetString(d),"0")!=0;}
void Dvar_SetFromStringByName(const char*k,const char*v){Var*p=Dvar_FindVar(k);if(!p){assert(used<32);p=vars+used++;strcpy(p->key,k);}snprintf(p->value,sizeof p->value,"%s",v);}
const MMPlaylist*unc_mm_pool(void){return &pool;}const char*unc_mm_revision(void){return revision;}
U32 unc_mm_generation(void){return generation;}U32 Sys_Milliseconds(void){return clock_ms;}
int native_party_in(void*p){return 1;}int native_party_host(void*p){return host_flag;}
int mm_count(void*p){return members;}int mm_clients_ready(void*p){return ready;}int mm_teams_ready(void*p,int n){return teams;}int mm_local_count(void*p){return locals;}int mm_vote_winner(void*p){return winner;}int mm_vote_count(void*p,int v){return v;}
static int awakes;void saved_mm_awake(U8*p,int c){++awakes;}
void saved_mm_auto(U8*p,int c){++stock;}int saved_mm_should(U8*p,int c,int n){++stock;return 7;}
void mm_prematch(U8*p,int c){p[0x95ac]=(p[0x95ac]&3)|16;p[0x9524]=1;}
void mm_startmatch(U8*p,int c){++started;}
void mm_changed(U8*p,const char*s){++changed;}
void mm_set_gametype(const char*s,int a,int b){assert(a==1&&b==0);}
int main(void){
 Dvar_SetFromStringByName("net_matchmaking_playlist","tdm");
 Dvar_SetFromStringByName("party_minplayers","4");Dvar_SetFromStringByName("party_maxplayers","18");Dvar_SetFromStringByName("party_readyPercentRequired","0.75");
 Dvar_SetFromStringByName("ub_unc_host","1");Dvar_SetFromStringByName("ui_mapname","mp_hydro");Dvar_SetFromStringByName("ui_gametype","tdm");
 session_modes=4;mm_auto(native_lobby,0);assert(stock==1&&changed==0);assert(mm_should(native_lobby,0,2)==7);
 session_modes=2;Dvar_SetFromStringByName("ub_unc_host","0");mm_auto(native_lobby,0);assert(stock==3&&changed==0); /* ordinary System Link */
 Dvar_SetFromStringByName("ub_unc_host","1");mm_auto(native_lobby,0);assert(changed==1&&(native_lobby[0x95ac]&252)==4&&!word(native_lobby,0x9594));
 members=2;mm_auto(native_lobby,0);assert((native_lobby[0x95ac]&252)==32&&word(native_lobby,0x9598)==15100&&!word(native_lobby,0x9594));
 ready=0;mm_auto(native_lobby,0);assert((native_lobby[0x95ac]&252)==4&&!word(native_lobby,0x9598));ready=1;mm_auto(native_lobby,0);
 clock_ms=15101;mm_auto(native_lobby,0);assert((native_lobby[0x95ac]&252)==16&&!native_lobby[0x9524]);assert(!strcmp(get("ui_mapname"),"mp_skate")&&!strcmp(get("ui_gametype"),"dom"));
 clock_ms=25101;mm_auto(native_lobby,0);assert(started==1);mm_party_ui(native_lobby);assert(!strcmp(get("ub_mm_previous_map"),"mp_skate")&&!strcmp(get("ub_mm_next_map"),"mp_hydro"));
 native_lobby[0xb238]=255;members=1;mm_auto(native_lobby,0);assert((native_lobby[0x95ac]&252)==4&&!strcmp(get("ui_mapname"),"mp_skate")); /* return preserves chosen pool */
 missing_skate=1;++generation;members=1;mm_auto(native_lobby,0);mm_party_ui(native_lobby);assert(!strcmp(get("ui_mapname"),"mp_hydro")&&!strcmp(get("ub_mm_next_map"),"mp_hydro")&&installed_count==1);missing_skate=0;
 strcpy(pool.id,"zm");Dvar_SetFromStringByName("net_matchmaking_playlist","zm");++generation;session_modes=18;Dvar_SetFromStringByName("ui_mapname","zm_transit");mm_auto(native_lobby,0);assert(stock==4&&!strcmp(get("ui_mapname"),"zm_transit")&&!native_lobby[0x94c0]);assert(!strcmp(get("party_readyPercentRequired"),"0.51"));
 Dvar_SetFromStringByName("party_readyAllowOnlyLocalPlayers","0");assert(!mm_should(native_lobby,0,1));assert(mm_should(native_lobby,0,2));ready=0;assert(!mm_should(native_lobby,0,2));ready=1;teams=0;assert(!mm_should(native_lobby,0,2));teams=1;locals=2;assert(!mm_should(native_lobby,0,2));
 session_modes=20;assert(mm_should(native_lobby,0,2)==7);mm_auto(native_lobby,0);assert(stock==6); /* online always delegates, even stale UNC marker */
 assert(!strcmp(get("party_minplayers"),"4")&&!strcmp(get("party_maxplayers"),"18")&&!strcmp(get("party_readyPercentRequired"),"0.75"));
 /* F83: Party_Awake runs the stock code, then the host setup, as PC does after every match. */
 strcpy(pool.id,"tdm");Dvar_SetFromStringByName("net_matchmaking_playlist","tdm");session_modes=2;Dvar_SetFromStringByName("ub_unc_host","1");
 Dvar_SetFromStringByName("ui_mapname","mp_skate");Dvar_SetFromStringByName("ui_gametype","dom");members=1;mm_auto(native_lobby,0);
 assert(!native_lobby[0xb238+(word(native_lobby,0xb240)&7)]); /* the setup writes the sentinel 0, not an entry */
 Dvar_SetFromStringByName("party_maxplayers","18");Dvar_SetFromStringByName("ui_mapname","mp_nuketown_2020");native_lobby[0x9520]=2;put(native_lobby,0x9598,7);native_lobby[0x95ac]=(native_lobby[0x95ac]&3)|32;
 int a=awakes,c0=changed;mm_awake(native_lobby,0);
 assert(awakes==a+1&&changed==c0+1&&!strcmp(get("party_maxplayers"),"12")&&!native_lobby[0x9520]&&!word(native_lobby,0x9598)&&(native_lobby[0x95ac]&252)==4);
 assert(!strcmp(get("ui_mapname"),"mp_hydro")); /* a map outside the pool goes back to one from it */
 /* After a vote the ring holds 0 too. */
 members=2;mm_auto(native_lobby,0);native_lobby[0xb238+(word(native_lobby,0xb240)&7)]=9;clock_ms+=15001;mm_auto(native_lobby,0);
 assert((native_lobby[0x95ac]&252)==16&&!native_lobby[0xb238+(word(native_lobby,0xb240)&7)]);members=1;
 /* Ordinary System Link and online lobbies: only the stock Party_Awake. */
 Dvar_SetFromStringByName("ub_unc_host","0");a=awakes;c0=changed;mm_awake(native_lobby,0);assert(awakes==a+1&&changed==c0);
 Dvar_SetFromStringByName("ub_unc_host","1");session_modes=4;mm_awake(native_lobby,0);assert(awakes==a+2&&changed==c0);
 session_modes=2;host_flag=0;mm_awake(native_lobby,0);assert(awakes==a+3&&changed==c0);host_flag=1;
 U8 other[0xb400]={0};mm_awake(other,0);assert(awakes==a+4&&changed==c0);
 puts("PASS: normal online/System Link fallback, scoped MP voting/countdown/cancel/return, pool rotation, and separate Zombies native ready path");
 puts("PASS: F83 Party_Awake re-runs the playlist host setup only for our matchmaking lobby; the lastEntries ring holds the sentinel 0");
}
