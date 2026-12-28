#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "host_index.c"
static int modified,unlocked;
int unc_match_modified(void){return modified;}
int unc_effective_unlock(void){return unlocked;}
static const char*mm_id_test="",*mm_rev_test="",*mm_name_test="";
const char*unc_mm_id(void){return mm_id_test;}const char*unc_mm_revision(void){return mm_rev_test;}const char*unc_mm_name(void){return mm_name_test;}
static U32 now=10001;static int on,sends,in_party,leader=1,members=1,capacity=18,byes;static U32 last_ip;static unsigned short last_port;static char sent[1401];
volatile U32 active;U8 native_lobby[0xb400] __attribute__((aligned(4)));
volatile U32 stage;int pc_party_enabled;void *return_max,*return_local_max;
static const char*opened;static int party_arg,wake_calls,catcher,null_flag;static char return_note[40];
static char return_pending[4]="0",join_origin[4]="0",return_ask[80];        /* F147 */
U8 client_ui[0x464] __attribute__((aligned(4)));
static char pg_ready[12],pg_ack[12],pg_token[12],pg_wake[12],pg_root[65],pg_ctrl[12],pg_status_text[64];
int client_controller(int local){assert(local==0);return 2;}
const char *native_root_name(int c){assert(c==2);return "UIRoot0";}
void native_lobby_catcher(int local,int enable){assert(local==0&&enable==1);++catcher;}
static int lobby_saves;void pc_log_write(void){++lobby_saves;}
U32 host_lobby_ignored;static U32 party_stats[10];void host_party_stats(U32*o){memcpy(o,party_stats,sizeof(party_stats));}void host_party_report(void){}
static char lobby_index[256],lobby_party[256];
int is_server_running(void){return on;}
void native_setup_lobby(int l,int party,const char*n,int m,void*x,void*y,int z){(void)l;(void)m;(void)x;(void)y;(void)z;opened=n;party_arg=party;if(!n){++wake_calls;in_party=1;assert(l==0&&!party&&m==1&&z==null_flag);}}
static int script_ready=1;int menu_script_ready(void){return script_ready;}   /* F116: is modsmenu.lua loaded in the menu VM */
int native_party_in(void*p){assert(p==native_lobby);return in_party;}
int native_party_host(void*p){assert(p==native_lobby);return leader;}
int host_party_count(const void*p){assert(p==native_lobby);return members;}
void host_index_poll(void){}
static U32 local_ip=0x0a0000a9;static int pokes,lan_queries,idle_status_writes;
static FILE*wire_fixture;
U32 host_lan_ip(void){++lan_queries;return local_ip;}
const U32 pc_schema_cold_crc=71093125;static U32 clients[18*0x4e100/4];U8*host_clients=(U8*)clients;
int host_enabled(void){return on;}
static int socket_calls, socket_available=1;
int host_socket_open(void){++socket_calls;return socket_available;}
U32 Sys_Milliseconds(void){return now;}
int host_raw_send(U32 ip,unsigned short port,const void*b,int n){assert(n<1401);last_ip=ip;last_port=port;memcpy(sent,b,(size_t)n);sent[n]=0;++sends;if(!strcmp(sent,"T6IX1 poke"))++pokes;if(!strncmp(sent,"T6IX1 bye",9))++byes;if(wire_fixture&&(!strncmp(sent,"T6IX1 hb ",9)||!strncmp(sent,"T6IX1 bye ",10))){fprintf(wire_fixture,"%d\n",n);assert(fwrite(b,1,(size_t)n,wire_fixture)==(size_t)n);}return 1;}
void*Dvar_FindVar(const char*k){return (void*)k;}
static const char*name="Host\\test\nname",*pin="",*map="",*ui_map="mp_skate",*mode="tdm",*ui_mode="tdm",*location="town",*request="0";
const char*Dvar_GetString(const void*p){const char*k=p;return !strcmp(k,"ub_unc_return_pending")?return_pending:!strcmp(k,"ub_unc_join_origin")?join_origin:!strcmp(k,"ub_unc_pg_ack")?pg_ack:!strcmp(k,"ub_unc_pg_ready")?pg_ready:!strcmp(k,"mapname")?map:!strcmp(k,"g_gametype")?mode:!strcmp(k,"ui_mapname")?ui_map:!strcmp(k,"ui_gametype")?ui_mode:!strcmp(k,"ui_zm_mapstartlocation")?location:!strcmp(k,"ui_zm_gamemodegroup")?"zsurvival":!strcmp(k,"ub_unc_host")?request:!strcmp(k,"ub_unc_host_name")?name:!strcmp(k,"ub_unc_host_pin")?pin:!strcmp(k,"player_name")?"Tony":"";}
int Dvar_GetInt(const void*p){(void)p;return capacity;}
void Dvar_SetFromStringByName(const char*k,const char*v){
 if(!strcmp(k,"ub_lobby_index")){assert(strlen(v)<192);strcpy(lobby_index,v);return;}
 if(!strcmp(k,"ub_lobby_party")){assert(strlen(v)<192);strcpy(lobby_party,v);return;}
 if(!strcmp(k,"ub_unc_pg_ready"))strcpy(pg_ready,v);
 if(!strcmp(k,"ub_unc_pg_ack"))strcpy(pg_ack,v);
 if(!strcmp(k,"ub_unc_pg_wake"))strcpy(pg_wake,v);
 if(!strcmp(k,"ub_unc_pg_token"))strcpy(pg_token,v);
 if(!strcmp(k,"ub_unc_pg_root"))strcpy(pg_root,v);
 if(!strcmp(k,"ub_unc_pg_controller"))strcpy(pg_ctrl,v);
 if(!strcmp(k,"ub_unc_pg_status"))strcpy(pg_status_text,v);
 if(!strcmp(k,"ub_unc_return")){assert(strlen(v)<sizeof return_note);strcpy(return_note,v);}
 if(!strcmp(k,"ub_unc_return_pending")){assert(strlen(v)<sizeof return_pending);strcpy(return_pending,v);}
 if(!strcmp(k,"ub_unc_return_ask")){assert(strlen(v)<sizeof return_ask);strcpy(return_ask,v);}
 if(!strcmp(k,"ub_unc_host_status")&&!strcmp(v,"not_hosting"))++idle_status_writes;}
