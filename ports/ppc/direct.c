#include "host_runtime.h"
#include "perf_c.h"
extern void host_index_frame(void);extern void pc_voice_frame(void);extern void unc_presence_frame(void);
#include "schema.h"
typedef struct { U32 ip; unsigned short port,tag; U32 type,netid; unsigned short protocol,tag2; } Adr;
typedef struct { U8 bytes[64]; } Msg;
typedef struct Cmd { struct Cmd*next;const char*name,*dir,*ext;void(*fn)(void); } Cmd;
extern void previous_usb_frame(void),OSReport(const char*,...);
extern U32 Sys_Milliseconds(void);
extern void *Dvar_FindVar(const char*);extern const char *Dvar_GetString(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*),Cmd_ArgsBuffer(int,char*,int);
extern void Cmd_AddCommandInternal(const char*,void(*)(void),Cmd*);extern Cmd*Cmd_FindCommand(const char*);
extern void CL_ConsolePrint(int,int,const char*,int,int,int);
extern int saved_send(int,int,const void*,const Adr*),saved_broadcast(Adr*,Msg*),saved_task(const Adr*);
extern int saved_basecompare(const Adr*,const Adr*,int),saved_compare(const Adr*,const Adr*);
extern void saved_disconnect(int,int);
extern void pc_log_write(void),pc_log_force(void),pc_log_frame(void),pc_stats_pump(int),tilt_frame(void),unc_profile_frame(void),unc_progress_frame(void),pad_watch_frame(void);
extern void native_connect_party(int,const void*,const Adr*,int,int,const char*,const char*);
extern int primary_client(void),client_controller(int),is_server_running(void),client_network(int);
extern int native_search_busy(void);extern void *native_prober;
extern int local_used(int);
extern int Sys_IsMainThread(void);
extern int Key_IsCatcherActive(int,int);
extern void saved_console_key(int,int);
extern U8 console_field[280],console_output_visible;
extern void native_open_broadcast(void);
extern void session_set(int,int),MSG_Init(Msg*,void*,int),MSG_WriteShort(Msg*,int),MSG_WriteByte(Msg*,int),MSG_WriteData(Msg*,const void*,int);
extern int checksum_copy(U8*,const U8*,int),checksum_verify(const U8*,int);
extern short BigShort(short);
extern void bd_addr_ctor(void*),bd_inet_ctor(void*,U32),bd_addr_set(void*,const void*,unsigned short),bd_inet_dtor(void*,int);
extern int bd_send(void*,const void*,const void*,U32);
extern U8 broadcast_socket[],client_ui[],session_locked,broadcast_open;
extern volatile U32 session_modes;
extern int resolve_start(const char*),resolve_take(Endpoint*,U8[4],const char**);
extern void resolve_cancel(void);
_Static_assert(sizeof(Adr)==20,"Native Cafe netadr_t layout");
extern void pc_party_start(void),pc_party_cancel(void);extern int pc_party_tick(void);extern U32 pc_party_enabled;extern void unc_follow_note(const char*);
static int lobby_request;
static U32 profile_reports;
Adr peer;
U32 selected_schema_crc;
volatile U32 active,stage,tx,rx,bad_packets;
static volatile U32 info_ready;
/* F87: why the last join attempt ended: 1 full, 2 no answer, 3 refused (mode, protocol, schema or the lobby). */
static int dc_fail;
int dc_last_failure(void){return dc_fail;}
extern int pc_party_refused(void),pc_party_follow_joined(void);
/* Continuous wait in loading or primed. A host restart re-enters primed mid-match, so this never counts from the join. */
#define JOIN_ACTIVE_LIMIT_MS 180000u
static U32 load_wait;
static U32 started_at,last_query,saved_modes,last_state=~0u,pending_restore,initializing,resolving,mode_changed;
int join_local;
extern void unc_migrate_frame(void),unc_migrate_end(void);   /* F127: the host-migration follower (unc_migrate_game.c) */
extern void unc_award_frame(void),unc_award_join(int),unc_award_migrating(void);
extern void unc_policy_frame(void),unc_policy_migrate(void),unc_policy_leave(void),unc_clear_route(void);
static char map[64],gametype[64],zm_location[64],status_text[192];
/* The joined row's listed zmloc: the start location when the host's getinfo reply has none. */
static char zm_hint[25];
void dc_zm_location_hint(const char*s){U32 n=0;if(s)while(s[n]&&n<sizeof(zm_hint)-1){zm_hint[n]=s[n];++n;}zm_hint[n]=0;}
static Cmd command_nodes[4];
static U32 last_registration,registered;
static U32 load(const void*p,U32 off){return *(const U32*)((const U8*)p+off);}
static void text(char*d,const char*s,U32 n){U32 i=0;while(i+1<n&&s[i]){d[i]=s[i];++i;}d[i]=0;}
static int same(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static int tagged(const Adr*a){return active&&a&&a->type==3&&a->ip==peer.ip&&a->port==peer.port&&a->tag==0x5542&&a->tag2==0x4443;}
static void mark(Adr*a){a->tag=0x5542;a->tag2=0x4443;}
static int match_peer(const Adr*a){return active&&a&&a->type==3&&a->ip==peer.ip&&a->port==peer.port;}
static U32 integer(const char*s){U32 n=0;int negative=s&&*s=='-';if(negative)++s;if(s)while(*s>='0'&&*s<='9')n=n*10+(*s++-'0');return negative?0u-n:n;}
/* UNC UI busy includes rendezvous itself, not a native matchmaking search. */
static char*decimal(char*,U32);
/* Match retail PartyProber_IsSearching (0x0218b984): states 1/7,
 * not all nonzero states. Completed/idle prober states must allow UNC joins. */
static int searching(void){
 U32 prober=native_prober?load(native_prober,0x1db8):0;int tasks=native_search_busy();
 char b[12];decimal(b,prober);Dvar_SetFromStringByName("ub_join_prober_state",b);
 decimal(b,(U32)tasks);Dvar_SetFromStringByName("ub_join_search_tasks",b);
 return tasks||prober==1||prober==7;
}
static int split(void){int n=0;for(int i=0;i<4;++i)if(local_used(i))++n;return n>1;}
static void number(const char*n,U32 v){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+v%10);v/=10;}while(v);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(n,b);}
static void console_line(const char*s){char b[240];text(b,"[PC13] ",sizeof(b));U32 i=6,j=0;while(s[j]&&i+2<sizeof(b))b[i++]=s[j++];b[i++]='\n';b[i]=0;if(Key_IsCatcherActive(0,1))console_output_visible=1;CL_ConsolePrint(0,0,b,0,0,0);}
static char*append(char*d,const char*s){while(*s)*d++=*s++;*d=0;return d;}
static char*decimal(char*d,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*d++=t[--i];*d=0;return d;}
/* A new join clears the last match's stats and weapon lines: keep the ones that show what the host was
   sent and what it gave (map, class pick, stats status, the first 8 bytes of the stats in and out, which
   hold the DDL version, sizes, weapon table), so a report made after another join still has them. */
