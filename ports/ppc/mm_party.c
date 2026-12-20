#include "mm_catalog.h"
extern U8 native_lobby[];
extern int mm_map_available(const char*);
extern volatile U32 active,session_modes;
extern const MMPlaylist*unc_mm_pool(void);
extern U32 unc_mm_generation(void),Sys_Milliseconds(void);
extern const char*unc_mm_revision(void);
extern void*Dvar_FindVar(const char*);
extern const char*Dvar_GetString(const void*);
extern const char*mm_dvar_text(const void*);
extern int Dvar_GetBool(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern int native_party_in(void*),native_party_host(void*),mm_count(void*),mm_clients_ready(void*),mm_teams_ready(void*,int),mm_local_count(void*),mm_vote_winner(void*),mm_vote_count(void*,int);
extern void saved_mm_auto(U8*,int),mm_prematch(U8*,int),mm_startmatch(U8*,int),mm_changed(U8*,const char*),mm_set_gametype(const char*,int,int);
extern int saved_mm_should(U8*,int,int);
extern void saved_mm_awake(U8*,int);
static int equal(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static const char*get(const char*n){void*d=Dvar_FindVar(n);return d?Dvar_GetString(d):"";}
static U32 word(const U8*p,U32 n){return *(const U32*)(p+n);}
static void put(U8*p,U32 n,U32 v){*(U32*)(p+n)=v;}
static void number(const char*k,U32 n){char b[12],t[12];int i=0,j=0;do{t[i++]='0'+n%10;n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
static int count_tokens(const char*s){int n=*s?1:0;while(*s)if(*s++==',')++n;return n;}
static void token(const char*s,int index,char*out){while(index--&&*s){while(*s&&*s!=',')++s;if(*s)++s;}int n=0;while(*s&&*s!=','&&n<63)out[n++]=*s++;out[n]=0;}
static int find(const char*s,const char*t){char b[64];int n=count_tokens(s);for(int i=0;i<n;++i){token(s,i,b);if(equal(b,t))return i;}return 0;}
static int scoped(U8*p){return p==native_lobby&&(session_modes&2)&&!(session_modes&4)&&*unc_mm_pool()->id&&equal(get("net_matchmaking_playlist"),unc_mm_pool()->id)&&(active||equal(get("ub_unc_host"),"1"));}
/* Keep original catalog indices/revision. Availability belongs to this host
 * session, not the shared immutable catalog. Rebuild on host setup/return. */
static U8 installed[48];static int installed_count;
static void availability(void){char map[64];const MMPlaylist*p=unc_mm_pool();installed_count=0;for(int i=0;i<48;++i){installed[i]=0;if(i<count_tokens(p->maps)){token(p->maps,i,map);installed[i]=mm_map_available(map)!=0;installed_count+=installed[i];}}number("ub_mm_host_maps",installed_count);}
static int allowed(int i){return i>=0&&i<48&&installed[i];}
static int entry(void){const MMPlaylist*p=unc_mm_pool();return find(p->maps,get("ui_mapname"))*count_tokens(p->modes)+find(p->modes,get("ui_gametype"));}
static int next(int e){const MMPlaylist*p=unc_mm_pool();int modes=count_tokens(p->modes),maps=count_tokens(p->maps);if(!modes||!maps)return 0;int m=e/modes;for(int i=0;i<maps;++i){m=(m+1)%maps;if(!native_party_host(native_lobby)||allowed(m))break;}return m*modes+(*unc_mm_revision()?(e%modes+1)%modes:m%modes);}
static void apply(int e){const MMPlaylist*p=unc_mm_pool();int n=count_tokens(p->modes);if(!n)return;char map[64],mode[64];token(p->maps,e/n,map);token(p->modes,e%n,mode);mm_set_gametype(mode,1,0);Dvar_SetFromStringByName("ui_gametype",mode);Dvar_SetFromStringByName("ui_mapname",map);}
/* Audited Cafe offsets, NOT PC struct offsets. See mm_native_disassembly.txt:
 * PreMatch 02172978: entering9524/flags95ac; AutoStart02177130: time9594,
 * timer959c; WritePartyState0217157c: interEnd9598; SetVeto021553a4:9520;
 * GetPlaylistEntry021573a8: entriesb238/currentb240. HostData starts9498. */
static U32 setup_generation;
static int saved_limits;static char old_limits[3][48];static int had_limit[3];
static const char*limit_keys[]={"party_minplayers","party_maxplayers","party_readyPercentRequired"};
static void restore_limits(void){if(!saved_limits)return;for(int i=0;i<3;++i)if(had_limit[i])Dvar_SetFromStringByName(limit_keys[i],old_limits[i]);saved_limits=0;setup_generation=0;}
static void setup(U8*p){
 if(!saved_limits){for(int i=0;i<3;++i){void*d=Dvar_FindVar(limit_keys[i]);had_limit[i]=d!=0;if(d){const char*s=mm_dvar_text(d);int n=0;while(s[n]&&n<47){old_limits[i][n]=s[n];++n;}old_limits[i][n]=0;}}saved_limits=1;}
 int zm=equal(unc_mm_pool()->id,"zm");if(!zm){availability();int e=entry();if(!allowed(e/count_tokens(unc_mm_pool()->modes)))e=next(e);if(installed_count)apply(e);}
 Dvar_SetFromStringByName("party_minplayers","2");
 if(!zm)Dvar_SetFromStringByName("party_maxplayers",equal(unc_mm_pool()->id,"ffa")||equal(unc_mm_pool()->id,"party")?"8":"12");
 Dvar_SetFromStringByName("party_readyPercentRequired",zm?"0.51":"0");
 p[0x94c5]=0;p[0x94c0]=!zm;p[0x9524]=0;put(p,0x9520,0);put(p,0x9594,0);put(p,0x9598,0);p[0x95ac]=(p[0x95ac]&3)|4;
 p[0xb238+(word(p,0xb240)&7)]=0; /* a sentinel, as PC writes: native StartMatch reads this ring as a stock playlist entry */
 setup_generation=unc_mm_generation();mm_changed(p,"UNC matchmaking setup");
}
int mm_should(U8*p,int controller,int members){
 if(!scoped(p)||!equal(unc_mm_pool()->id,"zm"))return saved_mm_should(p,controller,members);
 if(members<2||!mm_clients_ready(p)||!mm_teams_ready(p,members))return 0;
 void*d=Dvar_FindVar("party_readyAllowOnlyLocalPlayers");if(d&&!Dvar_GetBool(d)&&mm_local_count(p)==members)return 0;
 return 1;
}
void mm_auto(U8*p,int controller){
 if(!scoped(p)){if(p==native_lobby)restore_limits();saved_mm_auto(p,controller);return;}
 if(!native_party_in(p)||!native_party_host(p))return;
 if(setup_generation!=unc_mm_generation()||p[0xb238+(word(p,0xb240)&7)]==255)setup(p);
 if(equal(unc_mm_pool()->id,"zm")){saved_mm_auto(p,controller);return;}
 if(!installed_count)return;
 U32 now=Sys_Milliseconds();int state=p[0x95ac]&252;
 if(mm_count(p)<2||!mm_clients_ready(p)){
  if(word(p,0x9594)||word(p,0x9598)||state!=4){put(p,0x9594,0);put(p,0x9598,0);p[0x9524]=0;p[0x94c0]=1;p[0x95ac]=(p[0x95ac]&3)|4;mm_changed(p,"UNC waiting for players");}return;
 }
 if(state==4){put(p,0x9598,now+15000);put(p,0x9594,0);put(p,0x959c,15);p[0x95ac]=(p[0x95ac]&3)|32;p[0x94c0]=1;mm_changed(p,"UNC voting");}
 else if(state==32&&(int)(now-word(p,0x9598))>=0){
  int e=entry(),n=next(e),winner=mm_vote_winner(p),chosen=e;
  int size=count_tokens(unc_mm_pool()->maps)*count_tokens(unc_mm_pool()->modes);if(!size)return;
  if(winner==1)chosen=n;else if(winner==3){
   int modes=count_tokens(unc_mm_pool()->modes);chosen=now%size;
   for(int i=0;i<size;++i){int candidate=(chosen+i)%size;if(allowed(candidate/modes)&&((installed_count*modes<=2)||(candidate!=e&&candidate!=n))){chosen=candidate;break;}}
  }
  apply(chosen);p[0xb238+(word(p,0xb240)&7)]=0;put(p,0x9598,0);put(p,0x9594,now+10000);p[0x95ac]=(p[0x95ac]&3)|4;
  mm_prematch(p,controller);p[0x9524]=0;mm_changed(p,"UNC countdown");
 }else if(state==16&&(int)(now-word(p,0x9594))>=0)mm_startmatch(p,controller);
}
/* PC Party_Awake ends with CL_Matchmaking_SetupHost for the matchmaking lobby (lui_cod_party_awake_mp.cpp:609-611),
 * so every return from a match starts again from the playlist: limits, installed maps, a map and mode from the
 * pool, and a cleared vote and countdown. */
void mm_awake(U8*p,int controller){saved_mm_awake(p,controller);if(scoped(p)&&native_party_in(p)&&native_party_host(p))setup(p);}
int mm_vote_enabled(U8*p){return scoped(p)&&!equal(unc_mm_pool()->id,"zm");}
int mm_vote_indices(U8*p,int*a,int*b){if(!mm_vote_enabled(p)||!native_party_host(p)||!installed_count)return 0;*a=entry();*b=next(*a);return 1;}
extern int mm_vote_remote(int*,int*);
void mm_party_ui(U8*p){
 if(!scoped(p)){if(p==native_lobby)restore_limits();return;}if(equal(unc_mm_pool()->id,"zm"))return;
 int e=entry(),n=next(e),modes=count_tokens(unc_mm_pool()->modes);if(!modes)return;
 if(!native_party_host(p)&&mm_vote_remote(&e,&n)<0){Dvar_SetFromStringByName("ub_mm_vote_ready","0");return;}
 Dvar_SetFromStringByName("ub_mm_vote_ready","1");
 char b[64];token(unc_mm_pool()->maps,e/modes,b);Dvar_SetFromStringByName("ub_mm_previous_map",b);token(unc_mm_pool()->modes,e%modes,b);Dvar_SetFromStringByName("ub_mm_previous_mode",b);
 token(unc_mm_pool()->maps,n/modes,b);Dvar_SetFromStringByName("ub_mm_next_map",b);token(unc_mm_pool()->modes,n%modes,b);Dvar_SetFromStringByName("ub_mm_next_mode",b);
 number("ub_mm_vote_self",word(p,0x9520));number("ub_mm_vote_previous",mm_vote_count(p,2));number("ub_mm_vote_next",mm_vote_count(p,1));number("ub_mm_vote_random",mm_vote_count(p,3));
}