static void receive(const char*s){assert(host_index_receive(IX_IP,IX_PORT,(const U8*)s,(U32)strlen(s)));host_index_frame();}
/* Model a natural Gun Game win on Hijacked without UI_SetupLobby delivery. */
static void natural_end(void) {
    *(U32 *)(native_lobby + 0x9518) = *(U32 *)(native_lobby + 0x9510) = 1;
    request = "1";
    active = 0;
    session_modes = 2;
    on = 1;
    in_party = 0;
    host_postgame_frame(0); /* pre-load is not a played match */
    assert(!postgame.saw_match && !postgame.waiting);
    host_postgame_frame(1);
    on = 0;
    host_postgame_frame(0);
}
static void verify_postgame(void) {
    int before = wake_calls;
    *(U32 *)(client_ui + 8) = 10;
    natural_end();
    assert(postgame.waiting && !postgame.offered && wake_calls == before);
    *(U32 *)(client_ui + 8) = 0; now += 200;
    host_postgame_frame(0);
    assert(postgame.offered && !postgame.woke && catcher == 1);
    assert(!strcmp(pg_root, "UIRoot0") && !strcmp(pg_ctrl, "2") &&
           !strcmp(pg_token, "1") && !strcmp(pg_status_text, "waiting_for_live_root"));
    strcpy(pg_ready, "9"); now += 200; host_postgame_frame(0);
    assert(wake_calls == before && !postgame.woke);
    strcpy(pg_ready, pg_token); now += 200; host_postgame_frame(0);
    assert(wake_calls == before + 1 && opened == NULL && in_party && catcher == 2);
    assert(!strcmp(pg_wake, pg_token) && !postgame.saw_match);
    strcpy(pg_ack, "9"); now += 200; host_postgame_frame(0); assert(postgame.waiting);
    strcpy(pg_ack, pg_token); now += 200; host_postgame_frame(0);
    assert(!postgame.waiting && !strcmp(pg_token,"0") && !strcmp(pg_status_text,"menu_attached"));
    now += 200; host_postgame_frame(0); assert(wake_calls == before + 1);

    /* A normal native return that already woke the game party is idempotent. */
    natural_end(); in_party = 1; strcpy(pg_ready, pg_token);
    now += 200; host_postgame_frame(0);
    assert(postgame.woke && wake_calls == before + 1);
    strcpy(pg_ack, pg_token); now += 200; host_postgame_frame(0);
    assert(!strcmp(pg_status_text,"menu_attached") && !postgame.waiting);
    /* Explicit leave, online switch and a replacement match cancel old UI. */
    natural_end(); request = "0"; host_postgame_frame(0);
    assert(!postgame.waiting && !strcmp(pg_token,"0"));
    natural_end(); session_modes |= 4; host_postgame_frame(0);
    assert(!postgame.waiting && !strcmp(pg_status_text,"cancelled"));
    natural_end(); on = 1; host_postgame_frame(0);
    assert(!postgame.waiting && !strcmp(pg_status_text,"new_match"));
    /* Fresh root never arrived; no unsolicited native LUI call on timeout. */
    /* F98: the wait is five minutes, so a host that spends a minute or four on the after-match screens keeps it. */
    natural_end(); now += 60000; host_postgame_frame(0);
    assert(postgame.waiting);
    now += 239000; host_postgame_frame(0);
    assert(postgame.waiting);
    now += 1000; host_postgame_frame(0);
    assert(!postgame.waiting && !strcmp(pg_status_text,"deadline_no_live_root"));
    natural_end(); *(U32 *)(native_lobby + 0x9510) = 0; host_postgame_frame(0);
    assert(!postgame.waiting && wake_calls == before + 1);
}
static void verify_lobby(void){
 /* The earlier scenarios went through every index path. */
 assert(lobby_hb&&lobby_ok&&lobby_punch&&lobby_ping&&lobby_refused&&lobby_lost);
 int list=on,kept=members;on=0;
 lobby_report(0);lobby_writes=0;lobby_index[0]=lobby_party[0]=0;memset(party_stats,0,sizeof(party_stats));
 int saves=lobby_saves;now+=100000;
 /* Not listed: silent. */
 lobby_report(0);assert(!lobby_index[0]&&!lobby_party[0]&&lobby_saves==saves);
 /* A new listing reports at once and is counted. */
 U32 hosts=lobby_hosts;members=1;lobby_max=0;
 lobby_report(1);assert(lobby_hosts==hosts+1&&strstr(lobby_party,"members=1 max=1")&&lobby_saves==saves+1);
 /* At most one report per 5 s. */
 lobby_party[0]=0;now+=4999;lobby_report(1);assert(!lobby_party[0]);++now;
 /* Visitors are saved on the next report. */
 ++lobby_punch;party_stats[0]=2;party_stats[3]=4;party_stats[4]=2;party_stats[5]=1;party_stats[6]=1;party_stats[7]=99;party_stats[8]=1;members=2;
 lobby_report(1);
 assert(!strcmp(lobby_party,"accepted=2 dropped=0 done=0 deaf=4 joins=2 joins_ok=1 senders=1 last=99 live=1 ghost=0 members=2 max=2"));
 assert(strstr(lobby_index,"punch=")&&lobby_saves==saves+2);
 /* A quiet lobby saves once a minute, not on every report. */
 now+=5000;lobby_report(1);assert(lobby_saves==saves+2);now+=55000;lobby_report(1);assert(lobby_saves==saves+3);
 /* In a match it still reports but never writes to the card. */
 on=1;party_stats[0]=3;now+=61000;lobby_party[0]=0;lobby_report(1);assert(lobby_party[0]&&lobby_saves==saves+3);on=0;
 /* Leaving saves a last report; the next host keeps the counts. */
 lobby_report(0);assert(strstr(lobby_party,"accepted=3 ")&&strstr(lobby_party,"members=0 max=2")&&lobby_saves==saves+4);
 lobby_report(1);assert(lobby_hosts==hosts+2&&strstr(lobby_party,"accepted=3 "));
 /* Card writes are capped per boot. */
 lobby_writes=60;party_stats[0]=9;now+=5000;int capped=lobby_saves;lobby_report(1);assert(lobby_saves==capped&&strstr(lobby_party,"accepted=9 "));
 /* Worst case fits the 192 characters the log keeps per value. */
 for(int i=0;i<8;++i)party_stats[i]=0xffffffffu;party_stats[6]=8;party_stats[8]=party_stats[9]=18;lobby_max=18;members=18;now+=5000;lobby_report(1);
 lobby_report(0);lobby_writes=0;on=list;members=kept;
}
int main(void){
 wire_fixture=fopen("host_index_packets.bin","wb");assert(wire_fixture);
 session_modes=2;host_index_frame();assert(!sends&&!host_index_polling());
 for(int i=0;i<60;++i){++now;host_index_frame();}
 assert(idle_status_writes==1&&!lan_queries);
 request="1";host_index_frame();assert(!sends);in_party=1;host_index_frame();
 assert(host_index_polling()&&strstr(sent,"T6IX1 hb - 1\n")&&strstr(sent,"\\state\\lobby")&&strstr(sent,"\\mapname\\mp_skate")&&strstr(sent,"\\players\\1\\max\\18"));
 assert(strstr(sent,"\\laddr\\10.0.0.169:4976")&&strstr(sent,"\\netfieldchk\\71093125"));
 int sampled=lan_queries;for(int i=0;i<60;++i)host_index_frame();
 assert(sampled==1&&lan_queries==sampled);
 unlocked=1;make_info(0);assert(strstr(current_info,"\\modded\\1"));
 pin="0123";make_info(0);assert(strstr(current_info,"\\pin\\0123\\modded\\1"));pin="";
 session_modes=18;make_info(0);assert(!strstr(current_info,"\\modded\\1"));
 modified=1;make_info(1);assert(strstr(current_info,"\\modded\\1"));
 modified=unlocked=0;session_modes=2;make_info(0);assert(!strstr(current_info,"\\modded\\1"));
 int before=sends;const char*c="T6IX1 cookie 0123456789abcdef";
 host_index_receive(IX_IP+1,IX_PORT,(const U8*)c,(U32)strlen(c));host_index_frame();assert(sends==before&&!*cookie);
 receive(c);receive("T6IX1 ok ABC234 10");assert(acknowledged&&!strcmp(server_id,"ABC234"));
 ui_mode="gun";now+=999;host_index_frame();before=sends;++now;host_index_frame();assert(sends==before+1&&strstr(sent,"\\gametype\\gun"));
 *(U32*)(native_lobby+0x9518)=1;*(U32*)(native_lobby+0x9510)=1;
 in_party=0;now+=15000;host_index_frame();receive("T6IX1 ok ABC234 10");assert(!strcmp(server_id,"ABC234")&&!byes);
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(!party_arg&&!strcmp(opened,"UnboundUNCHostGameLobby"));
 active=1;stage=3;pc_party_enabled=1;*(U32*)(native_lobby+0x9510)=0;
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(!party_arg&&!strcmp(opened,"UnboundUNCClientLobby"));
 /* F116: before the menu script has run in this front end: the same wake and key catcher, and no open_menu event */
 {int w=wake_calls,k=catcher,p=in_party;const char*was=opened;
  assert(!strcmp(return_note,"client_opened"));
  script_ready=0;null_flag=1;
  unc_return_setup(0,1,"MainLobby",9,0,0,1);
  assert(!party_arg&&opened==NULL&&wake_calls==w+1&&catcher==k+1&&!strcmp(return_note,"client_held_script_not_loaded"));
  active=0;stage=0;pc_party_enabled=0;*(U32*)(native_lobby+0x9510)=1;
  unc_return_setup(0,1,"MainLobby",9,0,0,1);
  assert(!party_arg&&opened==NULL&&wake_calls==w+2&&catcher==k+2&&!strcmp(return_note,"host_held_script_not_loaded"));
  script_ready=1;null_flag=0;
  unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(!strcmp(opened,"UnboundUNCHostGameLobby")&&wake_calls==w+2&&catcher==k+2&&!strcmp(return_note,"host_opened"));
  wake_calls=w;catcher=k;in_party=p;opened=was;
  active=1;stage=3;pc_party_enabled=1;*(U32*)(native_lobby+0x9510)=0;}
 active=0;stage=0;pc_party_enabled=0;request="0";
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(party_arg&&!strcmp(opened,"MainLobby"));
 /* F147: the game asks for a lobby of its own. No UNC session and no return owed (above): nothing was written. */
 assert(!*return_ask&&!strcmp(return_pending,"0"));
 /* A UNC session joined from UNC Online is still up and its party is gone (a party client that lost its host; the game asks for
    its online home): the game's own call, unchanged; the return marked owed; the request noted. */
 active=1;stage=3;pc_party_enabled=1;*(U32*)(native_lobby+0x9518)=0;strcpy(join_origin,"1");
 unc_return_setup(0,1,"MainLobby",9,0,0,1);
 assert(party_arg&&!strcmp(opened,"MainLobby")&&!strcmp(return_pending,"1")&&!strcmp(return_ask,"MainLobby a=1 s=3 m=0 l=1 o=1 r=0"));
 /* asked again with the return already owed: noted, nothing else */
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(!strcmp(opened,"MainLobby")&&!strcmp(return_pending,"1")&&!strcmp(return_ask,"MainLobby a=1 s=3 m=0 l=1 o=1 r=1"));
 /* the session over (ended() ran), the return owed: still noted */
 active=0;stage=0;pc_party_enabled=0;strcpy(join_origin,"0");
 unc_return_setup(0,0,"PrivateLocalGameLobby",1,0,0,1);assert(!party_arg&&!strcmp(opened,"PrivateLocalGameLobby")&&!strcmp(return_pending,"1")&&!strcmp(return_ask,"PrivateLocalGameLobby a=0 s=0 m=0 l=1 o=0 r=1"));
 /* a session joined by the connect command, not from UNC Online: noted, no return owed */
 strcpy(return_pending,"0");active=1;stage=2;
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(!strcmp(opened,"MainLobby")&&!strcmp(return_pending,"0")&&!strcmp(return_ask,"MainLobby a=1 s=2 m=0 l=1 o=0 r=0"));
 /* joined from UNC Online, and the game asks for another lobby than its online home: noted, no return owed by this */
 strcpy(join_origin,"1");
 unc_return_setup(0,0,"PrivateLocalGameLobby",1,0,0,1);assert(!strcmp(opened,"PrivateLocalGameLobby")&&!strcmp(return_pending,"0")&&!strcmp(return_ask,"PrivateLocalGameLobby a=1 s=2 m=0 l=1 o=1 r=0"));
 /* no name, and a name longer than the note holds */
 {int was_in=in_party;unc_return_setup(0,0,0,1,0,0,0);assert(opened==NULL&&!strcmp(return_ask,"- a=1 s=2 m=0 l=1 o=1 r=0"));--wake_calls;in_party=was_in;}
 unc_return_setup(0,0,"A234567890123456789012345678901234567890123456789",1,0,0,1);assert(!strcmp(return_ask,"A234567890123456789012345678901234567890 a=1 s=2 m=0 l=1 o=1 r=0"));
 /* no session, nothing owed: nothing is written (the game's own menus are the game's) */
 active=0;stage=0;strcpy(join_origin,"0");return_ask[0]=0;
 unc_return_setup(0,1,"MainLobby",9,0,0,1);assert(party_arg&&!strcmp(opened,"MainLobby")&&!*return_ask&&!strcmp(return_pending,"0"));
 *(U32*)(native_lobby+0x9518)=1;
 request="1";*(U32*)(native_lobby+0x9518)=0;in_party=1;
 session_modes=18;capacity=4;ui_map="zm_transit";ui_mode="zstandard";now+=1000;host_index_frame();
 assert(strstr(sent,"\\mode\\zm")&&strstr(sent,"\\zmloc\\town\\zmgroup\\zsurvival")&&strstr(sent,"\\max\\4"));
 location="farm";now+=1000;host_index_frame();assert(strstr(sent,"\\zmloc\\farm"));
 /* F84: a Zombies matchmaking lobby is "Matchmaking Lobby - ZOMBIES", as PC names it, with mm=zm. */
 mm_id_test="zm";mm_name_test="Zombies";now+=1000;host_index_frame();
 assert(strstr(sent,"\\hostname\\Matchmaking Lobby - ZOMBIES\\")&&strstr(sent,"\\mm\\zm")&&!strstr(sent,"\\mmrev\\")&&strstr(sent,"\\zmloc\\farm\\zmgroup\\zsurvival"));
 mm_id_test=mm_name_test="";
 on=1;map="zm_transit";mode="zstandard";now+=1000;host_index_frame();assert(strstr(sent,"\\state\\lobby\\phase\\start"));
 clients[0]=5;((HostAdr*)(host_clients+0x28))->type=2;clients[0x4e100/4]=5;clients[2*0x4e100/4]=3;host_index_frame();now+=5000;host_index_frame();
 assert(strstr(sent,"\\state\\match")&&strstr(sent,"\\players\\2\\max\\4")&&!strcmp(server_id,"ABC234")&&!byes);
 session_modes=2;map=ui_map="mp_mirage";mode=ui_mode="tdm";capacity=18;now+=1000;host_index_frame();
 assert(!byes&&!strcmp(server_id,"ABC234"));now+=5000;host_index_frame();assert(strstr(sent,"\\mapname\\mp_mirage")&&!strstr(sent,"\\zmloc\\"));
 on=0;members=3;now+=1000;host_index_frame();assert(strstr(sent,"\\state\\lobby")&&strstr(sent,"\\players\\3\\max\\18")&&!byes);
 /* F84: a matchmaking lobby lists as PC's: "Matchmaking Lobby - <playlist name>", with mm and mmrev; cut to the indexer's 48. */
 mm_id_test="tdm";mm_rev_test="f7ca7aef944f6a18";mm_name_test="Team Deathmatch";now+=1000;host_index_frame();
 assert(strstr(sent,"\\hostname\\Matchmaking Lobby - Team Deathmatch\\")&&strstr(sent,"\\mm\\tdm\\mmrev\\f7ca7aef944f6a18")&&!strstr(sent,"'s lobby"));
 mm_name_test="A playlist name far longer than the indexer keeps";now+=1000;host_index_frame();
 {const char*h=strstr(sent,"\\hostname\\")+10,*e=strchr(h,'\\');assert(e-h==48&&!strncmp(h,"Matchmaking Lobby - A playlist name far longer t",48));}
 mm_id_test=mm_rev_test=mm_name_test="";now+=1000;host_index_frame();assert(!strstr(sent,"Matchmaking Lobby")&&!strstr(sent,"\\mm\\"));
 /* F83: the lobby countdown reports "start", as PC does; without one, "wait". */
 assert(strstr(sent,"\\phase\\wait"));*(U32*)(native_lobby+0x9594)=123456;now+=1000;host_index_frame();assert(strstr(sent,"\\state\\lobby\\phase\\start"));
 *(U32*)(native_lobby+0x9594)=0;now+=1000;host_index_frame();assert(strstr(sent,"\\state\\lobby\\phase\\wait"));
 name="A custom lobby";pin="0000";now+=1000;host_index_frame();assert(strstr(sent,"A custom lobby")&&strstr(sent,"\\pin\\0000"));
 receive("T6IX1 stop 0123456789abcdef");before=sends;now+=20000;host_index_frame();receive(c);assert(stopped&&sends==before);
 request="0";host_index_frame();assert(byes==2&&!host_index_polling()&&!*cookie&&!*server_id);
 assert(idle_status_writes==2);
 const char *old_cookie="T6IX1 cookie aaaaaaaaaaaaaaaa";
 host_index_receive(IX_IP,IX_PORT,(const U8*)old_cookie,(U32)strlen(old_cookie));
 host_index_frame();assert(head==tail&&idle_status_writes==2);
 request="1";name="";pin="0123";host_index_frame();assert(strstr(sent,"Tony's lobby")&&strstr(sent,"\\plat\\" UNC_DIRECTORY_ID "\\pin\\0123"));
 before=sends;now+=1999;host_index_frame();assert(sends==before);++now;host_index_frame();assert(sends==before+1);
 receive(c);receive("T6IX1 ok NEW234 2");assert(interval_ms==2000);
 pin="12x4";now+=1000;host_index_frame();assert(!strstr(sent,"\\pin\\"));
 receive("T6IX1 err full capacity");assert(!acknowledged&&retry_ms==30000&&!*server_id);before=sends;now+=2000;host_index_frame();assert(sends==before);
 receive("T6IX1 ok NEW234 10");now+=33000;host_index_frame();assert(!acknowledged&&!*cookie&&!*server_id&&strstr(sent,"T6IX1 hb - "));receive(c);
 receive("T6IX1 ok NEW234 10");leader=0;host_index_frame();assert(!was_enabled&&byes==4);leader=1;
 request="0";host_index_frame();request="1";host_index_frame();receive(c);receive("T6IX1 ok NEW234 10");
 local_ip=0;now+=10000;host_index_frame();assert(!strstr(sent,"\\laddr\\"));
 receive(c);pokes=0;clear_punches();receive("T6IX1 punch 10.0.0.161 4980 0123456789abcdef");assert(pokes==1);
 receive("T6IX1 punch 10.0.0.161 4980 0123456789abcdef");assert(pokes==1); /* deduplicated */
 for(int i=0;i<9;++i){now+=199;tick_punches();assert(pokes==i+1);++now;tick_punches();assert(pokes==i+2);}
 for(int i=0;i<10;++i){now+=1000;tick_punches();}assert(pokes==20);now+=10000;tick_punches();assert(pokes==20);
 pokes=0;receive("T6IX1 punch 0 25000 0123456789abcdef");for(int i=0;i<4;++i){now+=200;tick_punches();}assert(pokes==5&&last_ip==IX_IP&&last_port==25000);
 now+=10000;tick_punches();assert(pokes==5);
 receive(c);receive("T6IX1 ok NEW234 10");
 /* A transient probe endpoint must have a valid signed punch permit. */
 const char*ping="T6IX1 ping nonce_test";before=sends;
 host_index_receive(IX_IP,25001,(const U8*)ping,(U32)strlen(ping));host_index_frame();assert(sends==before||strcmp(sent,"T6IX1 pong nonce_test"));
 receive("T6IX1 punch 0 25001 0123456789abcdef");
 host_index_receive(IX_IP,25001,(const U8*)ping,(U32)strlen(ping));host_index_frame();assert(!strcmp(sent,"T6IX1 pong nonce_test"));
 before=sends;host_index_receive(IX_IP,25001,(const U8*)ping,(U32)strlen(ping));host_index_frame();assert(sends==before||strcmp(sent,"T6IX1 pong nonce_test"));
 now+=16000;before=sends;host_index_receive(IX_IP,25001,(const U8*)ping,(U32)strlen(ping));host_index_frame();assert(strcmp(sent,"T6IX1 pong nonce_test"));
 receive("T6IX1 punch 10.0.0.161 4980 0123456789abcdef");receive("T6IX1 stop 0123456789abcdef");before=pokes;now+=5000;tick_punches();assert(pokes==before);
 fclose(wire_fixture);wire_fixture=0;
 request="0";host_index_frame();request="1";leader=in_party=1;socket_available=0;
 now=0xffffff80u;int initial_calls=socket_calls;host_index_frame();
 for(int i=0;i<249;++i){++now;host_index_frame();}
 assert(socket_calls==initial_calls+1);++now;host_index_frame();assert(socket_calls==initial_calls+2);
 socket_available=1;request="0";host_index_frame();request="1";host_index_frame();
 assert(socket_calls==initial_calls+3&&was_enabled);
 verify_postgame();
 verify_lobby();
 puts("PASS: natural hosted match end and live-root acknowledgement, sleeping/awake party, ownership, cancel, replacement, timeout and no duplicate native wake");
 puts("PASS: dynamic LAN address, bounded timed direct/relay pokes, deduplication/stop cleanup, checksum, MP/ZM lobby/match lifecycle, stable IDs, fast metadata/PIN updates, active player counts, expiry/refusal handling and native isolation");
}

volatile U32 session_modes;