static void keep_last_match(void){
 static const char*const keys[]={"ub_dc_mapname","ub_class_command","ub_stats_status","ub_stats_source_length","ub_stats_source_header","ub_stats_output_header","ub_stats_compressed_bytes","ub_stats_chunk_count","ub_weapon_status"};
 static const char*const names[]={"map","class","stats","len","in","out","bytes","chunks","weapon"};
 void*d=Dvar_FindVar("ub_stats_status");const char*s=d?Dvar_GetString(d):0;if(!s||!*s)return;
 char b[192];U32 n=0;b[0]=0;
 for(U32 i=0;i<sizeof(keys)/sizeof(*keys);++i){
  void*v=Dvar_FindVar(keys[i]);const char*t=v?Dvar_GetString(v):0;if(!t||!*t)continue;
  U32 cap=i==4||i==5?16:40,tn=0,kn=0;while(tn<cap&&t[tn])++tn;while(names[i][kn])++kn;
  if(n+1+kn+1+tn>=sizeof(b))continue;
  if(n)b[n++]=' ';for(U32 j=0;j<kn;++j)b[n++]=names[i][j];b[n++]='=';
  for(U32 j=0;j<tn;++j)b[n++]=t[j]==' '?'_':t[j];
  b[n]=0;
 }
 Dvar_SetFromStringByName("ub_last_match",b);
}
void pc_console_text(const char*s){console_line(s);}
static void status(const char*s){text(status_text,s,sizeof(status_text));Dvar_SetFromStringByName("ub_dc_status",status_text);OSReport("[Unbound PC13] %s\n",status_text);console_line(status_text);pc_log_force();}
static int state(int local){return local>=0&&local<4?(int)load(client_ui,(U32)local*0x464+8):0;}
static int any_connected(void){for(int i=0;i<4;++i)if(state(i)>=4)return 1;return 0;}
static int raw_compare(const Adr*a,const Adr*b,int ignore_net,int base){
 if(a->type!=b->type)return a->type<b->type?-1:1;
 if(a->ip!=b->ip)return a->ip<b->ip?-1:1;
 if(a->port!=b->port)return a->port<b->port?-1:1;
 if(!ignore_net&&a->netid!=b->netid&&a->netid!=4&&b->netid!=4)return a->netid<b->netid?-1:1;
 (void)base;return 0;
}
int dc_basecompare(const Adr*a,const Adr*b,int ignore_net){
 if(tagged(a)||tagged(b)||host_remote((const HostAdr*)a)||host_remote((const HostAdr*)b))return raw_compare(a,b,ignore_net,1);
 return saved_basecompare(a,b,ignore_net);
}
int dc_compare(const Adr*a,const Adr*b){
 if(tagged(a)||tagged(b)||host_remote((const HostAdr*)a)||host_remote((const HostAdr*)b))return raw_compare(a,b,0,0);
 return saved_compare(a,b);
}
int dc_task(const Adr*a){return tagged(a)||host_remote((const HostAdr*)a)?2:saved_task(a);}
static int field(const U8*p,U32 n,const char*key,char*out,U32 cap){
 U32 i=0;while(i<n&&p[i]!='\\')++i;
 while(i<n&&p[i]=='\\'){
  U32 k=++i;while(i<n&&p[i]&&p[i]!='\\')++i;U32 kn=i-k;if(i>=n||p[i]!='\\')return 0;
  U32 v=++i;while(i<n&&p[i]&&p[i]!='\\'&&p[i]!='\r'&&p[i]!='\n')++i;U32 vn=i-v,j=0;
  while(key[j]&&j<kn&&key[j]==(char)p[k+j])++j;
  if(j==kn&&!key[j]){if(!vn||vn>=cap)return 0;
   /* Every character is checked before any is written, so a refused value leaves out unchanged. */
   for(j=0;j<vn;++j){U8 c=p[v+j];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;}
   for(j=0;j<vn;++j)out[j]=(char)p[v+j];out[vn]=0;return 1;
  }
 }return 0;
}
extern int dc_send(int,int,const void*,const Adr*),pc_socket_open(void);
extern void pc_socket_close(void),pc_codec_reset(void),pc_codec_frame(void),pc_settings_reset(void);
void pc_host_info(const U8*p,U32 n){
 static const char response[]="infoResponse";
 if(n<17||p[0]!=255||p[1]!=255||p[2]!=255||p[3]!=255)return;
 U32 j=0;while(j<sizeof(response)-1&&4+j<n&&p[4+j]==(U8)response[j])++j;
 if(j!=sizeof(response)-1)return;
 char mode[8],protocol[16],crc[16];
 if(!field(p+4,n-4,"protocol",protocol,sizeof(protocol))||integer(protocol)!=2091){__atomic_store_n(&info_ready,3,__ATOMIC_RELEASE);return;}
 if(!field(p+4,n-4,"netfieldchk",crc,sizeof(crc))||(integer(crc)!=pc_schema_crc&&integer(crc)!=pc_schema_cold_crc)){__atomic_store_n(&info_ready,4,__ATOMIC_RELEASE);return;}
 if(field(p+4,n-4,"sessionmode",mode,sizeof(mode))&&integer(mode)!=!!(session_modes&16)){__atomic_store_n(&info_ready,2,__ATOMIC_RELEASE);return;}
 /* F87: the host's own count, not the index's: SVC_Info sends "clients" (left out at 0) and "com_maxclients"
    (party_maxplayers). A match with no free slot is refused before connecting. */
 char clients[8],slots[8];
 if(field(p+4,n-4,"com_maxclients",slots,sizeof(slots))&&integer(slots)>0&&
    (field(p+4,n-4,"clients",clients,sizeof(clients))?integer(clients):0)>=integer(slots)){__atomic_store_n(&info_ready,5,__ATOMIC_RELEASE);return;}
 if(field(p+4,n-4,"mapname",map,sizeof(map))&&field(p+4,n-4,"gametype",gametype,sizeof(gametype))){zm_location[0]=0;if(session_modes&16)field(p+4,n-4,"zmlocation",zm_location,sizeof(zm_location));selected_schema_crc=integer(crc);__atomic_store_n(&info_ready,1,__ATOMIC_RELEASE);}
}
static void restore(void){
 if(!pending_restore||session_locked||any_connected())return;
 for(int i=0;i<4;++i)session_set(i,!!(saved_modes&(1u<<i)));
 pending_restore=0;Dvar_SetFromStringByName("ub_dc_active","0");
}
static void ended(void){
 /* Native party teardown can call back into dc_disconnect: finish this teardown once. */
 static int ending;if(ending)return;ending=1;
 if(active)pc_log_write();
 void*origin=Dvar_FindVar("ub_unc_join_origin");const char*o=origin?Dvar_GetString(origin):0;
 if(active&&o&&*o=='1')Dvar_SetFromStringByName("ub_unc_return_pending","1");
 Dvar_SetFromStringByName("ub_unc_join_origin","0");
 unc_migrate_end();unc_award_join(-1);unc_policy_leave();unc_clear_route();
 pc_party_cancel();lobby_request=0;active=0;stage=0;selected_schema_crc=0;initializing=0;pending_restore=mode_changed;mode_changed=0;resolve_cancel();pc_socket_close();pc_codec_reset();pc_settings_reset();restore();
 if(!pending_restore)Dvar_SetFromStringByName("ub_dc_active","0");
 ending=0;
}
void dc_disconnect(int local,int deactivate){
 saved_disconnect(local,deactivate);
 if(active&&stage==2&&!initializing&&!any_connected()){if(pc_party_enabled){if(pc_party_tick()==1){stage=3;unc_follow_note("party back");status("Returned to PC party lobby");return;}unc_follow_note("party lost");}ended();status("Direct session ended; previous network mode restored when unlocked");}
}
static void cancel(void){
 resolve_cancel();resolving=0;
 if(active){if(stage==2){for(int i=0;i<4;++i)if(state(i)>=4)dc_disconnect(i,0);}if(active)ended();}
 status("Direct connect cancelled");
}
/* F87: the host has taken us: in its lobby's party, or connecting to its match after getinfo showed a free slot. */
int dc_join_accepted(void){return active&&((stage==3&&pc_party_follow_joined())||stage==2);}
int dc_join_ui_state(void){if(active&&stage==3&&pc_party_tick()==1)return 0;return active?(stage==2&&state(join_local)>=8?2:1):(resolving?1:0);}
void dc_join_ui_cancel(void){cancel();}
int dc_follow_ready(void){return state(join_local)==0&&!is_server_running()&&!session_locked&&!searching();}
extern U32 pc_scope_kept;
extern void pc_log_write(void);
extern void pc_settings_status(void),pc_settings_reset(void);
extern void pc_clientfield_status(void),pc_clientfield_reset(void);
static void print_status(void){
 pc_clientfield_status();pc_settings_status();number("ub_pc_scope_kept",pc_scope_kept);pc_log_force();
 console_line(status_text);
 char b[160];char*p=decimal(append(b,"stage="),stage);p=decimal(append(p," local="),(U32)join_local);p=decimal(append(p," state="),(U32)state(join_local));p=decimal(append(p," sent="),tx);p=decimal(append(p," received="),rx);decimal(append(p," rejected="),bad_packets);console_line(b);
 OSReport("[Unbound PC13] stage=%u local=%d state=%d sent=%u received=%u rejected=%u\n",stage,join_local,state(join_local),tx,rx,bad_packets);
 number("ub_dc_sent",tx);number("ub_dc_received",rx);number("ub_dc_rejected",bad_packets);
}
int dc_connect_address(const char*);
void dc_connect(void){
 console_line("Connect command received");
 char line[1024],arg[768];Cmd_ArgsBuffer(0,line,sizeof(line));line[sizeof(line)-1]=0;
 U32 i=0,j=0;while(line[i]&&line[i]!=' '&&line[i]!='\t')++i;while(line[i]==' '||line[i]=='\t')++i;
 int quote=line[i]=='"';if(quote)++i;
 while(line[i]&&(quote?line[i]!='"':line[i]!=' '&&line[i]!='\t')){if(j>=sizeof(arg)-1){status("Connect address too long");return;}arg[j++]=line[i++];}
 arg[j]=0;if(quote){if(line[i]!='"'){status("Unclosed connect quote");return;}++i;}
 while(line[i]==' '||line[i]=='\t')++i;if(!j||line[i]){status("Usage: connect IP[:port] | hostname[:port] | http(s)://endpoint.txt");return;}
 dc_zm_location_hint("");
 if(dc_connect_address(arg)){unc_clear_route();unc_policy_leave();unc_award_join(0);}
}
static U32 lobby_crc;
int dc_connect_lobby(const char*arg,U32 hint){
 if(!dc_connect_address(arg))return 0;
 /* Only the two variants already supported by getinfo and schema.c.
    Legacy lists without this key retain the proven cold-start dialect. */
 lobby_crc=hint==pc_schema_crc?pc_schema_crc:pc_schema_cold_crc;
 lobby_request=1;return 1;
}
int dc_connect_address(const char*arg){
 if(active){status("Direct connection already active; leave it before joining");return 0;}
 if(resolving){status("Direct address lookup already in progress");return 0;}
 if(pending_restore){status("Previous connection is still restoring network mode");return 0;}
 if(any_connected()){status("Leave the current game before joining another host");return 0;}
 if(is_server_running()){status("Stop hosting the current game before joining another host");return 0;}
 if(session_locked){status("Session is locked during a transition; wait and retry");return 0;}
 if(searching()){status("Leave the current game/search before using direct connect");return 0;}
 int local=primary_client();if(local<0||local>=4){status("Open a signed-in local player menu before using connect");return 0;}
 if(split()){status("PC13 direct testing currently requires one local player");return 0;}
 if(!endpoint_url(arg)){Endpoint e;if(!endpoint_parse(arg,&e)){status("Invalid game endpoint");return 0;}}
 if(!resolve_start(arg)){status("Address resolver busy or unavailable");return 0;}
 Dvar_SetFromStringByName("ub_unc_join_origin","0");Dvar_SetFromStringByName("ub_unc_return_pending","0");
 lobby_request=0;resolving=1;join_local=local;status("Resolving direct game endpoint...");return 1;
}
static int index_resolving;
int dc_index_resolve(const char*s){if(resolving||index_resolving||active)return 0;if(!resolve_start(s))return 0;index_resolving=1;return 1;}
extern void unc_frame(void),unc_resolved(const Endpoint*,const U8*,const char*);
extern int unc_retry(void);
static void register_commands(void){
 const char*names[]={"connect","pc_connect","dc_cancel","dc_status"};
 void(*functions[])(void)={dc_connect,dc_connect,cancel,print_status};
 for(int i=0;i<4;++i){Cmd*c=Cmd_FindCommand(names[i]);if(c)c->fn=functions[i];else Cmd_AddCommandInternal(names[i],functions[i],&command_nodes[i]);}
 registered=1;last_registration=Sys_Milliseconds();
}
static int own_console_line(const char*s){
 while(*s==' '||*s=='\t')++s;if(*s=='/'||*s=='\\')++s;while(*s==' '||*s=='\t')++s;
 const char*names[]={"connect","pc_connect","dc_status","dc_cancel"};
 for(int i=0;i<4;++i){U32 n=0;while(names[i][n]){char c=s[n];if(c>='A'&&c<='Z')c+=32;if(c!=names[i][n])break;++n;}
  if(!names[i][n]&&(!s[n]||s[n]==' '||s[n]=='\t'))return 1;
 }return 0;
}
void pc_console_key(int local,int key){
 if(local==0&&(key==13||key==191)&&Sys_IsMainThread()&&Key_IsCatcherActive(0,1)){
  char*line=(char*)console_field+24;U32 length=0;
  while(length<256&&line[length])++length;
  if(length<256&&own_console_line(line)){
   register_commands();console_output_visible=1;
   U32 leading=0;while(line[leading]==' '||line[leading]=='\t')++leading;
   if(leading){for(U32 i=0;i<=length-leading;++i)line[i]=line[i+leading];length-=leading;int cursor=*(int*)console_field;*(int*)console_field=cursor>=(int)leading?cursor-(int)leading:0;}
   if(line[0]!='/'&&line[0]!='\\'){
    if(length>=255){status("Direct command is too long; shorten it or begin with /");return;}
    for(U32 i=length+1;i;i--)line[i]=line[i-1];line[0]='/';
    int cursor=*(int*)console_field;*(int*)console_field=cursor>=0&&(U32)cursor<=length?cursor+1:(int)length+1;
   }
  }
 }
 saved_console_key(local,key);
}
void dc_party_game_finished(void){initializing=0;}
void dc_party_game_started(void){initializing=1;stage=2;last_state=~0u;started_at=Sys_Milliseconds();}
/* F127: the match moved to another host (unc_migrate_game.c): the same session, aimed at the new host's address. The
   join's own time limits start again, since the game is about to connect again. */
