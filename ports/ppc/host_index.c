#include "port_target.h"
#include "host_runtime.h"
extern const char*unc_mm_id(void),*unc_mm_revision(void),*unc_mm_name(void);
extern volatile U32 session_modes;
extern volatile U32 active;
extern U8 native_lobby[];
extern int native_party_in(void*),native_party_host(void*),host_party_count(const void*);
extern void host_index_poll(void);
extern int host_socket_open(void),host_raw_send(U32,unsigned short,const void*,int);
extern U32 host_lan_ip(void);
extern U32 Sys_Milliseconds(void);
extern const U32 pc_schema_cold_crc;
extern U8*host_clients;
extern void*Dvar_FindVar(const char*);
extern const char*Dvar_GetString(const void*);
extern int Dvar_GetInt(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
/* Dedicated host socket; never shares the browser's cookie or response queue. */
#define IX_IP 0x81508558u
#define IX_PORT 20800
typedef struct {U32 n,ip;unsigned short port;U8 bytes[256];} Packet;
static Packet queue[16];static U32 head,tail;
static char cookie[17],server_id[7];static U32 last_send,sequence,was_enabled;
static int stopped;
static U32 polling,last_ok,interval_ms=10000,retry_ms=2000,last_owned;
static int acknowledged;
static U32 lobby_hosts,lobby_started,lobby_hb,lobby_ok,lobby_refused,lobby_lost,lobby_ping,lobby_punch,lobby_max;
static U32 lobby_was,lobby_last,lobby_seen,lobby_saved,lobby_writes;
extern U32 host_lobby_ignored;extern void host_party_stats(U32*),host_party_report(void),pc_log_write(void);
static char current_info[640],sent_info[640];
int host_index_polling(void){return __atomic_load_n(&polling,__ATOMIC_ACQUIRE)!=0;}
typedef struct {U32 ip,due,sent;unsigned short port,limit;} Punch;
static Punch punches[18];
typedef struct {U32 ip,until,last;unsigned short port;} EchoPermit;
static EchoPermit permits[18];
static void permit_echo(U32 ip,unsigned short port){U32 now=Sys_Milliseconds();for(int i=0;i<18;++i)if(permits[i].ip==ip&&permits[i].port==port){permits[i].until=now+15000;return;}for(int i=0;i<18;++i)if(!permits[i].until||(int)(now-permits[i].until)>=0){permits[i]=(EchoPermit){ip,now+15000,now-100,port};return;}}
static void clear_punches(void){for(int i=0;i<18;++i){punches[i].limit=0;permits[i].until=0;}}
static void schedule_punch(U32 ip,unsigned short port,int relay){
 int free_slot=-1;
 for(int i=0;i<18;++i){if(punches[i].limit&&punches[i].ip==ip&&punches[i].port==port)return;if(!punches[i].limit&&free_slot<0)free_slot=i;}
 if(free_slot<0)return;
 punches[free_slot]=(Punch){ip,Sys_Milliseconds(),0,port,(unsigned short)(relay?5:20)};
}
static void tick_punches(void){
 U32 now=Sys_Milliseconds();static const char poke[]="T6IX1 poke";
 for(int i=0;i<18;++i){Punch*p=&punches[i];if(!p->limit||(int)(now-p->due)<0)continue;
  host_raw_send(p->ip,p->port,poke,sizeof(poke)-1);
  if(++p->sent>=p->limit){p->limit=0;continue;}
  /* Ten immediate/200 ms attempts; then ten spaced one second apart. */
  p->due=now+(p->sent<10?200u:1000u);
 }
}
static U32 len(const char*s){U32 n=0;while(s[n])++n;return n;}
static int eq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static char*text(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*decimal(char*p,U32 n){char b[12];int i=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=b[--i];*p=0;return p;}
static int number(const char*s,U32*v){U32 n=0;if(!*s)return 0;while(*s){if(*s<'0'||*s>'9'||n>6553)return 0;n=n*10+*s++-'0';}*v=n;return 1;}
static int hex(const char*s){if(len(s)!=16)return 0;for(int i=0;i<16;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return 0;return 1;}
static const char*get(const char*k){void*d=Dvar_FindVar(k);return d?Dvar_GetString(d):"";}
static char*safe(char*p,const char*s,U32 max){for(U32 i=0;i<max&&s[i];++i){U8 c=(U8)s[i];*p++=c>=32&&c<127&&c!='\\'&&c!='\n'&&c!='\r'?(char)c:' ';}*p=0;return p;}
int host_index_receive(U32 ip,unsigned short port,const U8*b,U32 n){
 if(n<6||b[0]!='T'||b[1]!='6'||b[2]!='I'||b[3]!='X'||b[4]!='1'||b[5]!=' ')return 0;
 if(n>=256)return 1;
 if((ip!=IX_IP||port!=IX_PORT)&&(n<12||n>43||b[6]!='p'||b[7]!='i'||b[8]!='n'||b[9]!='g'||b[10]!=' '))return 1;
 U32 h=__atomic_load_n(&head,__ATOMIC_RELAXED),t=__atomic_load_n(&tail,__ATOMIC_ACQUIRE);
 if(h-t>=16)return 1;Packet*p=&queue[h&15];for(U32 i=0;i<n;++i){if(!b[i])return 1;p->bytes[i]=b[i];}p->bytes[n]=0;p->n=n;p->ip=ip;p->port=port;
 __atomic_store_n(&head,h+1,__ATOMIC_RELEASE);return 1;
}
static int pin_ok(const char*s){if(!s)return 0;for(int i=0;i<4;++i)if(s[i]<'0'||s[i]>'9')return 0;return !s[4];}
/* A running server can be the short-lived pre-load server. Publish only after
   its native local player is active and the map/mode remain stable for 5 s. */
static char ready_map[33],ready_mode[17];static U32 ready_since;
static int registration_ready(void){
 const char*map=get("mapname"),*mode=get("g_gametype");int local_active=0;
 void*d=Dvar_FindVar("sv_maxclients");int max=d?Dvar_GetInt(d):18;if(max<1||max>18)max=18;
 if(host_enabled()&&host_clients)for(int i=0;i<max;++i){U8*c=host_clients+(U32)i*0x4e100;
  if(*(U32*)c==5&&((HostAdr*)(c+0x28))->type==2){local_active=1;break;}
 }
 if(!host_enabled()||!*map||len(map)>32||!*mode||len(mode)>16||!local_active){
  ready_map[0]=ready_mode[0]=0;return 0;
 }
 if(!eq(map,ready_map)||!eq(mode,ready_mode)){
  text(ready_map,map);text(ready_mode,mode);ready_since=Sys_Milliseconds();return 0;
 }
 return (U32)(Sys_Milliseconds()-ready_since)>=5000;
}
/* Publishing a lobby is separate from enabling the server packet codec. */
/* Retail Party_InParty requires systemActive == 1. Its explicit inParty
   and areWeHost fields survive Party_Sleep between rounds. */
static int member(void){return *(const U32*)(native_lobby+0x9518)!=0;}
static int owns(void){return member()&&*(const U32*)(native_lobby+0x9510)!=0;}
extern int pc_party_enabled,is_server_running(void);
extern volatile U32 stage;
extern void native_setup_lobby(int,int,const char*,int,void*,void*,int);
extern void *return_max,*return_local_max;
extern int menu_script_ready(void);                          /* F116, menu_ready.c */
extern void native_lobby_catcher(int local,int enable);
/* F147: the game asks for a lobby of its own (the request did not become a UNC lobby above). With a UNC session of this
   player's still up (direct.c: active) that was joined from UNC Online (ub_unc_join_origin), a request for "MainLobby" is
   the game's party code ending it: PartyClient_DisconnectFromHost (0x0215959c, at 0x02159ce8) asks for menu 2, the game's
   online home, when a party client loses its host, and tells the player with a popup of its own, not with
   ui_errorMessage, so the menu's error return never saw it (the owner, 2026-12-06: "when lost connection to host on
   matchmaking it sends me to a protarium or original online home screen"). The return to UNC Online is marked owed here
   (ended() in direct.c marks it too, when it runs, which can be after the menu is open); the menu's watchdog (M69)
   takes the player there. The game's own call is made unchanged. The request is noted for the support log whenever a
   UNC session is up or a return is owed; at any other time nothing is written. */
static char*ask_put(char*p,const char*k,U32 v){while(*k)*p++=*k++;*p++=(char)('0'+(v>9?9:v));return p;}
static void note_lobby_ask(const char*name,int lan){
 int owed=eq(get("ub_unc_return_pending"),"1"),origin=*get("ub_unc_join_origin")=='1';
 if(!active&&!owed)return;
 char b[80],*p=b;for(const char*s=name?name:"-";*s&&p<b+40;++s)*p++=*s;
 p=ask_put(p," a=",active);p=ask_put(p," s=",stage);p=ask_put(p," m=",(U32)member());p=ask_put(p," l=",(U32)lan);p=ask_put(p," o=",(U32)origin);p=ask_put(p," r=",(U32)owed);*p=0;
 Dvar_SetFromStringByName("ub_unc_return_ask",b);
 if(active&&origin&&!owed&&name&&eq(name,"MainLobby"))Dvar_SetFromStringByName("ub_unc_return_pending","1");
}
void unc_return_setup(int local,int party,const char*name,int mode,void*max,void*localmax,int flag){
 int lan=(session_modes&2)&&!(session_modes&4);
 if(lan&&!is_server_running()&&member()){
  int host=!active&&owns()&&eq(get("ub_unc_host"),"1");
  int client=active&&stage==3&&pc_party_enabled&&!owns();
  if(host||client){
   /* Use the stock PrivateLocalGameLobby arguments, including game-lobby
      wake, controller key catcher, player limits, and the open_menu event.
      F116: that event names a menu modsmenu.lua defines. After a match the front
      end is new, and the game makes this call before the script has run in it
      (the inherited loader runs it on the next frame), so the stock handler called
      LUI.createMenu[name], which was nil: EXE_UI_ERROR "function expected instead
      of nil" at every return of a UNC host (Cemu log, 2026-11-25). When the script
      is not loaded: the same wake and the same key catcher, and no event. Nothing
      else differs from before, when the event was sent and failed: the host's
      lobby is added by the post-match watcher (host_postgame.inc and the menu's
      tick), as it was in that run. */
   if(menu_script_ready()){
    native_setup_lobby(local,0,host?"UnboundUNCHostGameLobby":"UnboundUNCClientLobby",1,return_max,return_local_max,1);
    Dvar_SetFromStringByName("ub_unc_return",host?"host_opened":"client_opened");
   }else{
    native_setup_lobby(local,0,0,1,return_max,return_local_max,1);
    native_lobby_catcher(local,1);
    Dvar_SetFromStringByName("ub_unc_return",host?"host_held_script_not_loaded":"client_held_script_not_loaded");
   }
   return;
  }
 }
 note_lobby_ask(name,lan);        /* F147 */
 native_setup_lobby(local,party,name,mode,max,localmax,flag);
}
#include "host_postgame.inc"
static int publishing(void){
 if(active||!(session_modes&2)||(session_modes&4)||!eq(get("ub_unc_host"),"1"))return 0;
 if(member()&&!owns())return 0;
 if(owns()){last_owned=Sys_Milliseconds();return 1;}
 if(native_party_in(native_lobby)&&!native_party_host(native_lobby))return 0;
 if(host_enabled()||native_party_in(native_lobby)){last_owned=Sys_Milliseconds();return 1;}
 /* Keep an already-owned listing across the short native party/map handoff.
    Never advertise from a request flag alone on initial entry. */
 return was_enabled&&(U32)(Sys_Milliseconds()-last_owned)<10000;
}
extern int unc_match_modified(void),unc_effective_unlock(void);
static void make_info(int match){
 int zm=(session_modes&16)!=0;
 const char*map=get(match?"mapname":"ui_mapname"),*mode=get(match?"g_gametype":"ui_gametype");
 char*p=text(current_info,"\\protocol\\2091\\netfieldchk\\");p=decimal(p,pc_schema_cold_crc);
 p=text(p,zm?"\\mode\\zm\\state\\":"\\mode\\mp\\state\\");p=text(p,match?"match":"lobby");
 if(*unc_mm_id()){p=text(p,"\\mm\\");p=safe(p,unc_mm_id(),15);if(*unc_mm_revision()){p=text(p,"\\mmrev\\");p=safe(p,unc_mm_revision(),16);}}
 /* PC reports "start" while the host's gameStartTime is set (net_direct_client.cpp:229-241); native StartMatch clears it. */
 p=text(p,"\\phase\\");p=text(p,match?"play":host_enabled()||*(const U32*)(native_lobby+0x9594)?"start":"wait");
 /* A matchmaking lobby lists as PC's does (NetDirect_LobbyName): "Matchmaking Lobby - <playlist name>", ZOMBIES in
    Zombies. The indexer keeps 48 characters of a hostname (unc.py INFO_KEYS), so the name part stops at 28. */
 p=text(p,"\\hostname\\");const char*n=get("ub_unc_host_name");
 if(*unc_mm_id()){p=text(p,"Matchmaking Lobby - ");p=safe(p,zm?"ZOMBIES":unc_mm_name(),28);}
 else if(*n){p=safe(p,n,31);}else{n=get("player_name");p=safe(p,*n?n:"Wii U",23);p=text(p,"'s lobby");}
 p=text(p,"\\mapname\\");p=safe(p,map,32);p=text(p,"\\gametype\\");p=safe(p,mode,16);
 if(zm){p=text(p,"\\zmloc\\");p=safe(p,get("ui_zm_mapstartlocation"),24);p=text(p,"\\zmgroup\\");p=safe(p,get("ui_zm_gamemodegroup"),24);}
 U32 lan=host_lan_ip();char address[32]={0};
 if(lan){char*q=address;for(int i=0;i<4;++i){q=decimal(q,(lan>>(24-8*i))&255);if(i<3)q=text(q,".");}text(q,":4976");p=text(p,"\\laddr\\");p=text(p,address);}
 Dvar_SetFromStringByName("ub_unc_host_laddr",*address?address:"unavailable");
 /* PC lists party_maxplayers in a lobby and in a match alike, so a full match never looks open. */
 void*d=Dvar_FindVar("party_maxplayers");int max=d?Dvar_GetInt(d):0;if(max<1||max>18)max=zm?4:18;
 /* Match PC SV_CountClients: loading/connecting slots are not playing yet. */
 U32 count=0;if(match&&host_clients){for(int i=0;i<max;++i)if(*(U32*)(host_clients+(U32)i*0x4e100)>4)++count;}
 else {int members=host_party_count(native_lobby);count=members>0?(U32)members:0;}
 if(count>(U32)max)count=(U32)max;
 p=text(p,"\\players\\");p=decimal(p,count);p=text(p,"\\max\\");p=decimal(p,(U32)max);p=text(p,"\\plat\\" UNC_DIRECTORY_ID);const char*pin=get("ub_unc_host_pin");if(pin_ok(pin)){p=text(p,"\\pin\\");p=text(p,pin);}
 if(unc_match_modified()||(!zm&&unc_effective_unlock()))text(p,"\\modded\\1");
 Dvar_SetFromStringByName("ub_unc_host_listing_state",match?"match":"lobby");
}
static U32 info_at;
static int info_ready;
static void sample_info(int ready,U32 now){make_info(ready);info_at=now;info_ready=ready;}
static void heartbeat(int ready){
 /* A cookie or scheduled send always carries current PIN, phase and address. */
 U32 now=Sys_Milliseconds();if(info_at!=now||info_ready!=ready)sample_info(ready,now);
 char b[768];char*p=text(b,"T6IX1 hb ");p=text(p,*cookie?cookie:"-");p=text(p," ");p=decimal(p,++sequence);
 p=text(p,"\n");text(p,current_info);
 int sent=host_raw_send(IX_IP,IX_PORT,b,(int)len(b));last_send=Sys_Milliseconds();
 if(sent){text(sent_info,current_info);++lobby_hb;}else Dvar_SetFromStringByName("ub_unc_host_status","heartbeat_send_failed");
}
static void take(char*b,int ready){
 char*w[7];int n=0;char*p=b;while(*p&&*p!='\n'&&n<7){while(*p==' ')++p;if(!*p||*p=='\n')break;w[n++]=p;while(*p&&*p!=' '&&*p!='\n')++p;if(*p=='\n'){*p=0;break;}if(*p)*p++=0;}
 if(n<2||!eq(w[0],"T6IX1"))return;
 if(eq(w[1],"cookie")&&n==3&&hex(w[2])){if(stopped)return;acknowledged=0;for(int i=0;i<17;++i)cookie[i]=w[2][i];heartbeat(ready);return;}
 if(eq(w[1],"ok")&&n==4&&len(w[2])==6&&*cookie&&!stopped){
  U32 seconds;if(!number(w[3],&seconds)||seconds<2||seconds>120)return;
  for(int i=0;i<6;++i)if(!((w[2][i]>='A'&&w[2][i]<='Z')||(w[2][i]>='0'&&w[2][i]<='9')))return;
  ++lobby_ok;for(int i=0;i<7;++i)server_id[i]=w[2][i];acknowledged=1;last_ok=Sys_Milliseconds();interval_ms=seconds*1000;retry_ms=2000;
  Dvar_SetFromStringByName("ub_unc_host_id",server_id);Dvar_SetFromStringByName("ub_unc_host_status","advertised_pc_test");return;
 }
 if(eq(w[1],"err")&&n>=3){
  ++lobby_refused;acknowledged=0;server_id[0]=0;Dvar_SetFromStringByName("ub_unc_host_id","");
  Dvar_SetFromStringByName("ub_unc_host_status",eq(w[2],"banned")?"indexer_banned":eq(w[2],"full")?"indexer_full":eq(w[2],"killed")?"indexer_killed":"indexer_refused");
  retry_ms=30000;return;
 }
 if(eq(w[1],"stop")&&n==3&&*cookie&&eq(w[2],cookie)){stopped=1;clear_punches();Dvar_SetFromStringByName("ub_unc_host_status","indexer_stopped");return;}
 if(eq(w[1],"punch")&&n==5&&*cookie&&eq(w[4],cookie)){
  U32 port;U8 octets[4];U32 ip=IX_IP;if(!number(w[3],&port)||!port||port>65535)return;
  if(!eq(w[2],"0")){if(!endpoint_ipv4(w[2],octets))return;ip=(U32)octets[0]<<24|(U32)octets[1]<<16|(U32)octets[2]<<8|octets[3];}
  if(!stopped){++lobby_punch;permit_echo(ip,(unsigned short)port);schedule_punch(ip,(unsigned short)port,eq(w[2],"0"));}
 }
}
/* Why a lobby stayed empty, in the order a visitor gets there: listed (hb, ok), asked
   for (ping, punch), reached (ignored, party counts), in (live, members). Counts are
   per boot, so a re-host keeps what the last lobby saw. Saved only outside a match. */
static void lobby_fields(const char*key,const char*const*k,const U32*v,U32 n){
 char b[256];char*p=b;
 for(U32 i=0;i<n;++i){if(i)p=text(p," ");p=text(p,k[i]);p=text(p,"=");p=decimal(p,v[i]);}
 Dvar_SetFromStringByName(key,b);
}
static void lobby_report(int publish){
 if(!publish&&!lobby_was)return;
 U32 now=Sys_Milliseconds();
 if(publish&&!lobby_was){++lobby_hosts;lobby_started=now;lobby_last=now-5000;}
 int ended=lobby_was&&!publish;lobby_was=(U32)publish;
 if(!ended&&now-lobby_last<5000)return;
 lobby_last=now;
 U32 s[10];host_party_stats(s);host_party_report();
 int count=publish?host_party_count(native_lobby):0;U32 members=count>0?(U32)count:0;
 if(members>lobby_max)lobby_max=members;
 const char*ik[]={"hosts","started","hb","ok","refused","lost","ping","punch","ignored"};
 U32 iv[]={lobby_hosts,lobby_started,lobby_hb,lobby_ok,lobby_refused,lobby_lost,lobby_ping,lobby_punch,host_lobby_ignored};
 lobby_fields("ub_lobby_index",ik,iv,9);
 const char*pk[]={"accepted","dropped","done","deaf","joins","joins_ok","senders","last","live","ghost","members","max"};
 U32 pv[]={s[0],s[1],s[2],s[3],s[4],s[5],s[6],s[7],s[8],s[9],members,lobby_max};
 lobby_fields("ub_lobby_party",pk,pv,12);
 U32 traffic=lobby_ping+lobby_punch+host_lobby_ignored+s[0]+s[1]+s[3]+s[4]+members;
 if(!host_enabled()&&lobby_writes<60&&(ended||traffic!=lobby_seen||now-lobby_saved>=60000)){
  lobby_seen=traffic;lobby_saved=now;++lobby_writes;pc_log_write();
 }
}
/* The ZM start location for UNC info replies (host_transport.c), read here on the main thread so the
   send path never reads a dvar. Only a plain name: anything else sends none. */
char host_zm_location[25];
static void refresh_zm_location(void){
 const char*s=get("ui_zm_mapstartlocation");char b[25];int n=0;
 while(n<24&&((s[n]>='a'&&s[n]<='z')||(s[n]>='A'&&s[n]<='Z')||(s[n]>='0'&&s[n]<='9')||s[n]=='_')){b[n]=s[n];++n;}
 if(s[n])n=0;
 b[n]=0;if(!eq(b,host_zm_location))text(host_zm_location,b);
}
void host_index_frame(void){
 refresh_zm_location();
 int publish=publishing();int ready=registration_ready();
 host_postgame_frame(ready);
 static int last_owner=-1;int owner=publish&&owns();
 if(owner!=last_owner){last_owner=owner;Dvar_SetFromStringByName("ub_unc_owned_party",owner?"1":"0");}
 __atomic_store_n(&polling,(U32)publish,__ATOMIC_RELEASE);
 lobby_report(publish);
 static int idle_clean;
 static U32 socket_retry_at,socket_delay,socket_modes;
 if(!publish){
  /* Packets queued during a transition must never reach the next owner. */
  __atomic_store_n(&tail,__atomic_load_n(&head,__ATOMIC_ACQUIRE),__ATOMIC_RELEASE);
  if(idle_clean)return;
  idle_clean=1;
  socket_delay=0;
  if(was_enabled&&*cookie){char b[40];text(text(b,"T6IX1 bye "),cookie);host_raw_send(IX_IP,IX_PORT,b,(int)len(b));host_raw_send(IX_IP,IX_PORT,b,(int)len(b));}
  was_enabled=0;cookie[0]=server_id[0]=0;stopped=acknowledged=0;sent_info[0]=0;retry_ms=2000;interval_ms=10000;clear_punches();
  Dvar_SetFromStringByName("ub_unc_host_id","");
  Dvar_SetFromStringByName("ub_unc_host_status","not_hosting");
  Dvar_SetFromStringByName("ub_unc_host_listing_state","none");
  return;
 }
 idle_clean=0;
 U32 frame_now=Sys_Milliseconds();
 if(socket_modes!=session_modes){socket_modes=session_modes;socket_delay=0;}
 if(socket_delay&&(int)(frame_now-socket_retry_at)<0)return;
 if(!host_socket_open()){
  if(!socket_delay)Dvar_SetFromStringByName("ub_unc_host_status","udp_4976_unavailable");
  socket_delay=socket_delay>=1000?2000:socket_delay?2*socket_delay:250;
  socket_retry_at=frame_now+socket_delay;
  return;
 }
 socket_delay=0;
 if(!was_enabled){was_enabled=1;current_info[0]=0;last_send=frame_now-10000;Dvar_SetFromStringByName("ub_unc_host_status","requesting_indexer_cookie");}
 /* Building the heartbeat consults the console's LAN interface and walks
    client slots. Keep the socket and hole punching at their native frame
    cadence; refresh the advertisement independently of those operations. */
 if(!*current_info||ready!=info_ready||frame_now-info_at>=250){
  sample_info(ready,frame_now);
 }
 host_index_poll();
 U32 t=__atomic_load_n(&tail,__ATOMIC_RELAXED),h=__atomic_load_n(&head,__ATOMIC_ACQUIRE);
 while(t!=h){char b[256];Packet*p=&queue[t&15];for(U32 i=0;i<=p->n;++i)b[i]=(char)p->bytes[i];if(p->ip==IX_IP&&p->port==IX_PORT)take(b,ready);else if(!stopped&&was_enabled){++lobby_ping;
 U32 now=Sys_Milliseconds();for(int i=0;i<18;++i){EchoPermit*e=permits+i;if(e->ip!=p->ip||e->port!=p->port||!e->until||(int)(now-e->until)>=0||now-e->last<100)continue;
 int valid=1;for(U32 j=11;j<p->n;++j){char c=b[j];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==':'||c=='-'||c=='_'))valid=0;}
 if(valid){b[7]='o';e->last=now;host_raw_send(p->ip,p->port,b,(int)p->n);}break;}
 }__atomic_store_n(&tail,++t,__ATOMIC_RELEASE);}
 if(!stopped)tick_punches();
 U32 now=Sys_Milliseconds();
 if(!stopped&&acknowledged&&(U32)(now-last_ok)>3*interval_ms+2000){++lobby_lost;acknowledged=0;cookie[0]=0;server_id[0]=0;sent_info[0]=0;last_send=now-retry_ms;Dvar_SetFromStringByName("ub_unc_host_status","indexer_ack_timeout");Dvar_SetFromStringByName("ub_unc_host_id","");}
 U32 since=now-last_send;
 if(!stopped&&(since>=(acknowledged?interval_ms:retry_ms)||(acknowledged&&since>=1000&&!eq(sent_info,current_info))))heartbeat(ready);
}
