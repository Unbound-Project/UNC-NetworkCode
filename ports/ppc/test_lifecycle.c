void pc_voice_frame(void){}
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "direct.c"
static int award_ticks,policy_ticks,award_disconnects,transfer_step;
void unc_policy_frame(void){++policy_ticks;}
void unc_award_frame(void){++award_ticks;}
void unc_award_join(int blocked){if(blocked<0)++award_disconnects;}
void unc_policy_leave(void){}
void unc_clear_route(void){}
void unc_policy_migrate(void){assert(!transfer_step);transfer_step=1;}
void unc_award_migrating(void){assert(transfer_step==1);transfer_step=2;}
U32 pc_party_enabled;int pc_party_refused(void){return 0;}int pc_party_follow_joined(void){return 0;}void pc_party_start(void){}static int reenter,cancels;void pc_party_cancel(void){++cancels;if(reenter&&cancels<4)dc_disconnect(0,0);pc_party_enabled=0;}static int party_ready;int pc_party_tick(void){return party_ready;}
U8 client_ui[0x464*4],session_locked,broadcast_open,broadcast_socket[64];volatile U32 session_modes;
U8 console_field[280],console_output_visible;static int main_thread=1,catcher=1,console_keys;
void*native_prober;static U32 clock_ms;static int searching_flag,resolve_pending,resolve_ready,sockets,connects,stock_compare,frames;
static char command_line[1024],console_log[8192];static Cmd*commands[8];static int commands_count;
typedef struct{char key[64],value[192];} KV;static KV vars[128];static int count;
U32 Sys_Milliseconds(void){return clock_ms;}
U32 pc_scope_kept;void pc_codec_frame(void){}void pc_stats_pump(int n){(void)n;}static int log_writes;static U32 logged_stage;void pc_log_write(void){++log_writes;logged_stage=stage;}void pc_settings_status(void){}void pc_settings_reset(void){}void pc_clientfield_status(void){}void pc_clientfield_reset(void){}
void previous_usb_frame(void){++frames;}
void pc_animation_frame(void){}
void unc_frame(void){previous_usb_frame();}
static int migrate_frames,migrate_ends;void unc_migrate_frame(void){++migrate_frames;}void unc_migrate_end(void){++migrate_ends;}   /* F127 */
void unc_client_info_frame(void){}
void unc_presence_frame(void){}
void unc_resolved(const Endpoint*e,const U8*i,const char*f){(void)e;(void)i;(void)f;}
int unc_retry(void){return 0;}void OSReport(const char*f,...){(void)f;}
void*Dvar_FindVar(const char*n){for(int i=0;i<count;++i)if(!strcmp(vars[i].key,n))return &vars[i];return 0;}
const char*Dvar_GetString(const void*p){return ((const KV*)p)->value;}
void Dvar_SetFromStringByName(const char*k,const char*v){KV*p=Dvar_FindVar(k);if(!p){assert(count<128);p=&vars[count++];snprintf(p->key,sizeof(p->key),"%s",k);}snprintf(p->value,sizeof(p->value),"%s",v);}
void Cmd_ArgsBuffer(int i,char*b,int n){assert(i==0);snprintf(b,(size_t)n,"%s",command_line);}
Cmd*Cmd_FindCommand(const char*n){for(int i=0;i<commands_count;++i)if(!strcmp(commands[i]->name,n))return commands[i];return 0;}
void Cmd_AddCommandInternal(const char*n,void(*f)(void),Cmd*c){assert(!Cmd_FindCommand(n)&&commands_count<8);c->name=n;c->fn=f;commands[commands_count++]=c;}
void CL_ConsolePrint(int a,int b,const char*c,int d,int e,int f){(void)a;(void)b;(void)d;(void)e;(void)f;assert(c[strlen(c)-1]=='\n');assert(strlen(console_log)+strlen(c)<sizeof(console_log));strcat(console_log,c);}
int Sys_IsMainThread(void){return main_thread;}
int Key_IsCatcherActive(int local,int flags){assert(local==0&&flags==1);return catcher;}
void saved_console_key(int local,int key){
 (void)local;++console_keys;if(key!=13&&key!=191)return;
 const char*line=(const char*)console_field+24;
 /* Native Console_Key 02130678..02130770: / and backslash execute;
    other text is queued as cmd say. This models the previously missed path. */
 if(*line=='/'||*line=='\\')snprintf(command_line,sizeof(command_line),"%s",line+1);
 else snprintf(command_line,sizeof(command_line),"cmd say %s",line);
 char name[64];U32 i=0;while(command_line[i]&&command_line[i]!=' '&&command_line[i]!='\t'&&i<63){name[i]=command_line[i];++i;}name[i]=0;
 Cmd*c=Cmd_FindCommand(name);if(c&&c->fn)c->fn();
}
static void enter_text(const char*text,int key){memset(console_field,0,sizeof(console_field));snprintf((char*)console_field+24,256,"%s",text);*(int*)console_field=(int)strlen(text);pc_console_key(0,key);}
int primary_client(void){return 0;}int client_controller(int n){return n;}int is_server_running(void){return 0;}int client_network(int n){return n;}int local_used(int n){return n==0;}
int native_search_busy(void){return searching_flag;}
void session_set(int i,int v){if(v)session_modes|=1u<<i;else session_modes&=~(1u<<i);}
void saved_disconnect(int n,int deactivate){(void)deactivate;*(U32*)(client_ui+n*0x464+8)=0;}
int saved_compare(const Adr*a,const Adr*b){(void)a;(void)b;++stock_compare;return 13;}int saved_basecompare(const Adr*a,const Adr*b,int c){(void)c;return saved_compare(a,b);}int saved_task(const Adr*a){(void)a;return 17;}
int resolve_start(const char*s){Endpoint e;assert(endpoint_parse(s,&e)&&!strcmp(e.host,"10.0.0.161")&&e.port==4976);if(resolve_pending)return 0;resolve_pending=1;return 1;}
int resolve_take(Endpoint*e,U8 ip[4],const char**failure){if(!resolve_ready)return 0;resolve_ready=resolve_pending=0;e->port=4976;ip[0]=10;ip[1]=ip[2]=0;ip[3]=161;*failure=0;return 1;}
void resolve_cancel(void){resolve_pending=0;}
int pc_socket_open(void){++sockets;return 1;}void pc_socket_close(void){--sockets;assert(sockets>=0);}void pc_codec_reset(void){}
int dc_send(int a,int b,const void*c,const Adr*d){(void)a;(void)b;(void)c;(void)d;return 1;}
void native_connect_party(int controller,const void*session,const Adr*a,int b,int c,const char*m,const char*g){(void)session;(void)b;(void)c;assert(controller==0&&a->port==4976&&!strcmp(m,"mp_skate")&&!strcmp(g,"tdm"));assert((session_modes&15)==8);assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_mapname")),m));assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_gametype")),g));++connects;*(U32*)(client_ui+8)=4;}
static void request(void){console_output_visible=0;enter_text("connect 10.0.0.161",13);assert(resolving&&console_output_visible==1&&!strcmp(command_line,"connect 10.0.0.161"));assert(strstr(console_log,"Connect command received")&&strstr(console_log,"Resolving direct game endpoint"));resolve_ready=1;dc_frame();assert(active&&stage==1&&sockets==1);}
static void info(U32 crc){U8 p[512];int n=snprintf((char*)p+4,sizeof(p)-4,"infoResponse\n\\protocol\\2091\\netfieldchk\\%u\\sessionmode\\0\\mapname\\mp_skate\\gametype\\tdm",crc);memset(p,255,4);pc_host_info(p,(U32)n+4);}
static int native_signins;void native_check_signin(int n){(void)n;++native_signins;}
static int invite_scope;int pc_codec_active(void){return invite_scope;}
U8 native_live_users[4*0x88];
static int native_names;
int native_party_username(int c,char*out,int n){
 (void)c;++native_names;if(out&&n>0)snprintf(out,(size_t)n,"native");return 7;
}
static void test_roster_name(void){
 char buffer[9];memset(buffer,0xa5,sizeof(buffer));
 active=1;stage=3;pc_party_enabled=lobby_request=invite_scope=main_thread=1;
 join_local=0;session_modes=2|8|16;peer.ip=1;peer.port=4976;peer.type=3;mark(&peer);
 native_live_users[0x30]=1;Dvar_SetFromStringByName("player_name","Tony's roster");
 assert(unc_party_username(0,buffer,8)==1&&!strcmp(buffer,"Tony's ")&&(U8)buffer[8]==0xa5&&!native_names);
 int writes=log_writes;assert(unc_party_username(0,buffer,8)==1&&log_writes==writes);
 Dvar_SetFromStringByName("player_name","");assert(unc_party_username(0,buffer,8)==1&&!strcmp(buffer,"Player"));
 const int alternate[]={0x34,0x75,0x86};
 for(unsigned i=0;i<3;++i){native_live_users[alternate[i]]=1;assert(unc_party_username(0,buffer,8)==7);native_live_users[alternate[i]]=0;}
 native_live_users[0x30]=0;assert(unc_party_username(0,buffer,8)==7);native_live_users[0x30]=1;
 assert(unc_party_username(1,buffer,8)==7);invite_scope=0;assert(unc_party_username(0,buffer,8)==7);invite_scope=1;
 session_modes|=4;assert(unc_party_username(0,buffer,8)==7);session_modes&=~4u;
 stage=2;initializing=1;assert(unc_party_username(0,buffer,8)==1);initializing=0;assert(unc_party_username(0,buffer,8)==7);
 stage=3;peer.tag=0;assert(unc_party_username(0,buffer,8)==7);mark(&peer);
 main_thread=0;assert(unc_party_username(0,buffer,8)==7);main_thread=1;
 active=0;assert(unc_party_username(0,buffer,8)==7&&native_names==11);
 native_live_users[0x30]=0;invite_scope=pc_party_enabled=lobby_request=stage=session_modes=0;
}
int main(void){
 test_roster_name();
 active=1;stage=3;lobby_request=1;pc_party_enabled=1;join_local=0;invite_scope=1;main_thread=1;
 session_modes=2|8|16;unc_check_party_local_player(0);assert(!native_signins);
 session_modes|=4;unc_check_party_local_player(0);assert(native_signins==1);
 session_modes=2|8;unc_check_party_local_player(0);assert(native_signins==1);
 unc_check_party_local_player(1);assert(native_signins==2);
 main_thread=0;unc_check_party_local_player(0);assert(native_signins==3);main_thread=1;
 invite_scope=0;unc_check_party_local_player(0);assert(native_signins==4);invite_scope=1;
 lobby_request=0;unc_check_party_local_player(0);assert(native_signins==5);lobby_request=1;
 pc_party_enabled=0;unc_check_party_local_player(0);assert(native_signins==6);pc_party_enabled=1;
 stage=2;unc_check_party_local_player(0);assert(native_signins==7);
 stage=3;active=0;unc_check_party_local_player(0);assert(native_signins==8);
 native_signins=invite_scope=lobby_request=pc_party_enabled=session_modes=0;stage=0;
 active=0;unc_check_local_player(0);assert(native_signins==1);active=1;stage=2;initializing=1;join_local=0;unc_check_local_player(0);assert(native_signins==1);unc_check_local_player(1);assert(native_signins==2);initializing=0;unc_check_local_player(0);assert(native_signins==3);active=0;stage=0;
 U8 prober_fixture[0x1dbc]={0};native_prober=prober_fixture;
 for(U32 st=0;st<10;++st){memcpy(prober_fixture+0x1db8,&st,4);searching_flag=0;assert(searching()==(st==1||st==7));searching_flag=1;assert(searching());}
 searching_flag=0;native_prober=0;

 stage=1;int initial_logs=log_writes;status("early lookup failed");assert(log_writes==initial_logs+1&&logged_stage==1);stage=0;

 active=1;stage=3;pc_party_enabled=1;party_ready=1;
 dc_party_game_started();assert(initializing&&stage==2);
 dc_disconnect(0,0);assert(active&&stage==2&&initializing);
 dc_party_game_finished();assert(!initializing);
 dc_disconnect(0,0);assert(active&&stage==3);
 active=0;stage=0;pc_party_enabled=0;party_ready=0;

 dc_frame();assert(commands_count==4&&Cmd_FindCommand("connect")->fn==dc_connect&&Cmd_FindCommand("pc_connect")->fn==dc_connect);
 Cmd_FindCommand("connect")->fn=print_status;clock_ms=1000;dc_frame();assert(Cmd_FindCommand("connect")->fn==dc_connect&&commands_count==4);
 session_modes=2;searching_flag=1;strcpy(command_line,"pc_connect 10.0.0.161:4976");Cmd_FindCommand("pc_connect")->fn();assert(!resolving&&!active&&strstr(console_log,"Leave the current game/search"));searching_flag=0;
 session_locked=1;assert(!dc_connect_address("10.0.0.161")&&strstr(status_text,"Session is locked"));session_locked=0;
 *(U32*)(client_ui+8)=4;assert(!dc_connect_address("10.0.0.161")&&strstr(status_text,"Leave the current game"));*(U32*)(client_ui+8)=0;
 request();session_modes=4;searching_flag=1;dc_frame();assert(!active&&!pending_restore&&session_modes==4&&sockets==0);searching_flag=0;
 Dvar_SetFromStringByName("ub_pb_busy","1"); /* UNC join reply arrives before UI busy publication clears. */
 session_modes=2;request();info(pc_schema_cold_crc);dc_frame();assert(active&&stage==2&&selected_schema_crc==pc_schema_cold_crc);dc_disconnect(0,0);assert(!selected_schema_crc&&session_modes==2);connects=0;
 session_modes=2;request();info(pc_schema_crc);dc_frame();assert(active&&stage==2&&connects==1&&mode_changed);dc_disconnect(0,0);assert(!active&&!pending_restore&&!mode_changed&&session_modes==2&&sockets==0);
 /* F81: the next join keeps a summary of the last match's stats and weapon lines before clearing them. */
 int connects_before=connects,frames_before=frames;
 Dvar_SetFromStringByName("ub_dc_mapname","mp_hijacked");Dvar_SetFromStringByName("ub_class_command","mr 96 6 custom2");
 Dvar_SetFromStringByName("ub_stats_status","converted_offline_profile_48_to_49");Dvar_SetFromStringByName("ub_stats_source_length","848");
 Dvar_SetFromStringByName("ub_stats_source_header","1a2b3c4d00000030000002beef000000");Dvar_SetFromStringByName("ub_stats_output_header","a1b2c3d400000031000002beef000000");
 Dvar_SetFromStringByName("ub_stats_compressed_bytes","512");Dvar_SetFromStringByName("ub_stats_chunk_count","1");Dvar_SetFromStringByName("ub_weapon_status","ok");
 session_modes=2;request();info(pc_schema_crc);dc_frame();
 assert(!strcmp(Dvar_GetString(Dvar_FindVar("ub_last_match")),"map=mp_hijacked class=mr_96_6_custom2 stats=converted_offline_profile_48_to_49 len=848 in=1a2b3c4d00000030 out=a1b2c3d400000031 bytes=512 chunks=1 weapon=ok"));
 assert(!*Dvar_GetString(Dvar_FindVar("ub_stats_status")));dc_disconnect(0,0);
 /* With no match since, the summary is kept as it was. */
 session_modes=2;request();info(pc_schema_crc);dc_frame();assert(!strncmp(Dvar_GetString(Dvar_FindVar("ub_last_match")),"map=mp_hijacked",15));dc_disconnect(0,0);connects=connects_before;frames=frames_before;
 Adr a=peer,b=peer;assert(dc_compare(&a,&b)==13&&dc_task(&a)==17);active=1;assert(dc_compare(&a,&b)==0&&dc_task(&a)==2);b.ip++;assert(dc_compare(&a,&b)!=0);active=0;
 request();clock_ms+=9000;dc_frame();assert(!active&&session_modes==2&&sockets==0);
 request();info(2880998289u);dc_frame();assert(!active&&session_modes==2&&sockets==0&&connects==1);
 request();Dvar_SetFromStringByName("ub_unc_join_origin","1");cancel();assert(!active&&session_modes==2&&sockets==0);
 assert(!strcmp(Dvar_GetString(Dvar_FindVar("ub_unc_return_pending")),"1"));
 assert(!strcmp(Dvar_GetString(Dvar_FindVar("ub_unc_join_origin")),"0"));
 enter_text("connect",13);assert(strstr(console_log,"Usage: connect"));
 console_output_visible=0;enter_text("dc_status",191);assert(console_output_visible&&strstr(console_log,"stage=")&&strstr(console_log,"sent=")&&strstr(console_log,"received="));
 enter_text("/dc_status",13);assert(!strcmp(command_line,"dc_status"));
 enter_text("\\dc_status",13);assert(!strcmp(command_line,"dc_status"));
 enter_text("  /dc_status",13);assert(!strcmp(command_line,"dc_status"));
 console_output_visible=0;enter_text("hello world",13);assert(!strcmp(command_line,"cmd say hello world")&&!console_output_visible);
 enter_text("connectx 10.0.0.161",13);assert(!strcmp(command_line,"cmd say connectx 10.0.0.161"));
 enter_text("/quit",13);assert(!strcmp(command_line,"quit"));
 enter_text("dc_status",9);assert(!strcmp((char*)console_field+24,"dc_status"));
 catcher=0;enter_text("dc_status",13);assert(!strcmp(command_line,"cmd say dc_status"));catcher=1;
 main_thread=0;enter_text("dc_status",13);assert(!strcmp(command_line,"cmd say dc_status"));main_thread=1;
 session_modes=16;
 U8 zm[512];memset(zm,255,4);int zn=snprintf((char*)zm+4,sizeof(zm)-4,"infoResponse\n\\protocol\\2091\\netfieldchk\\%u\\sessionmode\\1\\mapname\\zm_transit\\gametype\\zstandard\\zmlocation\\town",pc_schema_cold_crc);
 pc_host_info(zm,(U32)zn+4);assert(info_ready==1&&!strcmp(zm_location,"town"));set_join_metadata();
 assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")),"town")&&!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_gamemodegroup")),"zsurvival"));
 strcpy(gametype,"zclassic");set_join_metadata();assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_gamemodegroup")),"zclassic"));
 strcpy(gametype,"zgrief");set_join_metadata();assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_gamemodegroup")),"zencounter"));
 zm_location[0]=0;set_join_metadata();assert(!*Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")));
 /* F84: no zmlocation in the reply: the joined row's listed location; the reply wins when it has one. */
 dc_zm_location_hint("farm");set_join_metadata();assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")),"farm")&&!strcmp(Dvar_GetString(Dvar_FindVar("ub_dc_zmlocation")),"farm"));
 strcpy(zm_location,"town");set_join_metadata();assert(!strcmp(Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")),"town"));
 zm_location[0]=0;dc_zm_location_hint("");set_join_metadata();assert(!*Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")));
 session_modes=0;strcpy(zm_location,"farm");set_join_metadata();assert(!*Dvar_GetString(Dvar_FindVar("ui_zm_mapstartlocation")));
 /* A refused location leaves no stale tail from an earlier, longer value. */
 session_modes=16;info_ready=0;strcpy(zm_location,"longerplace");
 {U8 bad[512];memset(bad,255,4);int bn=snprintf((char*)bad+4,sizeof(bad)-4,"infoResponse\n\\protocol\\2091\\netfieldchk\\%u\\sessionmode\\1\\mapname\\zm_transit\\gametype\\zstandard\\zmlocation\\to!wn",pc_schema_cold_crc);
  pc_host_info(bad,(U32)bn+4);assert(info_ready==1&&!zm_location[0]&&!strcmp(map,"zm_transit"));}
 session_modes=0;
 /* F87: the host's own count. A match with no free slot is refused before connecting (5); one free slot, no
    "clients" key (SVC_Info leaves it out at 0) or no slot count is not. */
 {const char*cases[][2]={{"\\clients\\12\\com_maxclients\\12","5"},{"\\clients\\13\\com_maxclients\\12","5"},{"\\clients\\11\\com_maxclients\\12","1"},
   {"\\com_maxclients\\4","1"},{"\\clients\\4","1"},{"\\clients\\4\\com_maxclients\\0","1"}};
  for(U32 c=0;c<sizeof(cases)/sizeof(*cases);++c){U8 f[512];memset(f,255,4);info_ready=0;
   int fn=snprintf((char*)f+4,sizeof(f)-4,"infoResponse\n\\protocol\\2091\\netfieldchk\\%u\\sessionmode\\0\\mapname\\mp_skate\\gametype\\tdm%s",pc_schema_cold_crc,cases[c][0]);
   pc_host_info(f,(U32)fn+4);assert(info_ready==(U32)(cases[c][1][0]-'0'));}}
 puts("PASS: host Zombies location and mode group propagate before preload; empty location clears stale area; MP isolated; F87 a match with no free slot is refused before connecting");
 int frames_before_watch=frames;
 /* Loaded but never active: the wait is continuous, so a restart after a long match gets the full limit. */
 request();info(pc_schema_crc);dc_frame();assert(active&&stage==2);
 *(U32*)(client_ui+8)=10;clock_ms+=900000;dc_frame();assert(active&&stage==2);
 *(U32*)(client_ui+8)=9;clock_ms+=1000;dc_frame();assert(active&&stage==2);
 clock_ms+=179000;dc_frame();assert(active&&stage==2);
 *(U32*)(client_ui+8)=10;clock_ms+=1000;dc_frame();assert(active&&stage==2);
 *(U32*)(client_ui+8)=9;clock_ms+=1000;dc_frame();clock_ms+=180000;dc_frame();assert(active&&stage==2);
 clock_ms+=1;dc_frame();assert(!active&&sockets==0&&strstr(status_text,"never reached the match")&&!load_wait);
 *(U32*)(client_ui+8)=0;dc_frame();
 /* Native party teardown that calls back into dc_disconnect ends the session once, not recursively. */
 request();info(pc_schema_crc);dc_frame();assert(active&&stage==2);
 initializing=0;pc_party_enabled=1;party_ready=0;reenter=1;cancels=0;
 dc_disconnect(0,0);reenter=0;assert(cancels==1&&!active&&!stage);
 frames=frames_before_watch;
 /* F127: the follower is ticked in a session and told when one ends; a migration re-aims the session and keeps the rest of the address */
 assert(migrate_frames>0&&migrate_ends>0&&award_ticks>0&&policy_ticks==award_ticks&&award_disconnects==migrate_ends);
 {Adr before=peer;dc_migrate_to(0x0a000009,4977);assert(peer.ip==0x0a000009&&peer.port==4977&&peer.type==before.type&&peer.netid==before.netid&&peer.tag==before.tag&&peer.tag2==before.tag2&&peer.protocol==before.protocol);peer=before;}
 assert(transfer_step==2&&award_disconnects==migrate_ends);
 assert(frames==13&&console_keys>10);puts("PASS: native-console bare vs slash routing, exact connect 10.0.0.161 entry, keypad Enter, output-history visibility, ordinary chat/other commands untouched, registration/repair, alias, lifecycle, stock-mode restoration, timeout and cancellation");return 0;
}

void pc_viewmodel_frame(void){}



void pc_log_force(void){pc_log_write();}void pc_log_frame(void){}void tilt_frame(void){}void unc_profile_frame(void){}void unc_progress_frame(void){}void pad_watch_frame(void){}void unc_follow_note(const char*s){(void)s;}