void dc_migrate_to(U32 ip,U32 port){
 unc_policy_migrate();unc_award_migrating();
 peer.ip=ip;peer.port=(unsigned short)port;started_at=Sys_Milliseconds();last_state=~0u;
}
static void set_join_metadata(void){
 Dvar_SetFromStringByName("ui_mapname",map);Dvar_SetFromStringByName("ui_gametype",gametype);
 if(session_modes&16){
  const char*group=same(gametype,"zclassic")?"zclassic":same(gametype,"zstandard")?"zsurvival":"zencounter";
  Dvar_SetFromStringByName("ui_zm_gamemodegroup",group);
  /* Use the host's exact location: its getinfo reply, else the location its listing row carries. Never inherit a
     previously selected area. */
  const char*location=*zm_location?zm_location:zm_hint;
  Dvar_SetFromStringByName("ui_zm_mapstartlocation",location);
  Dvar_SetFromStringByName("ub_dc_zmlocation",location);
  Dvar_SetFromStringByName("ub_dc_zm_group",group);
  OSReport("[UNC Zombies join] map=%s gametype=%s group=%s location=%s\n",map,gametype,group,location);
 }
}
extern void native_check_signin(int);
extern int pc_codec_active(void);
extern int native_party_username(int,char*,int);
extern U8 native_live_users[];
static void profile_action(unsigned bit,const char*key,const char*value){
 if(!(profile_reports&bit)){profile_reports|=bit;Dvar_SetFromStringByName(key,value);pc_log_write();}
}
/* CL_Connect starts a LAN party invite before CL_ConnectFromParty runs.
   Only the explicit UNC invite enters a PC codec scope on the main thread. */
