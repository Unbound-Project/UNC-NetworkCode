#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "endpoint.h"
static int join_policy=-1;
void unc_policy_leave(void){}
void unc_award_join(int blocked){join_policy=blocked;}
/* The two netfield checksums the game plays (schema.c, not linked here). */
const U32 pc_schema_crc=1437611153u,pc_schema_cold_crc=71093125u;
typedef struct {U32 header[4],type;char k[64],v[1100];} KV;
static KV vars[512];static int used,sends,connects,stock,telemetry_writes;static U32 clock_ms=100;
static char sent[160],address[40];volatile U32 active,stage,session_modes,tx,rx;static int party_joined;
void*Dvar_FindVar(const char*k){for(int i=0;i<used;++i)if(!strcmp(k,vars[i].k))return vars+i;return 0;}
const char*Dvar_GetString(const void*p){const KV*d=p;assert(d->type==8||d->type==7);return d->v;}
int Dvar_GetInt(const void*p){int n=0;sscanf(((const KV*)p)->v,"%d",&n);return n;}
int Dvar_GetBool(const void*p){return Dvar_GetInt(p)!=0;}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strncmp(k,"ub_unc_net_",11))++telemetry_writes;KV*p=Dvar_FindVar(k);if(!p){assert(used<512);p=vars+used++;p->type=8;snprintf(p->k,sizeof(p->k),"%s",k);}snprintf(p->v,sizeof(p->v),"%s",v);}
U32 native_utc(void){return 1793100500;}
U32 Sys_Milliseconds(void){return clock_ms;}
int pc_socket_open(void){return 1;}static int poll_calls;void pc_index_poll(void){++poll_calls;}
int pc_socket_room(void){return 0;}   /* F143 */
int pc_index_send(U32 ip,unsigned short port,const char*b,int n){assert(ip&&port&&n<160);memcpy(sent,b,n);sent[n]=0;++sends;return 1;}
int dc_index_resolve(const char*s){assert(!strcmp(s,"129.80.133.88:20800"));return 1;}
static int refuse_connect,ui_state,cancel_count;
static int accepted,accept_on_ask;int dc_join_ui_state(void){if(accept_on_ask){accepted=1;return 0;}return ui_state;}   /* F131: as in direct.c, asking is what notices a lobby's party took us */void dc_join_ui_cancel(void){++cancel_count;ui_state=0;}
int dc_connect_address(const char*s){if(refuse_connect){Dvar_SetFromStringByName("ub_dc_status","Session is locked during a transition; wait and retry");return 0;}snprintf(address,sizeof(address),"%s",s);++connects;ui_state=1;return 1;}
static U32 test_hint;
int dc_connect_lobby(const char*s,U32 hint){test_hint=hint;return dc_connect_address(s);}
static int test_profile;
int unc_profile_slot(void){return test_profile;}
void unc_profile_follow_policy(void){}
static int last_failure;int dc_join_accepted(void){return accepted;}int dc_last_failure(void){return last_failure;}
static char zm_hint_seen[25];void dc_zm_location_hint(const char*s){snprintf(zm_hint_seen,sizeof zm_hint_seen,"%s",s);}
void pc_log_write(void){}
void previous_usb_frame(void){++stock;} /* USB only: no browser state reader/writer. */
static int map_queries, missing_map_installed;
int mm_map_available(const char*s){++map_queries;return strcmp(s,"mp_missing")!=0 || missing_map_installed;}
#include "unc.c"
U8*native_heat_image;static U8 mock_image[328];static int generated,stock_generated,flushed,mainthread=1,stock_ready=1,missing_image;
int Sys_IsMainThread(void){return mainthread;}
int native_population_complete(void){return 17;}
int native_population_ready(void){return stock_ready;}
int native_bandwidth_test(void){return 23;}
void native_population_generate(void){++stock_generated;}
U8*native_image_register(const char*n,unsigned char t,int c){assert(!strcmp(n,"playlistpop")&&t==0&&c==3);return missing_image?0:mock_image;}
void GX2CalcSurfaceSizeAndAlignment(void*p){assert(p==globe_image);globe_set(p,0x20,4194304);globe_set(p,0x3c,1024);}
void DCFlushRange(void*p,U32 n){assert(p==globe_pixels&&n==4194304);++flushed;}
void GX2InitTextureRegs(void*p){assert(p==globe_image);}
void GX2Invalidate(U32 flags,void*p,U32 n){(void)flags;(void)p;(void)n;assert(0&&"No GX2 commands from LUI layout");}
void native_population_internal(void*p,const U8*z){assert(p==globe_image&&z==globe_zip&&z[0]==0x78);++generated;}
/* take() splits its buffer in place: every reply gets its own copy. */
static void take(char*);static void index_reply(const char*s){char b[128];snprintf(b,sizeof(b),"%s",s);take(b);}
static int follow_ready=1;
static void packet(const char*s){assert(unc_receive(0x0a0000a1,20800,(const U8*)s,(U32)strlen(s)));unc_frame();}
int main(void){
 {
  /* No frame throttling while work is pending. Unsigned wrap is intentional. */
  U32 tick=0xfffffff0u;
  assert(need_index_poll(0,tick));
  for(U32 d=1;d<1000;++d)assert(!need_index_poll(0,tick+d));
  tick+=1000;assert(need_index_poll(0,tick));
  assert(need_index_poll(1,tick));
  active=1;assert(!need_index_poll(1,tick));active=0;
#define TEST_PENDING(v) do{(v)=1;assert(need_index_poll(0,tick));(v)=0;}while(0)
  TEST_PENDING(operation);TEST_PENDING(resolving);TEST_PENDING(connecting);
  TEST_PENDING(ping_running);TEST_PENDING(following);TEST_PENDING(follow_waiting);
  TEST_PENDING(follow_joining);TEST_PENDING(mm_join_wait);TEST_PENDING(mm_catalog.waiting);
  TEST_PENDING(mm_searching);TEST_PENDING(mm_checking);
  heat_sent=online_sent=tick;
  TEST_PENDING(heat_waiting);TEST_PENDING(online_waiting);
  heat_waiting=online_waiting=1;assert(need_index_poll(0,tick+5999u));
  assert(!need_index_poll(0,tick+6000u));
  heat_waiting=online_waiting=0;heat_sent=online_sent=0;
#undef TEST_PENDING
  puts("PASS: browser idle drain, active ownership, follow, joins, relay and timed background requests");
 }

 Dvar_SetFromStringByName("ub_unc","129.80.133.88:20800");setnum("ub_pb_active",1);setnum("ub_pb_request",1);
 ((KV*)Dvar_FindVar("ub_pb_active"))->type=1;((KV*)Dvar_FindVar("ub_pb_request"))->type=6;
 setnum("ub_pb_selected",0);((KV*)Dvar_FindVar("ub_pb_selected"))->type=6;
 setnum("ub_pb_join_request",0);((KV*)Dvar_FindVar("ub_pb_join_request"))->type=6;
 setnum("ub_pb_join_epoch",0);((KV*)Dvar_FindVar("ub_pb_join_epoch"))->type=6;
 unc_frame();assert(!resolving&&operation==1&&value("ub_pb_active")==1&&ix_ip==0x81508558&&ix_port==20800&&net_sent==1);
 Endpoint e={{0},20800};U8 ip[]={10,0,0,161};resolving=1;unc_resolved(&e,ip,0);assert(!strcmp(sent,"T6IX1 list - 2091 * mp - " UNC_DIRECTORY_ID));
 assert(unc_receive(0x0a0000a2,20800,(const U8*)"T6IX1 cookie 0123456789abcdef",29));unc_frame();assert(!*cookie);
 packet("T6IX1 cookie 0123456789abcdef");assert(!strcmp(sent,"T6IX1 list 0123456789abcdef 2091 * mp - " UNC_DIRECTORY_ID));
 const char*pg2="T6IX1 servers 2 2 2\nABC234 - \\hostname\\Second\\mapname\\mp_skate\\gametype\\tdm\\players\\2\\max\\18\\state\\lobby\\protocol\\2091\\mode\\mp";
 packet(pg2);assert(count==0&&mask==2&&operation==1);packet(pg2);assert(count==0);int retry_sends=sends;clock_ms+=1501;unc_frame();assert(sends==retry_sends+1&&mask==2);
 packet("T6IX1 servers 1 2 2\nDEF567 - \\hostname\\First\\mapname\\mp_la\\gametype\\gun\\players\\3\\max\\8\\state\\match\\protocol\\2091\\mode\\mp");
 copy(rows[0].phase,"play",sizeof(rows[0].phase));copy(rows[0].plat,"switch",sizeof(rows[0].plat));copy(rows[0].mod,"example",sizeof(rows[0].mod));publish();assert(!strcmp(get("ub_pb_phase0"),"play")&&!strcmp(get("ub_pb_state0"),"match")&&!strcmp(get("ub_pb_plat0"),"switch")&&!strcmp(get("ub_pb_mod0"),"example"));
 assert(count==2&&!operation&&!strcmp(rows[0].id,"DEF567"));assert(strstr(get("ub_pb_record0"),"0|0|3|8|2091|0|8|3|2|-1"));assert(!strcmp(get("ub_pb_map0"),"mp_la"));
 operation=1;mask=pages=total=0;
 packet("T6IX1 servers 1 1 1\nABC234 - \\hostname\\Jos\xc3\xa9\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby");
 assert(count==1&&strstr(rows[0].name,"Jos"));
 operation=1;mask=pages=total=0;packet(pg2);
 packet("T6IX1 servers 1 2 2\nDEF567 - \\hostname\\First\\mapname\\mp_la\\gametype\\gun\\players\\3\\max\\8\\state\\match\\protocol\\2091\\mode\\mp");
 setnum("ub_pb_selected",1);setnum("ub_pb_join_epoch",epoch);setnum("ub_pb_join_request",1);unc_frame();assert(operation==2&&strstr(sent,"ABC234 direct"));operation=0;
 setnum("ub_pb_selected",0);setnum("ub_pb_join_epoch",epoch-1);setnum("ub_pb_join_request",2);unc_frame();assert(!operation&&strstr(status_text,"expired"));
 active=1;setnum("ub_pb_join_epoch",epoch);setnum("ub_pb_join_request",99);unc_frame();assert(!operation&&strstr(status_text,"another connection"));active=0;
 setnum("ub_pb_join_epoch",epoch);setnum("ub_pb_join_request",3);unc_frame();assert(operation==2&&!strcmp(sent,"T6IX1 join 0123456789abcdef DEF567 direct -"));
 packet("T6IX1 joinok ABC234 10.0.0.161 4980 match direct");assert(!connects);
 packet("T6IX1 joinok DEF567 10.0.0.161 4980 match direct");assert(connects==1&&!strcmp(address,"10.0.0.161:4980")&&value("ub_pb_join_ack")==3);
 assert(!unc_join_relayed()&&join_policy>=0);
 setnum("ub_pb_active",0);assert(unc_retry());packet("T6IX1 joinok DEF567 0 20905 match relay");assert(connects==2&&!strcmp(address,"10.0.0.161:20905"));assert(!unc_retry());
 assert(unc_join_relayed());unc_clear_route();assert(!unc_join_relayed());
 connecting=0;operation=2;packet("T6IX1 err banned This is a full error message with many words and spaces");assert(!operation&&!strcmp(status_text,"This is a full error message with many words and spaces"));
 operation=1;mask=0;started=clock_ms;tries=1;last_send=clock_ms;setnum("ub_pb_active",1);opened=1;clock_ms+=1501;unc_frame();assert(tries==2);clock_ms+=6000;unc_frame();assert(!operation&&strstr(status_text,"timeout"));
 /* F143: a list that times out with one of its two pages shows that page's lobby and says so; one of which no page came keeps the
    old list (the line above); a matchmaking search acts on a whole list only. The support log line counts each. */
 {U32 e=epoch,c=count,m=mask,pg=pages,t=total,f0=list_full,p0=list_part,n0=list_none;Row r0=rows[0];char st[192],want[96];strcpy(st,status_text);
  assert(n0>=1&&strstr(get("ub_unc_list")," last=0/")&&strstr(get("ub_unc_list")," buf=0"));
  operation=1;mask=pages=total=0;started=clock_ms;tries=4;last_send=clock_ms;packet("T6IX1 servers 2 2 2\nABC234 - \\hostname\\Second\\mapname\\mp_skate\\gametype\\tdm\\players\\2\\max\\18\\state\\lobby\\protocol\\2091\\mode\\mp");
  assert(operation==1&&epoch==e&&mask==2);clock_ms+=7001;unc_frame();
  assert(!operation&&epoch==e+1&&count==1&&!strcmp(rows[0].id,"ABC234")&&strstr(status_text,"part of the server list")&&value("ub_pb_scan_errors")==1);
  snprintf(want,sizeof(want),"full=%u part=%u none=%u last=1/2 buf=0",f0,p0+1,n0);assert(!strcmp(get("ub_unc_list"),want));
  operation=1;mask=pages=total=0;started=clock_ms;tries=4;last_send=clock_ms;mm_searching=1;mm_list_complete=0;mm_search_started=clock_ms;packet("T6IX1 servers 2 2 2\nABC234 - \\hostname\\Second\\mapname\\mp_skate\\gametype\\tdm\\players\\2\\max\\18\\state\\lobby\\protocol\\2091\\mode\\mp");
  clock_ms+=7001;unc_frame();assert(!operation&&epoch==e+1&&mm_searching&&!mm_list_complete&&strstr(status_text,"keeping previous"));
  snprintf(want,sizeof(want),"full=%u part=%u none=%u last=1/2 buf=0",f0,p0+2,n0);assert(!strcmp(get("ub_unc_list"),want));
  mm_searching=0;ping_reset();count=c;rows[0]=r0;mask=m;pages=pg;total=t;strcpy(status_text,st);}
 for(int i=0;i<50;++i)unc_receive(0x0a0000a1,20800,(const U8*)"T6IX1 servers 0 99 999",21);unc_frame();assert(head==tail);
 operation=2;relay=0;setnum("ub_pb_active",0);int prior=connects;packet("T6IX1 joinok DEF567 10.0.0.161 4980 match direct");assert(!operation&&connects==prior);
 refuse_connect=1;setnum("ub_pb_active",1);operation=2;opened=1;copy(selected,"DEF567",sizeof(selected));packet("T6IX1 joinok DEF567 10.0.0.161 4980 match direct");assert(!operation&&strstr(status_text,"Session is locked"));
 refuse_connect=0;operation=0;connecting=0;setnum("ub_pb_selected",0);setnum("ub_pb_join_epoch",epoch);
 /* The list was refreshed after the join was chosen: the row at join_row is another server, so its playlist is not pinned. */
 {int prior=connects,was_pb=value("ub_pb_active");U32 row=join_row,was_count=count;Row saved=rows[0];if(!count)count=1;join_row=0;
  copy(rows[0].id,"ZZZ999",sizeof(rows[0].id));copy(rows[0].mm,"zz",sizeof(rows[0].mm));
  setnum("ub_pb_active",1);operation=2;opened=1;connecting=0;copy(selected,"DEF567",sizeof(selected));
  packet("T6IX1 joinok DEF567 10.0.0.161 4980 match direct");assert(connects==prior+1&&!mm_join_wait&&!*mm_join_id);
  rows[0]=saved;count=was_count;join_row=row;operation=0;connecting=0;setnum("ub_pb_active",was_pb);}
 Dvar_SetFromStringByName("ub_pb_join_pin","0123");setnum("ub_pb_join_request",101);unc_frame();assert(strstr(sent,"direct - 0123")&&!strcmp(get("ub_pb_join_pin"),""));
 packet("T6IX1 err badpin wrong PIN (4 tries left)");assert(!operation&&!connecting&&value("ub_pb_pin_ask")==1&&value("ub_pb_pin_epoch")==epoch&&!strcmp(status_text,"wrong PIN (4 tries left)"));
 int before=sends;clock_ms+=1100;unc_frame();assert(sends==before);
 Dvar_SetFromStringByName("ub_pb_join_pin","1234");setnum("ub_pb_join_request",102);unc_frame();
 packet("T6IX1 err pinlock too many wrong PINs; try again in 9 min");assert(!operation&&value("ub_pb_pin_ask")==1);
 Dvar_SetFromStringByName("ub_pb_join_pin","1234");setnum("ub_pb_join_request",103);unc_frame();
 packet("T6IX1 joinok DEF567 10.0.0.161 4980 match direct");assert(connecting);assert(unc_retry());assert(strstr(sent,"relay - 1234"));
 operation=0;connecting=0;Dvar_SetFromStringByName("ub_pb_join_pin","12x4");setnum("ub_pb_join_request",104);unc_frame();assert(!strstr(sent,"12x4"));
 ++epoch;packet("T6IX1 err locked enter PIN");assert(value("ub_pb_pin_ask")==1); /* stale row cannot prompt */
 operation=1;mask=pages=total=0;started=last_send=clock_ms;
 for(int i=32;i>0;--i){char b[300];snprintf(b,sizeof(b),"T6IX1 servers %d 32 1\n%s",i,i==1?"DEF567 - \\hostname\\Private\\state\\match\\protocol\\2091\\mode\\mp\\lock\\1\\players\\1\\max\\18":"");packet(b);}
 assert(mask==0xffffffffu&&!operation&&count==1&&rows[0].lock==1&&!strcmp(get("ub_pb_lock0"),"1"));

 /* Quick lists rank all results, reject locked/full/lobby rows, retain ID-only history. */
 count=6;
 for(int i=0;i<6;++i){rows[i]=(Row){0};snprintf(rows[i].id,7,"ABC23%d",i+2);copy(rows[i].name,"Host",64);copy(rows[i].state,"match",7);rows[i].max=18;rows[i].players=(U32)i;}
 rows[5].lock=1;rows[4].players=18;copy(rows[3].state,"lobby",7);
 remember(&rows[2]);quick_publish();assert(strstr(get("ub_unc_top0"),"ABC235|3|"));
 assert(strstr(get("ub_unc_recent0"),"ABC234|2|"));
 count=0;quick_publish();assert(strstr(get("ub_unc_recent0"),"ABC234|-|"));
 session_modes=16;quick_publish();assert(!*get("ub_unc_recent0"));session_modes=0;
 heat_reset();operation=0;heat_tick();assert(strstr(sent,"T6IX1 heatmap "));
 char heatbody[1297];memset(heatbody,'0',1296);heatbody[1296]=0;heatbody[0]='f';heatbody[1]='f';
 char*hw[]={"T6IX1","heatmap","1793100000","900","1","100"};
 heat_take(hw,6,heatbody);assert(heat_valid&&heat_cells[0]==255&&heat_lifetime==400000);
 int sent_before=sends;heat_tick();assert(sends==sent_before);
 heat_waiting=1;heatbody[1295]='x';heat_take(hw,6,heatbody);assert(heat_waiting&&heat_cells[0]==255);
 heatbody[1295]='0';hw[2]="4294967296";heat_take(hw,6,heatbody);assert(heat_waiting&&heat_generation==1793100000);
 heat_reset();assert(!heat_valid&&heat_cells[0]==0);
 assert(unc_globe_complete()==17&&unc_globe_bandwidth()==23);
 unc_globe_generate();assert(stock_generated==1);
 active=0;session_modes=0;setnum("ub_unc_globe",1);
 assert(unc_globe_complete()==1&&unc_globe_bandwidth()==0);
 native_heat_image=mock_image;
 unc_globe_generate();assert(!globe_ready&&native_heat_image==mock_image); /* rejects wrong-sized source */
 globe_set(mock_image,4,1024);globe_set(mock_image,8,1024);globe_set(mock_image,0x14,0x1a);
 *(unsigned short*)(mock_image+0xa4)=1024;*(unsigned short*)(mock_image+0xa6)=1024;
 U8 original[328];memcpy(original,mock_image,328);
 unc_globe_generate();assert(generated==1&&flushed==1&&unc_globe_ready()&&native_heat_image==globe_image);
 assert(!memcmp(original,mock_image,328));assert(!((__UINTPTR_TYPE__)globe_pixels&8191));
 unc_globe_generate();assert(generated==1); /* unchanged cells do not regenerate */
 heat_valid=1;heat_cells[10]=100;heat_generation=123;
 unc_globe_generate();assert(generated==2&&globe_last[10]==100);
 setnum("ub_unc_globe",0);globe_frame();assert(native_heat_image==0&&!globe_ready&&!native_population_generated);
 setnum("ub_unc_globe",1);session_modes=16;assert(unc_globe_complete()==17);unc_globe_generate();assert(stock_generated==2);
 session_modes=0;active=1;assert(unc_globe_complete()==17);unc_globe_generate();assert(!globe_ready);active=0;
 unc_globe_generate();stock_ready=0;setnum("ub_unc_globe",0);globe_frame();assert(native_heat_image==0); /* stale UI assets never restored */
 unsigned char encoded[65536],grid[648];memset(grid,0,sizeof(grid));
 for(int fixture=0;fixture<3;++fixture){
  if(fixture==1){grid[0]=20;grid[647]=255;}if(fixture==2)memset(grid,123,sizeof(grid));
  unsigned bytes=globe_encode(encoded,grid);char filename[40];snprintf(filename,sizeof(filename),"globe_points_%d.zlib",fixture);
  FILE*f=fopen(filename,"wb");assert(f);assert(fwrite(encoded,1,bytes,f)==bytes);fclose(f);
 }
 puts("PASS: UNC globe stock fallback, MP scope, immutable stock image, owned storage, bounded generation, cache reuse and unload restoration");
 memset(globe_pixels,0,GLOBE_BYTES);memset(grid,0,sizeof(grid));grid[0]=1;
 int dotx=5*1024/360,doty=1023-5*1024/180;
 memset(globe_pixels+(doty*1024+dotx)*4,191,4);globe_soften(globe_pixels,grid);
 assert(globe_pixels[(doty*1024+dotx)*4]==191&&globe_pixels[((doty+1)*1024+dotx)*4]>0);
 assert(globe_pixels[(doty*1024+1023)*4]>0); /* longitude wraps at date line */
 int lit=0;for(unsigned i=0;i<GLOBE_BYTES;i+=4){assert(globe_pixels[i]==globe_pixels[i+3]);if(globe_pixels[i])++lit;}
 assert(lit>100&&lit<3000);memset(grid,0,sizeof(grid));globe_soften(globe_pixels,grid);
 for(unsigned i=0;i<GLOBE_BYTES;++i)assert(!globe_pixels[i]);
 puts("PASS: soft-dot brightness, alpha, date-line wrap, bounded footprint and empty grid");
 online_reset();online_tick();assert(strstr(sent,"T6IX1 count "));int before_count=sends;
 online_tick();assert(sends==before_count);
 char*cnt[]={"T6IX1","count","123","12"};online_take(cnt,4);
 assert(online_valid&&!online_waiting&&!strcmp(get("ub_unc_online_players"),"123")&&!strcmp(get("ub_unc_online_lobbies"),"12"));
 online_waiting=1;cnt[2]="4294967296";online_take(cnt,4);assert(!strcmp(get("ub_unc_online_players"),"123")&&online_waiting);
 clock_ms+=46000;online_tick();assert(!strcmp(get("ub_unc_online_status"),"cached"));
 online_reset();assert(!online_valid&&!*get("ub_unc_online_players"));
 ui_state=1;unc_frame();assert(value("ub_pb_connect_busy")==1);ui_state=2;unc_frame();assert(value("ub_pb_connect_loading")==1&&!value("ub_pb_connect_busy"));setnum("ub_pb_join_cancel",1);unc_frame();assert(cancel_count==1&&!value("ub_pb_connect_busy"));unc_frame();assert(cancel_count==1);
 puts("PASS: UNC online totals, throttling, bounded parsing, last-known status and endpoint reset");
 puts("PASS: UNC 32 pages, lock metadata, PIN handoff/relay, refusal stops retries, pinlock/stale-row guards, and browser regressions");
 /* Probe acceptance never changes connection state or publishes an address. */
 active=0;operation=0;resolving=0;count=1;memset(rows,0,sizeof(rows));strcpy(rows[0].id,"ABC234");strcpy(cookie,"0123456789abcdef");
 ping_begin();ping_tick();assert(rows[0].ping==-1&&rows[0].ping_stage==1&&strstr(sent,"T6IX1 probe "));
 char token[32];ping_token(token,0);char *ready[]={"T6IX1","probeready",token,"ABC234"};
 clock_ms+=50;ping_take(ix_ip+1,ix_port,ready,4);assert(rows[0].ping_stage==1);
 ready[3]="BAD234";ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping_stage==1);ready[3]="ABC234";
 ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping_stage==2&&strstr(sent,"T6IX1 routeping "));U32 route=rows[0].route_at;
 clock_ms+=100;ping_take(ix_ip,ix_port,ready,4);assert(rows[0].route_at==route);
 ready[1]="routepong";ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping==100&&rows[0].ping_route&&rows[0].ping_stage==3&&!rows[0].ip);
 clock_ms+=20;ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping==100);
 ping_begin();ping_tick();ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping==-1); /* stale generation */
 ping_token(token,0);ready[1]="probeready";clock_ms+=4001;ping_take(ix_ip,ix_port,ready,4);assert(rows[0].ping==-1&&rows[0].ping_stage==1);
 rows[0].ip=0x0a000002;rows[0].port=4976;ping_begin();ping_tick();ping_token(token,0);ready[1]="pong";
 ping_take(rows[0].ip,4977,ready,3);assert(rows[0].ping==-1);ping_take(rows[0].ip,4976,ready,3);assert(rows[0].ping==0&&!rows[0].ping_route);
 U32 g,i;assert(!ping_parse("4294967296:0",&g,&i)&&!ping_parse("1:",&g,&i)&&!ping_parse("1:0junk",&g,&i));
 puts("PASS: hidden/direct ping, source/id/generation validation, duplicate ready/pong, timeout, zero RTT and no address disclosure");

 /* Both browser and future Find Game use this exact authoritative join gate. */
 refuse_connect=0;join_row=0;strcpy(selected,rows[0].id);strcpy(rows[0].mm,"custom");strcpy(rows[0].mmrev,"0123456789abcdef");
 int before_join=connects;
 mm_join_gate("10.0.0.161:4976","lobby","\\mm\\custom\\mmrev\\0123456789abcdef");
 assert(mm_join_wait&&connects==before_join&&strstr(sent,"playlists2 "));
 char reply[1800];snprintf(reply,sizeof reply,"T6IX1 playlist2 %s fedcba9876543210 0 1\ncustom\nCustom pool\ntdm\nmp_hydro",mm_catalog.nonce);
 mm_take(reply);assert(mm_join_wait&&connects==before_join);
 snprintf(reply,sizeof reply,"T6IX1 playlist2 %s 0123456789abcdef 0 1\ncustom\nCustom pool\ntdm\nmp_hydro",mm_catalog.nonce);
 mm_take(reply);assert(!mm_join_wait&&connects==before_join+1&&!strcmp(unc_mm_id(),"custom")&&!strcmp(unc_mm_revision(),"0123456789abcdef"));
 mm_begin("");snprintf(reply,sizeof reply,"T6IX1 playlist2 %s fedcba9876543210 0 1\ncustom\nNew pool\ndom\nmp_skate",mm_catalog.nonce);
 mm_take(reply);assert(!strcmp(mm_session.name,"Custom pool")&&!strcmp(mm_session.maps,"mp_hydro"));
 mm_join_gate("10.0.0.161:4976","match","\\mm\\\\mmrev\\");assert(!*unc_mm_id()&&!strcmp(mm_kind,"match")&&connects==before_join+2);
 mm_join_gate("10.0.0.161:4976","lobby","\\mm\\custom");assert(connects==before_join+2&&strstr(status_text,"invalid matchmaking"));
 mm_join_gate("10.0.0.161:4976","lobby","");assert(mm_join_wait);clock_ms+=15000;mm_tick();assert(!mm_join_wait&&connects==before_join+2&&strstr(status_text,"unavailable"));
 mm_join_gate("10.0.0.161:4976","lobby","\\mm\\zm");assert(!strcmp(unc_mm_id(),"zm")&&!*unc_mm_revision()&&connects==before_join+3);
 /* F84: a join from a row passes its listed start location to the direct client as the fallback. */
 strcpy(rows[0].zmloc,"farm");mm_join_gate("10.0.0.161:4976","match","\\mm\\zm");assert(!strcmp(zm_hint_seen,"farm")&&connects==before_join+4);
 strcpy(selected,"NOTROW");mm_join_gate("10.0.0.161:4976","match","\\mm\\zm");assert(!*zm_hint_seen);strcpy(selected,rows[0].id);rows[0].zmloc[0]=0;
 before_join+=1;
 /* F83: a legacy host (no revision). Its playlist comes from UNC first: fetched when our catalog lacks it. */
 {int before_connects=connects;
  mm_join_gate("10.0.0.161:4976","lobby","\\mm\\objective");assert(mm_join_wait&&connects==before_connects&&strstr(sent,"playlists2 "));
  snprintf(reply,sizeof reply,"T6IX1 playlist2 %s 1111222233334444 0 1\nobjective\nObjective UNC\ndom,ctf\nmp_hydro,mp_skate",mm_catalog.nonce);mm_take(reply);
  assert(!mm_join_wait&&connects==before_connects+1&&!strcmp(unc_mm_id(),"objective")&&!*unc_mm_revision()&&!strcmp(unc_mm_pool()->modes,"dom,ctf")&&!strcmp(unc_mm_pool()->maps,"mp_hydro,mp_skate"));
  /* Already in the catalog: no fetch, UNC's roster again. */
  char before_sent[sizeof sent];strcpy(before_sent,sent);mm_join_gate("10.0.0.161:4976","lobby","\\mm\\objective");
  assert(!mm_join_wait&&connects==before_connects+2&&!strcmp(sent,before_sent)&&!strcmp(unc_mm_pool()->name,"Objective UNC"));
  /* UNC answers without that playlist: PC's built-in roster, as a PC host without the catalog runs. */
  mm_join_gate("10.0.0.161:4976","lobby","\\mm\\party");assert(mm_join_wait&&connects==before_connects+2);
  snprintf(reply,sizeof reply,"T6IX1 playlist2 %s 1111222233334444 0 1\nobjective\nObjective UNC\ndom,ctf\nmp_hydro,mp_skate",mm_catalog.nonce);mm_take(reply);
  assert(!mm_join_wait&&connects==before_connects+3&&!strcmp(unc_mm_id(),"party")&&!strcmp(unc_mm_pool()->modes,"gun,shrp,oic,sas")&&!strncmp(unc_mm_pool()->maps,"mp_raid,mp_slums,",17)&&!strcmp(get("ub_mm_session_name"),"PARTY MODES"));
  /* UNC does not answer: the same last resort after the 15 s wait, and the stopped fetch reports nothing later. */
  mm_join_gate("10.0.0.161:4976","lobby","\\mm\\ffa");assert(mm_join_wait&&connects==before_connects+3);clock_ms+=15000;mm_tick();
  assert(!mm_join_wait&&!mm_catalog.waiting&&connects==before_connects+4&&!strcmp(unc_mm_pool()->modes,"dm")&&!strcmp(get("ub_mm_busy"),"0"));
  clock_ms+=15000;mm_tick();assert(!strstr(status_text,"timed out"));
  /* A host that names a revision runs UNC's playlist: no built-in roster, the join stops if UNC lacks it. */
  mm_join_gate("10.0.0.161:4976","lobby","\\mm\\tdm\\mmrev\\1111222233334444");assert(mm_join_wait&&connects==before_connects+4);
  snprintf(reply,sizeof reply,"T6IX1 playlist2 %s 1111222233334444 0 1\nobjective\nObjective UNC\ndom,ctf\nmp_hydro,mp_skate",mm_catalog.nonce);mm_take(reply);
  assert(!mm_join_wait&&connects==before_connects+4&&strstr(status_text,"missing from the host"));
  /* Put back the catalog the search tests below use. */
  mm_begin("");snprintf(reply,sizeof reply,"T6IX1 playlist2 %s fedcba9876543210 0 1\ncustom\nNew pool\ndom\nmp_skate",mm_catalog.nonce);
  mm_take(reply);assert(!mm_catalog.waiting&&mm_catalog.count==1&&!strcmp(mm_catalog.revision,"fedcba9876543210"));}
 unc_mm_clear();assert(!*unc_mm_id());
 puts("PASS: browser matchmaking revision gate, no connect before complete exact catalog, immutable session, direct running match, explicit empty metadata, legacy hint, timeout and separate Zombies");
 connecting=0;ui_state=0;operation=0;active=0;session_modes=2;
 Dvar_SetFromStringByName("ub_mm_selected","custom");Dvar_SetFromStringByName("ub_mm_selected_revision","fedcba9876543210");
 count=1;strcpy(rows[0].id,"OLD234");U32 cached_epoch=epoch;
 /* F84: a list refresh still running is taken over, not refused; a join in flight still refuses. */
 operation=2;mm_search_begin();assert(!mm_searching&&!strcmp(get("ub_mm_action"),"error"));
 operation=1;mm_search_begin();assert(mm_searching&&operation==1);operation=0;mm_searching=0;
 mm_search_begin();assert(mm_searching&&operation==1);operation=0;mm_search_tick();assert(!strcmp(get("ub_mm_action"),"error")&&!*unc_mm_id());
 assert(count==1&&epoch==cached_epoch&&!strcmp(rows[0].id,"OLD234"));
 mm_search_begin();assert(mm_searching);operation=0;mm_list_complete=1;count=0;mm_search_tick();assert(!strcmp(get("ub_mm_action"),"host")&&!strcmp(unc_mm_id(),"custom"));
 unc_mm_clear();mm_search_begin();operation=0;mm_list_complete=1;count=2;memset(rows,0,2*sizeof(Row));
 for(int i=0;i<2;++i){strcpy(rows[i].id,i?"DEF567":"ABC234");strcpy(rows[i].mm,"custom");strcpy(rows[i].mode,"dom");strcpy(rows[i].map,"mp_skate");strcpy(rows[i].state,i?"match":"lobby");rows[i].players=i?3:1;rows[i].max=8;rows[i].netfieldchk=pc_schema_cold_crc;}
 mm_badge_pick("nx");assert(!*mm_pick_plat);
 mm_badge_pick("pc;anything");assert(!*mm_pick_plat);
 strcpy(rows[1].plat,"pc");
 /* F84: modded, mod-running and unplayable-checksum sessions are skipped, as PC skips them. */
 rows[1].modded=1;assert(!mm_matches_search(rows+1));rows[1].modded=0;strcpy(rows[1].mod,"zombieblood");assert(!mm_matches_search(rows+1));rows[1].mod[0]=0;
 rows[1].netfieldchk=12345;assert(!mm_matches_search(rows+1));rows[1].netfieldchk=pc_schema_crc;assert(mm_matches_search(rows+1));rows[1].netfieldchk=pc_schema_cold_crc;
 mm_search_tick();assert(!strcmp(get("ub_mm_action"),"searching")&&mm_checking&&operation==2&&join_row==1&&!strcmp(get("ub_mm_search_status"),"Searching for an available matchmaking lobby or match...")); /* fuller running match wins; no lobby is named */
 assert(!*get("ub_mm_host_plat")&&!strcmp(mm_pick_plat,"pc"));
 strcpy(rows[1].plat,"switch"); /* this later listing cannot change the committed pick */
 /* F87: the pick is announced ("joining", CONNECTING) only once its host has taken us. */
 mm_search_tick();assert(!strcmp(get("ub_mm_action"),"searching"));
 /* F131: a lobby join that completes in this very frame: nothing is pending any more, and the join is only seen as accepted by asking for its state. It counts as joined (it used to be written off as no_answer). */
 operation=0;accept_on_ask=1;mm_search_tick();assert(!strcmp(get("ub_mm_action"),"joining")&&!mm_checking&&!strcmp(get("ub_mm_checked"),"DEF567=joined"));accepted=0;accept_on_ask=0;
 assert(!strcmp(get("ub_mm_host_plat"),"pc")&&!*mm_pick_plat);
 /* UI2 checks each candidate within the search budget. */
 unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;memset(rows,0,4*sizeof(Row));
 for(int i=0;i<4;++i){snprintf(rows[i].id,7,"MMR23%d",i+2);strcpy(rows[i].mm,"custom");strcpy(rows[i].mode,"dom");strcpy(rows[i].map,"mp_skate");strcpy(rows[i].state,"lobby");strcpy(rows[i].name,"Lobby");rows[i].players=(U32)i+1;rows[i].max=8;rows[i].netfieldchk=pc_schema_cold_crc;}
 assert(!*get("ub_mm_host_plat"));strcpy(rows[3].plat,"ios");strcpy(rows[2].plat,"apk");
 mm_search_tick();assert(mm_checking&&join_row==3&&operation==2&&!strcmp(selected,"MMR235"));
 assert(!strcmp(mm_pick_plat,"ios")&&!*get("ub_mm_host_plat"));
 /* A failed join leaves the scan error set; the next pick must not read it as an unfinished search. */
 Dvar_SetFromStringByName("ub_pb_scan_errors","1");operation=0;ui_state=0;last_failure=1;clock_ms+=300;mm_search_tick();
 assert(!mm_checking&&mm_searching&&!strcmp(get("ub_mm_search_status"),"Searching for an available matchmaking lobby or match...")&&!strcmp(get("ub_mm_checked"),"MMR235=full")&&!strcmp(get("ub_mm_action"),"searching"));
 assert(!*mm_pick_plat);
 mm_search_tick();assert(mm_checking&&join_row==2&&!strcmp(selected,"MMR234"));
 assert(!strcmp(mm_pick_plat,"apk")&&!*get("ub_mm_host_plat"));
 puts("PASS: accepted host only, retry clears stale device, directory allowlist");
 ui_state=1;clock_ms+=MM_CHECK_MS-1;mm_search_tick();assert(mm_checking);
 int cancels=cancel_count;clock_ms+=1;mm_search_tick();assert(!mm_checking&&cancel_count==cancels+1&&!ui_state&&strstr(get("ub_mm_checked"),"MMR234=no_answer")&&!strcmp(get("ub_mm_search_status"),"Searching for an available matchmaking lobby or match..."));
 mm_search_tick();assert(mm_checking&&join_row==1);
 operation=0;ui_state=0;last_failure=3;mm_search_tick();assert(strstr(get("ub_mm_checked"),"MMR233=refused"));
 mm_search_tick();assert(mm_checking&&join_row==0&&!strcmp(selected,"MMR232"));
 operation=0;ui_state=0;last_failure=1;mm_search_tick();
 mm_search_tick();assert(!mm_checking&&!strcmp(get("ub_mm_action"),"host")&&!strcmp(get("ub_mm_checked"),"MMR235=full MMR234=no_answer MMR233=refused MMR232=full"));
 /* The total time budget still bounds the wait on stale hosts. */
 unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking&&mm_tried_n==1);
 ui_state=1;clock_ms+=MM_CHECK_MS;mm_search_tick();assert(!mm_checking&&mm_searching);
 mm_search_tick();assert(mm_checking&&mm_tried_n==2);
 operation=0;ui_state=0;last_failure=1;clock_ms+=MM_BUDGET_MS-MM_CHECK_MS;mm_search_tick();mm_search_tick();
 assert(!mm_checking&&!strcmp(get("ub_mm_action"),"host")&&mm_tried_n==MM_TRIES&&!strcmp(get("ub_mm_search_status"),"Searching for an available matchmaking lobby or match..."));
 /* Exercise an actual packet through collect() and search. F147's earlier
    checks constructed rows directly and missed rejection of 10-digit CRCs. */
 {
  Row save_rows[4];memcpy(save_rows,rows,sizeof save_rows);
  U32 save_epoch=epoch;
  const char *list="T6IX1 servers 1 1 5\n"
   "ABC234 - \\protocol\\2091\\mode\\mp\\netfieldchk\\1437611153\\state\\lobby\\players\\1\\max\\18\\gametype\\dom\\mm\\custom\\mmrev\\fedcba9876543210\\plat\\pc\n"
   "DEF567 - \\protocol\\2091\\mode\\mp\\netfieldchk\\71093125\\state\\lobby\\players\\2\\max\\18\\gametype\\dom\\mm\\custom\\mmrev\\fedcba9876543210\\plat\\wiiu\n"
   "BAD234 - \\protocol\\2091\\mode\\mp\\netfieldchk\\5732578449\\state\\match\\players\\7\\max\\18\\gametype\\dom\\mm\\custom\\mmrev\\fedcba9876543210\\plat\\pc\n"
   "MOD234 - \\protocol\\2091\\mode\\mp\\netfieldchk\\71093125\\state\\lobby\\players\\6\\max\\18\\gametype\\dom\\mm\\custom\\mmrev\\fedcba9876543210\\modded\\1\n"
   "PIN234 - \\protocol\\2091\\mode\\mp\\netfieldchk\\71093125\\state\\lobby\\players\\5\\max\\18\\gametype\\dom\\mm\\custom\\mmrev\\fedcba9876543210\\lock\\1";
  U32 limit=0;
  assert(heat_uint("4294967295",&limit)&&limit==~0u);
  assert(!heat_uint("4294967296",&limit)&&!heat_uint("-1",&limit));
  assert(!heat_uint("1437611153x",&limit));
  unc_mm_clear();operation=0;ui_state=connecting=0;count=1;
  rows[0]=(Row){0};strcpy(rows[0].id,"ABC234");rows[0].ping=28;rows[0].ping_stage=3;rows[0].probe_at=clock_ms;
  mm_search_begin();char payload[1400];strcpy(payload,list);take(payload);
  assert(mm_list_complete&&count==5&&rows[0].netfieldchk==pc_schema_crc&&rows[1].netfieldchk==pc_schema_cold_crc&&!rows[2].netfieldchk);
  mm_search_tick();assert(mm_checking&&!strcmp(selected,"ABC234")&&strstr(sent,"ABC234 direct -"));
  assert(!strcmp(get("ub_mm_diag"),"pick N5 B2 C1 E2 M0"));
  assert(mm_join_mods("\\mods\\0\\mods\\1")<0&&mm_join_mods("\\mods\\")<0&&mm_join_mods("\\mods\\2")<0);
  int before_mod=connects;
  index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct\n\\mm\\custom\\mmrev\\fedcba9876543210\\mods\\1");
  assert(!operation&&before_mod==connects);
  operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct\n\\mm\\custom\\mmrev\\fedcba9876543210\\mods\\0");
  assert(test_hint==pc_schema_crc&&connecting&&!unc_public_mm_host());
  connecting=ui_state=operation=0;forget_follow();last_failure=1;mm_search_tick();mm_search_tick();
  assert(mm_checking&&!strcmp(selected,"DEF567")&&strstr(sent,"DEF567 direct -"));
  index_reply("T6IX1 joinok DEF567 10.0.0.161 4980 lobby relay\n\\mm\\custom\\mmrev\\fedcba9876543210");
  assert(test_hint==pc_schema_cold_crc&&connecting&&relay);
  connecting=ui_state=operation=0;forget_follow();mm_search_tick();mm_search_tick();
  assert(!mm_checking&&unc_public_mm_host()&&!strcmp(get("ub_mm_action"),"host"));
  unc_mm_clear();assert(!unc_public_mm_host());
  test_profile=1;mm_search_begin();operation=0;mm_list_complete=1;count=0;mm_search_tick();
  assert(!unc_public_mm_host()&&!strcmp(get("ub_mm_action"),"error"));
  test_profile=0;last_failure=0;memcpy(rows,save_rows,sizeof save_rows);count=4;epoch=save_epoch;ping_reset();
  puts("PASS: UI2 packet to search, unsigned checksum checks, ping ordering, PC and Wii U relay, mod and private gates, public earned slot");
 }

 /* F87: Back while a pick is checked cancels its join. */
 unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking&&mm_tried_n==1&&!*get("ub_mm_checked"));
 cancels=cancel_count;char cancel_value[12];snprintf(cancel_value,sizeof cancel_value,"%u",value("ub_mm_cancel")+1);Dvar_SetFromStringByName("ub_mm_cancel",cancel_value);
 mm_search_tick();assert(!mm_checking&&cancel_count==cancels+1&&!operation&&!strcmp(get("ub_mm_action"),"cancelled"));last_failure=0;
 /* F145: a matchmaking pick whose lobby's host answered the rendezvous, so that the lobby retry is armed as for any lobby join.
    The direct join dies unanswered: the pick is not written off, the other route is asked for at once, and its own time starts. */
 unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking&&mm_tried_n==1&&operation==2&&!mm_relay_asked);
 {char pick[7];strcpy(pick,selected);int s0;
  operation=0;relay=0;lobby_retry_arm();connecting=1;ui_state=1;tx=10;rx=0;last_failure=0;
  clock_ms+=3000;mm_search_tick();follow_tick(1);assert(mm_checking&&following&&follow_retry&&!follow_tries);
  ui_state=0;clock_ms+=1000;mm_search_tick();assert(mm_checking&&!*get("ub_mm_checked"));follow_tick(1);assert(!follow_tries);connecting=0;      /* the frame the join died in */
  s0=sends;clock_ms+=16;mm_search_tick();assert(mm_checking);follow_tick(1);
  assert(follow_tries==1&&operation==2&&sends==s0+1&&strstr(sent,pick)&&strstr(sent," relay")&&mm_relay_asked&&mm_check_at==clock_ms);
  clock_ms+=MM_CHECK_MS-1;mm_search_tick();assert(mm_checking);                                                                 /* the other route has its own time */
  /* the host takes it: the search says joining, as for any pick */
  operation=0;accept_on_ask=1;mm_search_tick();assert(!mm_checking&&!strcmp(get("ub_mm_action"),"joining")&&strstr(get("ub_mm_checked"),"=joined"));accepted=0;accept_on_ask=0;
  follow_joining=1;follow_waiting=0;active=1;stage=3;party_joined=1;follow_tick(1);assert(!following);active=0;stage=0;party_joined=0;      /* as after its joinok: the retry ends with the join */
  /* the other route dies too: now it is written off, and the retry is forgotten with it; nothing is left to join behind the menu */
  unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking&&!mm_relay_asked);strcpy(pick,selected);
  operation=0;relay=0;lobby_retry_arm();connecting=1;ui_state=1;
  clock_ms+=4000;ui_state=0;mm_search_tick();follow_tick(1);connecting=0;clock_ms+=16;mm_search_tick();follow_tick(1);assert(operation==2&&mm_relay_asked&&mm_checking);
  operation=0;clock_ms+=4000;mm_search_tick();
  assert(!mm_checking&&mm_searching&&!following&&!follow_retry&&!*follow_id&&strstr(get("ub_mm_checked"),"=no_answer")&&!strcmp(get("ub_mm_action"),"searching"));
  s0=sends;for(int i=0;i<40;++i){clock_ms+=1000;follow_tick(1);}assert(sends==s0);
  /* a host that is full or refuses is skipped at once, retry armed or not, and the retry goes with it */
  unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking);
  operation=0;relay=0;lobby_retry_arm();connecting=1;ui_state=0;last_failure=1;clock_ms+=500;mm_search_tick();
  assert(!mm_checking&&!following&&strstr(get("ub_mm_checked"),"=full"));last_failure=0;connecting=0;
  /* Back while the retry is armed: the join and the retry both end */
  unc_mm_clear();operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=4;mm_search_tick();assert(mm_checking);
  operation=0;relay=0;lobby_retry_arm();connecting=1;ui_state=1;
  snprintf(cancel_value,sizeof cancel_value,"%u",value("ub_mm_cancel")+1);Dvar_SetFromStringByName("ub_mm_cancel",cancel_value);
  mm_search_tick();assert(!mm_checking&&!following&&!follow_retry&&!connecting&&!strcmp(get("ub_mm_action"),"cancelled"));
  /* outside a search the browser's lobby retry keeps its three seconds */
  forget_follow();operation=0;relay=0;copy(selected,pick,sizeof(selected));lobby_retry_arm();connecting=0;ui_state=0;s0=sends;clock_ms+=16;follow_tick(1);
  assert(follow_tries==1&&sends==s0&&!operation);clock_ms+=2999;follow_tick(1);assert(sends==s0);clock_ms+=1;follow_tick(1);assert(sends==s0+1&&operation==2&&!mm_relay_asked);
  forget_follow();operation=0;connecting=0;ui_state=0;relay=0;last_failure=0;}
 operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=0;strcpy(mm_search_pool.maps,"mp_missing");mm_search_tick();assert(!strcmp(get("ub_mm_action"),"error")&&strstr(get("ub_mm_search_status"),"no installed maps"));
 operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=0;strcpy(mm_search_pool.maps,"mp_missing,mp_skate");mm_search_tick();assert(!strcmp(get("ub_mm_action"),"host")&&!strcmp(get("ui_mapname"),"mp_skate")&&!strcmp(mm_session.maps,"mp_missing,mp_skate"));
 mm_search_begin();operation=0;mm_list_complete=1;count=CAP;map_queries=0;
 for(U32 i=0;i<CAP;++i){Row*r=rows+i;*r=(Row){0};strcpy(r->mm,"custom");strcpy(r->mode,"dom");strcpy(r->map,"mp_missing");strcpy(r->state,"match");r->max=18;r->players=1;r->netfieldchk=pc_schema_cold_crc;}
 strcpy(rows[CAP-1].state,"lobby");mm_search_tick();
 assert(join_row==CAP-1&&operation==2&&map_queries==1);
 operation=0;mm_search_begin();operation=0;mm_list_complete=1;count=CAP;missing_map_installed=1;map_queries=0;
 for(U32 i=0;i<CAP;++i){Row*r=rows+i;strcpy(r->state,"match");r->players=i%17;}
 mm_search_tick();assert(join_row==16&&operation==2&&map_queries==1);missing_map_installed=0;operation=0;
 session_modes=18;Dvar_SetFromStringByName("ub_mm_selected","zm");Dvar_SetFromStringByName("ui_mapname","zm_transit");Dvar_SetFromStringByName("ui_gametype","zstandard");Dvar_SetFromStringByName("ui_zm_mapstartlocation","town");Dvar_SetFromStringByName("ui_zm_gamemodegroup","survival");
 mm_search_begin();Row z={0};strcpy(z.mm,"zm");strcpy(z.map,"zm_transit");strcpy(z.mode,"zstandard");strcpy(z.state,"lobby");strcpy(z.zmloc,"town");strcpy(z.zmgroup,"survival");z.max=4;z.players=1;z.netfieldchk=pc_schema_cold_crc;assert(mm_matches_search(&z));strcpy(z.zmloc,"farm");assert(!mm_matches_search(&z));strcpy(z.zmloc,"town");z.lock=1;assert(!mm_matches_search(&z));
 puts("PASS: Find Game fails closed on incomplete search, hosts only complete empty searches, selects fuller match, enforces map availability and exact Zombies location/group; F87 announces a pick only once its host takes us, skips a full, silent (8 s) or refusing host for the next fullest without naming it, hosts after three picks or 15 s of checks, and Back cancels a check");

 mm_searching=0;mm_join_wait=0;operation=1;mask=pages=total=0;count=1;strcpy(rows[0].id,"OLD234");U32 old_epoch=epoch;
 char partial[1401];strcpy(partial,pg2);take(partial);assert(count==1&&!strcmp(rows[0].id,"OLD234")&&epoch==old_epoch&&mask==2);
 char full[1401]="T6IX1 servers 1 2 2\nNEW234 - \\hostname\\New\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby";
 session_modes=2;take(full);assert(!operation&&count==2&&epoch==old_epoch+1&&!strcmp(rows[0].id,"NEW234"));
 operation=1;mask=pages=total=0;char empty[]="T6IX1 servers 1 1 0\n";take(empty);assert(count==0&&!operation);
 forget_follow(); /* the Find Game join above armed a lobby join retry (F81) */
 active=1;stage=2;copy(selected,"ABC234",sizeof(selected));copy(follow_id,selected,sizeof(follow_id));
 copy(follow_pin,"1234",sizeof(follow_pin));follow_relay=1;Dvar_SetFromStringByName("ub_unc_join_origin","1");
 unc_disconnect_reason("EXE_SERVER_DISCONNECTED");assert(!following);
 copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,"1234",sizeof(follow_pin));
 unc_disconnect_reason("EXE_MATCHENDED");assert(following);active=0;clock_ms+=2000;operation=0;
 follow_tick(1);assert(follow_waiting&&strstr(sent,"ABC234 relay - 1234"));
 char still[]="T6IX1 joinok ABC234 0 20901 match relay";take(still);assert(following&&!operation);
 clock_ms+=2000;follow_tick(1);char deny[]="T6IX1 err badpin denied";take(deny);assert(!following&&!operation&&!*follow_pin);
 puts("PASS: refresh preserves last-good rows and epoch until full generation, then swaps atomically including successful empty lists");

 setnum("ub_pb_active",0);setnum("ub_unc_front_active",0);setnum("ub_mm_active",0);
 operation=0;ui_state=0;connecting=0;clock_ms+=1000;ping_begin();unc_frame();
 assert(!opened&&!ping_running);
 U32 closed_generation=ping_generation;int sampled=telemetry_writes;
 for(int i=0;i<59;++i){clock_ms+=16;unc_frame();}
 assert(telemetry_writes==sampled&&ping_generation==closed_generation);
 net_received++;clock_ms+=56;unc_frame();
 assert(telemetry_writes==sampled+9&&value("ub_unc_net_received")==net_received);
 Dvar_SetFromStringByName("ub_pb_connect_status","Requesting connection...");unc_frame();
 assert(!strcmp(get("ub_pb_connect_status"),status_text));
 setnum("ub_pb_active",1);unc_frame();assert(opened&&operation==1&&ping_generation!=closed_generation);
 setnum("ub_pb_active",0);unc_frame();assert(!opened&&!operation&&!ping_running);
 Dvar_SetFromStringByName("ub_pb_source","obsolete");setnum("ub_pb_active",1);unc_frame();
 assert(opened&&operation==1&&!strcmp(get("ub_pb_source"),"UNC"));
 puts("PASS: idle telemetry cadence, live Lua join label, probe generation and immediate browser close/reopen");

 operation=0;refresh_pending=0;active=0;clock_ms+=1200;
 strcpy(selected,"ABC234");relay=1;
 mm_join_gate("10.0.0.161:4976","match","\\mm\\\\mmrev\\");
 assert(connecting&&ui_state==1);
 setnum("ub_pb_request",last_request+1);unc_frame();
 assert(!operation&&connecting&&refresh_pending);
 ui_state=0;unc_frame();
 assert(!connecting&&operation==1&&!refresh_pending&&strstr(sent,"T6IX1 list "));
 packet(pg2);packet("T6IX1 servers 1 2 2\nDEF567 - \\hostname\\First\\state\\match\\protocol\\2091\\mode\\mp\\players\\1\\max\\8");
 assert(count==2&&!operation&&!strcmp(get("ub_pb_id0"),"DEF567"));
 clock_ms+=1200;setnum("ub_pb_request",last_request+1);
 setnum("ub_pb_selected",0);setnum("ub_pb_join_epoch",epoch);setnum("ub_pb_join_request",last_join+1);
 unc_frame();assert(operation==2&&strstr(sent,"DEF567 direct"));
 puts("PASS: failed relay handoff releases queued refresh, republishes listed servers and accepts the next simultaneous refresh/join");

 /* F77: the follow's lobby join retries until it reaches the host's party: the routes
    alternating from the second try (F123); a reason reported by a failed join does not stop it. */
 operation=0;connecting=0;mm_join_wait=0;refuse_connect=0;resolving=0;active=1;stage=2;pc_party_enabled=0;
 copy(selected,"ABC234",sizeof(selected));join_row=count;copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,"1234",sizeof(follow_pin));follow_relay=0;
 Dvar_SetFromStringByName("ub_unc_join_origin","1");follow_log_start("join match direct");
 unc_disconnect_reason("EXE_MATCHENDED");assert(following&&strstr(get("ub_unc_follow"),";0 end follow direct"));
 active=0;clock_ms+=2000;
 follow_tick(1);assert(follow_waiting&&strstr(sent,"ABC234 direct - 1234"));
 char still_match[]="T6IX1 joinok ABC234 10.0.0.161 4980 match direct";take(still_match);assert(following&&!follow_joining);
 for(int attempt=0;attempt<4;++attempt){
  clock_ms+=3000;follow_tick(1);int other=attempt&1;
  assert(follow_waiting&&operation==2&&strstr(sent,other?"ABC234 relay - 1234":"ABC234 direct - 1234"));
  char lobby[64];strcpy(lobby,other?"T6IX1 joinok ABC234 0 20901 lobby relay":"T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");
  int before=connects;take(lobby);assert(following&&follow_joining&&connecting&&connects==before+1);
  assert(!strcmp(address,other?"10.0.0.161:20901":"10.0.0.161:4980")&&!strcmp(get("ub_unc_join_kind"),"lobby"));
  active=1;stage=3;clock_ms+=500;follow_tick(1);assert(follow_joining);
  unc_disconnect_reason("EXE_CANTJOINSESSION");assert(following&&*follow_id);
  if(attempt==3){party_joined=1;follow_tick(1);assert(!following&&!*follow_id&&strstr(get("ub_unc_follow"),"joined"));break;}
  active=0;stage=0;connecting=0;tx=9;rx=0;follow_tick(1);assert(following&&!follow_joining&&follow_tries==(U32)attempt+1);
  assert(strstr(get("ub_unc_follow"),"failed tx9 rx0"));
 }
 const char*record=get("ub_unc_follow");assert(strlen(record)<192&&!strncmp(record,"0 join match direct;",20)&&strstr(record,"lobby relay"));
 party_joined=0;
 /* F130: after a host migration the return goes to the new host's lobby: the row of the list with its address, or the listing
    it named */
 U32 f130_modes=session_modes;session_modes&=~16u;
 forget_follow();active=1;stage=2;connecting=0;operation=0;
 copy(selected,"ABC234",sizeof(selected));copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,"1234",sizeof(follow_pin));follow_relay=1;
 Dvar_SetFromStringByName("ub_unc_join_origin","1");follow_log_start("join match relay");
 assert(!unc_follow_listing("NEW234"));                                   /* no move yet: a listing is not taken */
 assert(!unc_follow_moved(0,4977)&&!unc_follow_moved(0x0a000005,0)&&!unc_follow_moved(0x0a000005,70000));
 assert(unc_follow_moved(0x0a000005,4977)&&!follow_relay&&!unc_follow_listing("new234")&&!unc_follow_listing("NEW2345")&&!unc_follow_listing(0));
 unc_disconnect_reason("EXE_MATCHENDED");assert(following&&follow_seek&&strstr(get("ub_unc_follow"),"moved seek"));
 active=0;stage=0;clock_ms+=2000;sent[0]=0;follow_tick(1);assert(operation==1&&strstr(sent,"T6IX1 list "));
 {char in_match[]="T6IX1 servers 1 1 2\nOLD234 10.0.0.9:4976 \\hostname\\Old\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby\n"
   "NEW234 10.0.0.5:4977 \\hostname\\New\\protocol\\2091\\mode\\mp\\players\\3\\max\\18\\state\\match";
  take(in_match);assert(following&&follow_seek&&!operation&&eq(follow_id,"ABC234"));}
 sent[0]=0;follow_tick(1);assert(!operation&&!sent[0]);                   /* not before its next time */
 clock_ms+=2000;follow_tick(1);assert(operation==1&&strstr(sent,"T6IX1 list "));
 {char lobby_now[]="T6IX1 servers 1 1 2\nOLD234 10.0.0.9:4976 \\hostname\\Old\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby\n"
   "NEW234 10.0.0.5:4977 \\hostname\\New\\protocol\\2091\\mode\\mp\\players\\3\\max\\18\\state\\lobby";
  take(lobby_now);assert(following&&!follow_seek&&!operation&&eq(follow_id,"NEW234")&&eq(selected,"NEW234"));}
 sent[0]=0;follow_tick(1);assert(follow_waiting&&operation==2&&strstr(sent,"NEW234 direct - 1234"));
 assert(strstr(get("ub_unc_follow"),"found listing"));
 forget_follow();operation=0;assert(!moved_ip&&!follow_seek&&!*moved_id);
 active=1;stage=2;copy(selected,"ABC234",sizeof(selected));copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,"1234",sizeof(follow_pin));follow_relay=0;
 Dvar_SetFromStringByName("ub_unc_join_origin","1");follow_log_start("join match direct");
 join_row=0;join_epoch=epoch-1;Dvar_SetFromStringByName("ub_unc_join_name","Departed");
 assert(unc_follow_moved(0x0a000005,4977)&&unc_follow_listing("NEW234"));
 unc_disconnect_reason("EXE_MATCHENDED");assert(following&&!follow_seek&&eq(follow_id,"NEW234")&&eq(selected,"NEW234")&&strstr(get("ub_unc_follow"),"moved listing"));
 active=0;stage=0;clock_ms+=2000;sent[0]=0;follow_tick(1);assert(follow_waiting&&operation==2&&strstr(sent,"NEW234 direct - 1234"));
 assert(join_row==1&&join_epoch==epoch&&eq(get("ub_unc_join_name"),rows[1].name));
 {
  U32 started_at=follow_start,origin_at=follow_origin;
  char gone[]="T6IX1 err noserver not listed";take(gone);
  assert(following&&follow_seek&&!follow_waiting&&!operation&&!*moved_id&&eq(follow_pin,"1234"));
  sent[0]=0;follow_tick(1);assert(!operation&&!*sent);
  clock_ms+=2000;follow_tick(1);assert(operation==1&&strstr(sent,"T6IX1 list "));
  /* Ambiguous aliases must not receive a join. A stale match alias must not
     hide the one real lobby when the next complete list arrives. */
  char aliases[]="T6IX1 servers 1 1 2\nNEW234 10.0.0.5:4977 \\hostname\\Stale\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby\n"
   "NOW234 10.0.0.5:4977 \\hostname\\Reopened\\protocol\\2091\\mode\\mp\\players\\3\\max\\18\\state\\lobby";
  take(aliases);assert(count==2&&following&&follow_seek&&!operation&&eq(selected,"NEW234"));
  clock_ms+=2000;follow_tick(1);assert(operation==1);
  char reopened[]="T6IX1 servers 1 1 3\nNEW234 10.0.0.5:4977 \\hostname\\Stale\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\match\n"
   "DIF234 10.0.0.5:4978 \\hostname\\Other\\protocol\\2091\\mode\\mp\\players\\1\\max\\18\\state\\lobby\n"
   "NOW234 10.0.0.5:4977 \\hostname\\Reopened\\protocol\\2091\\mode\\mp\\players\\3\\max\\18\\state\\lobby";
  take(reopened);assert(!follow_seek&&eq(follow_id,"NOW234")&&join_row==2&&join_epoch==epoch);
  follow_tick(1);assert(follow_waiting&&operation==2&&strstr(sent,"NOW234 direct - 1234"));
  assert(follow_start==started_at&&follow_origin==origin_at);
  char refused[]="T6IX1 err badpin wrong PIN";take(refused);assert(!following&&!operation&&!follow_seek&&!*follow_pin);
 }
 /* An announcement can be fresher than the last list. Keep the announced
    id without stale hints, and never reset the original timeout on a relist. */
 active=1;stage=2;copy(selected,"ABC234",sizeof(selected));copy(follow_id,selected,sizeof(follow_id));
 assert(unc_follow_moved(0x0a000005,4977)&&unc_follow_listing("FRE234"));
 unc_disconnect_reason("EXE_MATCHENDED");assert(following&&!follow_seek&&eq(selected,"FRE234")&&join_row>=count&&!*get("ub_unc_join_name"));
 active=0;stage=0;clock_ms+=2000;follow_tick(1);assert(follow_waiting&&operation==2);
 {char gone[]="T6IX1 err noserver gone";take(gone);assert(follow_seek);}
 clock_ms=follow_start+FOLLOW_WAIT_MS;follow_tick(1);assert(!following&&!operation&&!moved_ip);
 forget_follow();operation=0;
 /* a match that did not move returns to the listing it joined, as before */
 active=1;stage=2;copy(selected,"ABC234",sizeof(selected));copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,"1234",sizeof(follow_pin));
 Dvar_SetFromStringByName("ub_unc_join_origin","1");unc_disconnect_reason("EXE_MATCHENDED");assert(following&&!follow_seek&&eq(follow_id,"ABC234"));
 forget_follow();operation=0;active=0;stage=0;session_modes=f130_modes;
 /* Six failed joins give up; the record keeps the join that started it and its newest steps. */
 active=1;stage=2;connecting=0;copy(follow_id,selected,sizeof(follow_id));follow_log_start("join match relay");unc_disconnect_reason("EXE_MATCHENDED");active=0;
 for(int attempt=0;attempt<6;++attempt){
  clock_ms+=3000;follow_tick(1);assert(operation==2);char lobby[]="T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct";take(lobby);
  active=1;follow_tick(1);active=0;connecting=0;follow_tick(1);
 }
 assert(!following&&strstr(status_text,"Could not rejoin"));record=get("ub_unc_follow");
 assert(strlen(record)<192&&!strncmp(record,"0 join match relay;",19)&&strstr(record+strlen(record)-16,"failed tx9 rx0"));
 /* A failed join after the 60 s window ends the follow; a lobby joiner's match end is recorded, not followed. */
 active=1;stage=2;copy(follow_id,selected,sizeof(follow_id));follow_log_start("join match direct");unc_disconnect_reason("EXE_MATCHENDED");active=0;
 clock_ms+=2000;follow_tick(1);char lobby_late[]="T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct";take(lobby_late);
 active=1;clock_ms+=59000;follow_tick(1);assert(following);active=0;connecting=0;follow_tick(1);
 assert(!following&&strstr(get("ub_unc_follow"),"timed out"));
 /* F98: time outside the UNC menus, or before the game is back at the front end, does not count against the 60 s. */
 active=1;stage=2;copy(follow_id,selected,sizeof(follow_id));follow_log_start("join match direct");unc_disconnect_reason("EXE_MATCHENDED");active=0;operation=0;connecting=0;
 for(int second=0;second<100;++second){clock_ms+=1000;follow_tick(0);}
 assert(following&&!follow_waiting&&!operation);
 follow_ready=0;for(int second=0;second<100;++second){clock_ms+=1000;follow_tick(1);}follow_ready=1;
 assert(following&&!follow_waiting&&!operation);
 /* Back in a UNC menu it asks at once, and from there the 60 s run as before while the host is still in its match. */
 {int before_ask=sends;follow_tick(1);assert(sends==before_ask+1&&follow_waiting&&operation==2&&strstr(sent,"ABC234"));}
 {int asks=0;
  for(int i=0;i<40&&following;++i){char busy[]="T6IX1 joinok ABC234 0 20901 match direct";take(busy);assert(!operation);clock_ms+=2000;follow_tick(1);asks+=following;}
  assert(!following&&asks>=28&&asks<=30&&strstr(get("ub_unc_follow"),"timed out")&&strstr(status_text,"did not reopen"));}
 /* Five minutes after the match the follow ends even if the game never could ask. */
 active=1;stage=2;copy(follow_id,selected,sizeof(follow_id));follow_log_start("join match direct");unc_disconnect_reason("EXE_MATCHENDED");active=0;operation=0;
 for(int second=0;second<299;++second){clock_ms+=1000;follow_tick(0);}
 assert(following);
 clock_ms+=1000;follow_tick(0);assert(!following&&strstr(get("ub_unc_follow"),"timed out late")&&strstr(status_text,"did not reopen"));
 active=1;stage=2;pc_party_enabled=1;follow_log_start("join lobby direct");unc_disconnect_reason("EXE_MATCHENDED");
 assert(!following&&strstr(get("ub_unc_follow"),"end party s2 o1 id0"));pc_party_enabled=0;active=0;
 puts("PASS: post-match follow retries a failed lobby join (alternating route), stops on joining, six failures or 60 s, and records each step in 192 characters");

 /* F81: a lobby join started from the browser retries too: a fresh rendezvous each time, switching
    route every try, joining the match if the host has started it, and giving up after 4 joins or 30 s. */
 forget_follow();party_joined=0;active=0;stage=0;connecting=0;operation=0;mm_join_wait=0;resolving=0;relay=0;tx=10;rx=0;
 copy(selected,"ABC234",sizeof(selected));join_row=count;copy(join_pin,"4321",sizeof(join_pin));
 int start=connects;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");
 assert(connects==start+1&&following&&follow_retry&&follow_joining&&!strcmp(follow_pin,"4321")&&!follow_relay);
 assert(!strncmp(get("ub_unc_follow"),"0 join lobby direct",19));
 active=1;stage=3;follow_tick(1);assert(follow_joining);
 active=0;stage=0;connecting=0;follow_tick(1);assert(following&&!follow_joining&&follow_tries==1&&strstr(get("ub_unc_follow"),"failed tx10 rx0"));
 follow_tick(1);assert(!follow_waiting);clock_ms+=3000;follow_tick(1);assert(follow_waiting&&strstr(sent,"ABC234 relay - 4321")&&strstr(status_text,"trying the lobby again"));
 index_reply("T6IX1 joinok ABC234 0 20901 lobby relay");assert(follow_joining&&connects==start+2&&!strcmp(address,"10.0.0.161:20901"));
 active=1;stage=3;party_joined=1;follow_tick(1);assert(!following&&!follow_retry&&strstr(get("ub_unc_follow"),"joined"));party_joined=0;
 /* The host starts its match during the retries: the match is joined, and a post-match follow is set up for it. */
 active=0;stage=0;connecting=0;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");assert(follow_retry);
 connecting=0;follow_tick(1);clock_ms+=3000;follow_tick(1);assert(follow_waiting);
 int before_match=connects;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 match direct");
 assert(!following&&!follow_retry&&connects==before_match+1&&!strcmp(follow_id,"ABC234")&&!strcmp(get("ub_unc_join_kind"),"match"));
 /* Four joins with no answer give up; so do 30 s. */
 forget_follow();connecting=0;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");
 for(int attempt=1;attempt<4;++attempt){
  connecting=0;follow_tick(1);assert(following&&follow_tries==(U32)attempt);clock_ms+=3000;follow_tick(1);assert(follow_waiting);
  assert(strstr(sent,attempt&1?"ABC234 relay":"ABC234 direct"));index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");assert(follow_joining);
 }
 connecting=0;follow_tick(1);assert(!following&&strstr(status_text,"did not answer the lobby join"));
 forget_follow();connecting=0;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");connecting=0;follow_tick(1);clock_ms+=31000;follow_tick(1);
 assert(!following&&strstr(get("ub_unc_follow"),"timed out"));
 /* A match join started from the browser arms no retry; Cancel stops one. */
 forget_follow();connecting=0;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 match direct");assert(!following&&!follow_retry);
 connecting=0;operation=2;index_reply("T6IX1 joinok ABC234 10.0.0.161 4980 lobby direct");assert(follow_retry);setnum("ub_pb_join_cancel",last_cancel+1);unc_frame();assert(!following&&!follow_retry);
 puts("PASS: a browser lobby join retries with a fresh rendezvous (switching route), joins the match if it started, and stops on joining, 4 joins, 30 s or Cancel");
}



U8 native_population_generated;int pc_party_enabled;int dc_follow_ready(void){return follow_ready;}int pc_party_follow_joined(void){return party_joined;}
void saved_disconnect_reason(const char*s){(void)s;}

void atlas_frame(void){}

void remote_pointer_frame(void){}