void unc_check_party_local_player(int local){
 if(active&&stage==3&&lobby_request&&pc_party_enabled&&(session_modes&2)&&!(session_modes&4)&&
    local==join_local&&local>=0&&local<4&&Sys_IsMainThread()&&pc_codec_active()){
  int controller=client_controller(local);
  if(controller>=0&&controller<4){profile_action(1,"ub_unc_local_profile","offline_party_controller");return;}
 }
 native_check_signin(local);
}
void unc_check_local_player(int local){
 /* Only the explicit UNC join path uses the offline local profile. */
 if(active&&stage==2&&initializing&&local==join_local&&local>=0&&local<4){
  int controller=client_controller(local);if(controller>=0&&controller<4){profile_action(2,"ub_unc_local_profile","offline_controller");return;}
 }
 native_check_signin(local);
}
/* Called only at Party_UpdateLocalClient's roster-name lookup. Native
   Live_Base_UserGetName otherwise rejects this exact transient account state
   instead of filling the display name. Keep guest/cached/signed names native. */
int unc_party_username(int controller,char*out,int capacity){
 int invite=stage==3&&lobby_request&&pc_party_enabled&&(session_modes&2)&&pc_codec_active();
 int entering_match=stage==2&&initializing;
 if(!active||(!invite&&!entering_match)||(session_modes&4)||controller<0||controller>=4||
    join_local<0||join_local>=4||!Sys_IsMainThread()||client_controller(join_local)!=controller||
    peer.type!=3||peer.tag!=0x5542||peer.tag2!=0x4443||!peer.ip||!peer.port||!out||capacity<1)
  return native_party_username(controller,out,capacity);
 const U8*u=native_live_users+controller*0x88;
 if(!u[0x30]||u[0x34]||u[0x75]||u[0x86])return native_party_username(controller,out,capacity);
 void*d=Dvar_FindVar("player_name");const char*name=d?Dvar_GetString(d):0;
 if(!name||!*name)name="Player";
 int n=0;while(n+1<capacity&&name[n]){out[n]=name[n];++n;}out[n]=0;
 profile_action(4,"ub_unc_roster_name","offline_party_display");
 return 1;
}
static void begin(void){
 if(any_connected()||is_server_running()||session_locked||searching()||split()){ended();status("Game state changed during lookup; direct join cancelled");return;}
 int controller=client_controller(join_local);if(controller<0||controller>=4){ended();status("No signed-in local controller");return;}
 /* This helper only reads XSESSION_INFO+8 for a 37-byte localhost comparison.
    A blank value intentionally selects its normal remote-client lifecycle. */
 U8 session[80]={0};initializing=1;stage=2;last_state=~0u;
 mode_changed=1;for(int i=0;i<3;++i)session_set(i,0);session_set(3,1);
 set_join_metadata();
 Dvar_SetFromStringByName("ub_dc_mapname",map);
 status("Joining direct host through native challenge, stats and netchan...");
 native_connect_party(controller,session,&peer,0,0,map,gametype);
 initializing=0;started_at=Sys_Milliseconds();
}
extern void pc_animation_frame(void);extern void pc_viewmodel_frame(void);
extern void join_gates_frame(void),unc_client_info_frame(void);
void dc_frame(void){
 pc_codec_frame();pc_clientfield_reset();static int init=0;
 if(!Sys_IsMainThread()){previous_usb_frame();return;}
 PERF_BEGIN(info);unc_client_info_frame();pc_log_frame();tilt_frame();
 unc_profile_frame();unc_award_frame();unc_progress_frame();unc_policy_frame();
 pad_watch_frame();join_gates_frame();PERF_END(info,PS_FC_INFO);
 if(!Dvar_FindVar("ub_unc"))Dvar_SetFromStringByName("ub_unc","129.80.133.88:20800");
 void*missing_map=Dvar_FindVar("ub_unc_missing_map");
 if(active&&pc_party_enabled&&missing_map&&*Dvar_GetString(missing_map)){
  cancel();Dvar_SetFromStringByName("ub_unc_return_pending","1");status("The selected map is not installed. Returned to Unbound Online.");return;
 }
 PERF_BEGIN(host);host_frame();host_party_frame();pc_voice_frame();host_index_frame();PERF_END(host,PS_FC_HOST);
 PERF_BEGIN(browser);unc_frame();PERF_END(browser,PS_FC_UNC);
 PERF_BEGIN(other);unc_presence_frame();pc_animation_frame();pc_viewmodel_frame();PERF_END(other,PS_FC_OTHER);
 if(!registered||(U32)(Sys_Milliseconds()-last_registration)>=1000)register_commands();
 if(!init){init=1;status("PC13 ready: initialized entity offsets; connect output is visible");Dvar_SetFromStringByName("ub_dc_build","UNC_FRONTEND_F61_CLASS_ITEMS");Dvar_SetFromStringByName("ub_pc_entity_layout","native_constructor_offsets_verified");
  if(!Dvar_FindVar("ub_pc_framed"))Dvar_SetFromStringByName("ub_pc_framed","1");Dvar_SetFromStringByName("ub_dc_active","0");
 }
 restore();U32 now=Sys_Milliseconds();Endpoint e;U8 ip[4];const char*failure=0;
 int resolved=resolve_take(&e,ip,&failure);
 if(resolved&&index_resolving){index_resolving=0;unc_resolved(&e,ip,failure);resolved=0;}
 if(resolved&&resolving){
  resolving=0;if(failure){status(failure);return;}
  if(any_connected()||is_server_running()||session_locked||searching()){status("Game state changed during lookup; direct join cancelled");return;}
  if(!pc_socket_open()){status("Could not open private PC UDP socket");return;}
  saved_modes=session_modes;peer.ip=((U32)ip[0]<<24)|((U32)ip[1]<<16)|((U32)ip[2]<<8)|ip[3];
  peer.port=e.port;peer.type=3;peer.netid=4;peer.protocol=0x457;mark(&peer);
  keep_last_match();
  const char*clear[]={"ub_weapon_table_status","ub_weapon_table_rows","ub_weapon_table_initial_count","ub_weapon_table_count","ub_weapon_status","ub_weapon_name","ub_weapon_slot","ub_weapon_host_id","ub_weapon_local_id","ub_weapon_asset","ub_weapon_local_variants","ub_weapon_host_variants","ub_stats_status","ub_stats_source_header","ub_stats_source_length","ub_stats_source_nonzero","ub_stats_output_header","ub_stats_compressed_bytes","ub_stats_pump_calls","ub_stats_compress_calls","ub_stats_chunk_count","ub_join_serverid_sync","ub_join_local_serverid","ub_join_config_serverid","ub_join_wire_serverid","ub_join_wire_qport","ub_gts_status","ub_cf_match","ub_snap_status"};
  for(U32 k=0;k<sizeof(clear)/sizeof(*clear);++k)Dvar_SetFromStringByName(clear[k],"");
  if(profile_reports){Dvar_SetFromStringByName("ub_unc_local_profile","");Dvar_SetFromStringByName("ub_unc_roster_name","");profile_reports=0;}
  tx=rx=bad_packets=0;info_ready=0;dc_fail=0;map[0]=gametype[0]=zm_location[0]=0;active=1;stage=1;started_at=now;last_query=now-1000;
  Dvar_SetFromStringByName("ub_dc_active","1");status("Requesting direct host map and game mode...");
  if(lobby_request){mode_changed=1;for(int m=0;m<4;++m)session_set(m,m==1||m==3);stage=3;selected_schema_crc=lobby_crc==pc_schema_crc?pc_schema_crc:pc_schema_cold_crc;pc_party_start();status("Joining PC lobby through native party lifecycle...");}
  OSReport("[Unbound PC1] target %u.%u.%u.%u:%u\n",ip[0],ip[1],ip[2],ip[3],e.port);
 }
 if(!active)return;
 unc_migrate_frame();                         /* F127 */
 static U32 last_heartbeat;
 if(stage==2&&!initializing)pc_stats_pump(join_local);
 if(now-last_heartbeat>=15000){last_heartbeat=now;number("ub_dc_state",state(join_local));pc_log_write();}
 if(stage==1){
  if(any_connected()||is_server_running()||session_locked||searching()){ended();status("Another game/search started; direct lookup cancelled");return;}
  U32 ready=__atomic_load_n(&info_ready,__ATOMIC_ACQUIRE);
  if(ready==1){begin();return;}if(ready>=2){dc_fail=ready==5?1:3;ended();status(ready==2?"Host is in a different MP/ZM mode":ready==3?"Host is not PC protocol 2091":ready==5?"That match is full.":"Host netfield schema differs from this PC-source build");return;}
  if((U32)(now-started_at)>8000){dc_fail=2;ended();if(unc_retry())return;status("Host info timed out: check address, UDP reachability and ub_pc_framed");return;}
  if((U32)(now-last_query)>=1000){last_query=now;
   static const U8 query[]={255,255,255,255,'g','e','t','i','n','f','o',' ','u','b','_','d','c','1'};

   dc_send(client_network(join_local),(int)sizeof(query),query,&peer);
  }
 }else if(stage==3){if(pc_party_tick()<0){int refused=pc_party_refused();dc_fail=refused==1?1:refused?3:2;unc_follow_note(refused==1?"lobby full":"party ended");ended();
   status(refused==1?"That lobby is full.":refused?"The lobby refused the join.":"PC party join ended; see content/unbound/logs/pc_connect_diagnostics.txt");}
 }else if(stage==2){
  U32 s=(U32)state(join_local);if(s!=last_state){last_state=s;number("ub_dc_state",s);OSReport("[Unbound PC1] native client state=%u sent=%u received=%u\n",s,tx,rx);}
  if(s<8||s>=10)load_wait=0;
  if(s<4){if(pc_party_enabled){if(pc_party_tick()==1){stage=3;unc_follow_note("party back");status("Returned to PC party lobby");return;}unc_follow_note("party lost");}ended();status("Native join ended; check game error and dc_status");}
  else if(s<8&&(U32)(now-started_at)>45000){cancel();status("Direct join timed out before loading the map");}
  else if(s>=8&&s<10){if(!load_wait)load_wait=now;else if((U32)(now-load_wait)>JOIN_ACTIVE_LIMIT_MS){load_wait=0;cancel();status("Join never reached the match; returned to the menu. Gates are in pc_connect_diagnostics.txt");}}
 }
}
