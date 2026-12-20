#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "host_usercmd.h"
#include "codec.c"
void aim_command(U32 k,U32 l,const U8*p){(void)k;(void)l;assert(p);}
U8 client_ui[0x464*4];static const char*config_id="32";U8 *pc_client_connections,*pc_client_actives;const char*pc_config_string(int n){assert(n==3);return config_id;}static U32 test_now;U32 Sys_Milliseconds(void){return test_now;}void pc_log_write(void){}void pc_preserve_timeout(void){}void Dvar_SetFromStringByName(const char*k,const char*v){(void)k;(void)v;}
float Dvar_GetFloat(const void*d){(void)d;return 30.0f;}
U32 pc_realtime;static int timeout_calls;void saved_check_timeout(int local){(void)local;++timeout_calls;}
static int refusal_frames;void host_weapon_refusal_frame(void){++refusal_frames;}   /* F135 */
volatile U32 active,stage;U32 selected_schema_crc;int join_local;static int stock_calls;
static char last_info[40];
static U8 from_cmd[68],to_cmd[68],packet[1024];static U32 size,bit;
static void*thread_id=(void*)1;void*OSGetCurrentThread(void){return thread_id;}
void pc_snapshot_reset(void){}
short saved_bigshort(short v){return v;}U32 saved_biglong(U32 v){return v;}unsigned long long saved_big64(unsigned long long v){return v;}
static int local_handshake_test;
static int resend_calls;void saved_resend(int n){assert(n==0);++resend_calls;if(local_handshake_test){assert(!host_party_scope()&&!host_scope()&&pc_crc()==42);pc_info(0,"netfieldchk","42");assert(!strcmp(last_info,"42"));}}static int simulate_packet,simulate_sequence,simulate_ack=1,simulate_result=7;
int saved_packet(int a,const Adr*b,Msg*c,int d,int e){(void)a;(void)b;(void)c;(void)d;(void)e;
 if(simulate_packet&&pc_client_connections){
  if(!pc_client_connections[0x2434f])*(U32*)(pc_client_connections+0xc)=pc_realtime;
  if(simulate_ack)++*(U32*)(pc_client_connections+0x4340);
  if(simulate_sequence)++*(U32*)(pc_client_connections+0x2435c);
 }
 return simulate_result;}
int pc_settings_body(Msg*m){(void)m;pc_codec_frame();assert(pc_crc()==(selected_schema_crc?selected_schema_crc:pc_schema_crc));return 7;}
static int fragment_result,fragment_scope;
int saved_nextfragment(void*p){(void)p;fragment_scope=pc_codec_active();return fragment_result;}
const List*saved_fieldlist(int a,int b){(void)a;(void)b;return 0;}
/* F127: the connect message's challenge and the follower's proof beside it */
static int mig_armed,mig_cap,mig_hold;static char mig_info[96],mig_xuid[24];
int unc_migrate_hold(int local){(void)local;return mig_hold;}   /* F130 */
static int mig_outer,mig_outer_calls;int unc_migrate_outer(int local){(void)local;++mig_outer_calls;return mig_outer;}   /* F131 */
int unc_migrate_capability(char*o){if(!mig_cap)return 0;memcpy(o,"2.2.2",6);return 1;}   /* F129 */
int unc_migrate_proof(const char*c,char*o){if(!mig_armed)return 0;snprintf(o,33,"proof-for-%s",c);return 1;}
void unc_migrate_note_xuid(const char*v){snprintf(mig_xuid,sizeof(mig_xuid),"%s",v);}
void saved_info(char*a,const char*b,const char*c){(void)a;
 if(!strcmp(b,"challenge")||!strcmp(b,"uncMigToken")||!strcmp(b,"uncMigCap")||!strcmp(b,"xuid")){snprintf(mig_info+strlen(mig_info),sizeof(mig_info)-strlen(mig_info),"%s=%s;",b,c);return;}
 assert(!strcmp(b,"netfieldchk"));snprintf(last_info,sizeof(last_info),"%s",c);}
U32 saved_crc(void){return 42;}
static int field_test;static U32 field_wire,field_baseline;
void saved_field(Msg*a,int b,const U8*c,U8*d,const Field*e,int f,int g){(void)a;(void)b;(void)f;(void)g;if(!field_test)return;
 if(e->size==2){assert(!c||*(const unsigned short*)(c+e->offset)==field_baseline);*(unsigned short*)(d+e->offset)=(unsigned short)field_wire;}
 else if(e->size==1)d[e->offset]=(U8)field_wire;else *(U32*)(d+e->offset)=field_wire;
}
static int entity_fixture_removed,entity_fixture_copy;static U32 entity_wire_type,entity_old_type;
int saved_read_entity(Msg*m,int time,const U8*from,U8*to,U32 number,int bits,int mode,int client){
 (void)m;(void)time;assert(number==77&&bits==10&&mode==3&&client==0);
 if(entity_fixture_removed)return 1;
 assert(*(const unsigned short*)(from+216)==entity_old_type);
 for(int i=0;i<256;++i)to[i]=from[i];
 if(!entity_fixture_copy){
  *(unsigned short*)(to+216)=(unsigned short)entity_wire_type;
  const List *list=&pc_entity_lists[1];unsigned i=0;
  while(i<list->count&&strcmp(list->fields[i].name,"un1"))++i;
  assert(i<list->count&&list->fields[i].offset==246&&list->fields[i].size==1&&list->fields[i].bits==8);
  field_wire=9;field_test=1;pc_field(m,time,from,to,&list->fields[i],0,1);field_test=0;
 }
 return 0;
}
static void test_entity_headers(void){
 U32 a[64]={0},b[64]={0},original[64];U8*from=(U8*)a,*to=(U8*)b;Msg m={{0}};
 active=1;stage=2;int scope=pc_scope_enter();
 for(U32 v=0;v<239;++v){entity_wire_type=21+v;entity_old_type=21+v;*(unsigned short*)(from+216)=(unsigned short)event_type_from_pc(21+v);from[246]=7;from[247]=0xa5;memcpy(original,a,sizeof(a));
  for(int copy=0;copy<2;++copy){entity_fixture_copy=copy;assert(!pc_read_entity(&m,0,from,to,77,10,3,0));assert(*(unsigned short*)(to+216)==event_type_from_pc(21+v));assert(to[246]==(copy?7:9)&&to[247]==0xa5);assert(!memcmp(original,a,sizeof(a)));}
 }
 entity_fixture_removed=1;memcpy(original,b,sizeof(b));assert(pc_read_entity(&m,0,from,to,77,10,3,0)==1&&!memcmp(original,b,sizeof(b)));entity_fixture_removed=0;
 pc_scope_leave(scope);active=0;entity_fixture_copy=1;entity_old_type=*(unsigned short*)(from+216);assert(!pc_read_entity(&m,0,from,to,77,10,3,0)&&!memcmp(a,b,sizeof(a)));stage=0;
 puts("PASS: direct entity-header event translation, all239 events, unchanged deltas, baseline immutability, adjacent-byte preservation, removals and native passthrough");
}
static void test_event_wire(void){
 U32 source[128]={0},target[128]={0},copy[128];U8*from=(U8*)source,*to=(U8*)target;Msg m={{0}};
 Field event={"events[0]",192,1,-94,0},ps={"predictableEvents[0]",348,4,-94,0},type={"eType",216,2,-58,0};
 active=1;stage=2;int scope=pc_scope_enter();assert(scope);field_test=1;
 for(unsigned v=0;v<239;++v){field_wire=v;pc_field(&m,0,from,to,&event,0,0);assert(to[192]==(v<50?v:v+1));pc_field(&m,0,from,to,&ps,0,0);assert(*(U32*)(to+348)==to[192]);assert(event_to_pc(to[192])==v);}
 field_wire=86;pc_field(&m,0,from,to,&event,0,0);assert(to[192]==87); /* Town FX must never dispatch fake fire 86. */
 *(unsigned short*)(from+216)=108;memcpy(copy,source,sizeof(source));field_baseline=107;field_wire=107;
 pc_field(&m,0,from,to,&type,0,0);assert(*(unsigned short*)(to+216)==108&&!memcmp(source,copy,sizeof(source)));
 field_wire=239;pc_field(&m,0,from,to,&event,0,0);assert(to[192]==0);assert(event_to_pc(50)==0);
 pc_scope_leave(scope);active=0;field_wire=86;pc_field(&m,0,from,to,&event,0,0);assert(to[192]==86);field_test=0;stage=0;
 puts("PASS: Town FX/fire separation, every shared event round trip, PS events, eType wire baseline, unsupported events and native passthrough");
}
int pc_party_address(Adr*a,const U8*b){(void)a;(void)b;return 0;}
int saved_commonaddr(Adr*a,const U8*b,const void*c){(void)a;(void)b;(void)c;return 1;}
void*Dvar_FindVar(const char*n){(void)n;return 0;}const char*Dvar_GetString(const void*d){(void)d;return "";}
void saved_usercmd(Msg*m,int k,const U8*f,const U8*t,int force){(void)m;(void)k;(void)f;(void)t;(void)force;++stock_calls;}
static void putbits(U32 value,int count){for(int i=0;i<count;++i){if(!(bit&7)){bit=size*8;assert(size<sizeof(packet));packet[size++]=0;}packet[bit>>3]|=((value>>i)&1)<<(bit&7);++bit;}}
void native_bit0(Msg*m){(void)m;putbits(0,1);}void native_bit1(Msg*m){(void)m;putbits(1,1);}
void native_bits(Msg*m,int v,int n){(void)m;putbits((U32)v,n);}
void native_byte(Msg*m,int v){(void)m;assert(size<sizeof(packet));packet[size++]=(U8)v;}
void native_long(Msg*m,int v){for(int i=0;i<4;++i)native_byte(m,(int)((U32)v>>(i*8)));}
void native_keybit(Msg*m,int k,int v,int n){native_bits(m,k^v,n);}
void native_key(Msg*m,int k,int old,int value,int n){if(old==value)native_bit0(m);else{native_bit1(m);native_bits(m,k^value,n);}}
void native_keybyte(Msg*m,int k,int old,int value){if((U8)old==(U8)value)native_bit0(m);else{native_bit1(m);native_byte(m,k^value);}}
void native_keyshort(Msg*m,int k,int old,int value){if((unsigned short)old==(unsigned short)value)native_bit0(m);else{native_bit1(m);native_byte(m,k^value);native_byte(m,(k^value)>>8);}}
void saved_writepacket(int local){Msg m={{0}};(void)local;pc_usercmd(&m,0x12345678,from_cmd,to_cmd,1);if(active){pc_codec_frame();assert(pc_settings_read(&m)==7);assert(pc_crc()==(selected_schema_crc?selected_schema_crc:pc_schema_crc));pc_info(0,"netfieldchk","old");char expected[40];snprintf(expected,sizeof(expected),"%u",selected_schema_crc?selected_schema_crc:pc_schema_crc);assert(!strcmp(last_info,expected));assert(pc_fieldlist(4,0)==&pc_entity_lists[4]);}else{assert(pc_crc()==42&&pc_fieldlist(4,0)==0);}}
static void setword(U8*p,int offset,U32 value){memcpy(p+offset,&value,4);}static void sethalf(U8*p,int offset,unsigned short value){memcpy(p+offset,&value,2);}
static void test_stats_pump(void){
 static U8 connection[0x358a8];pc_client_connections=connection;active=1;stage=2;join_local=0;
 *(U32*)(client_ui+8)=7;test_now=100;pc_stats_pump(0);assert(resend_calls==1&&!depth);
 pc_stats_pump(0);assert(resend_calls==1);test_now=200;pc_stats_pump(0);assert(resend_calls==2);
 *(U32*)(client_ui+8)=6;test_now=300;pc_stats_pump(0);assert(resend_calls==2);
 *(U32*)(client_ui+8)=7;stage=3;pc_stats_pump(0);assert(resend_calls==2);
 stage=2;active=0;pc_stats_pump(0);assert(resend_calls==2);active=1;pc_stats_pump(1);assert(resend_calls==2);
 pc_client_connections=0;active=stage=0;test_now=0;
}
static void test_serverid_sync(void){
 static U8 connections[0x358a8],clients[0x8c840];pc_client_connections=connections;pc_client_actives=clients;
 active=1;stage=2;join_local=0;*(U32*)(client_ui+8)=9;*(U32*)(connections+0x4340)=318;
 config_id="16";join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==16);
 config_id="32";join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);
 const char*bad[]={"","-1","256","16x","99999"};for(int i=0;i<5;++i){config_id=bad[i];join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);}
 config_id="48";active=0;join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);active=1;stage=3;join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);stage=2;
 *(U32*)(client_ui+8)=6;join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);*(U32*)(client_ui+8)=9;
 *(U32*)(connections+0x4340)=0;join_sync_serverid(0);assert(*(U32*)(clients+0x2abc)==32);
 join_sync_serverid(1);assert(*(U32*)(clients+0x2abc)==32);
 config_id="16";active=1;stage=2;pc_realtime=40000;test_now=2000;
 *(U32*)(connections+0xc)=35000;*(U32*)(clients+0x48)=5;
 int before=timeout_calls;pc_check_timeout(0);
 assert(timeout_calls==before+1&&*(U32*)(connections+0xc)==35000&&*(U32*)(clients+0x48)==5&&pc_realtime==40000);
 pc_client_connections=pc_client_actives=0;active=stage=0;config_id="32";
}
static void test_fragment_return(void){
 U32 storage[32]={0};Adr*a=(Adr*)((U8*)storage+0x10);
 *a=(Adr){0,4976,0x5542,3,4,0x457,0x4443};
 for(int on=0;on<2;++on)for(int result=0;result<2;++result){
  active=on;stage=2;fragment_result=result;assert(pc_nextfragment(storage)==result);
  assert(fragment_scope==on&&!depth);
 }
 active=1;stage=1;fragment_result=1;assert(pc_nextfragment(storage)==1&&!fragment_scope&&!depth);
 stage=2;a->tag=0;assert(pc_nextfragment(storage)==1&&!fragment_scope&&!depth);
 active=stage=0;
}
static void test_packet_observation(void){
 static U8 c[0x358a8];Msg m={{0}};Adr peer={0,4976,0x5542,3,4,0x457,0x4443};
 pc_client_connections=c;active=1;stage=2;join_local=0;simulate_packet=1;
 *(U32*)(c+0xc)=100;pc_realtime=200;test_now=220;
 assert(pc_packet(0,&peer,&m,0,0)==7);assert(*(U32*)(c+0xc)==200);
 assert(packet_calls==1&&packet_ok==1&&packet_clock_updates==1&&packet_ack_after==1&&!depth);
 c[0x2434f]=1;pc_realtime=300;test_now=320;
 pc_packet(0,&peer,&m,0,0);
 assert(*(U32*)(c+0xc)==200&&packet_clock_updates==1&&packet_flags==1&&packet_ack_after==2);
 assert(packet_last_before==200&&packet_last_after==200&&packet_last_wall==320);
 active=0;pc_packet(0,&peer,&m,0,0);assert(packet_calls==2);
 simulate_packet=0;pc_client_connections=0;stage=0;
}
static void test_accepted_liveness(void){
 static U8 c[0x358a8];Msg m={{0}};U8 payload[4]={5,0,0,0};Adr peer={0,4976,0x5542,3,4,0x457,0x4443};
 *(U8**)((U8*)&m+8)=payload;*(U32*)((U8*)&m+0x14)=4;
 pc_client_connections=c;active=1;stage=2;join_local=0;*(U32*)(client_ui+8)=10;
 simulate_packet=simulate_sequence=simulate_ack=1;simulate_result=1;c[0x2434f]=1;
 *(U32*)(c+0xc)=100;*(U32*)(c+0x4340)=*(U32*)(c+0x2435c)=100;pc_realtime=200;
 assert(pc_packet(0,&peer,&m,0,0)==1&&*(U32*)(c+0xc)==200&&c[0x2434f]==1&&packet_liveness_updates==1);
 /* Accepted traffic keeps the real clock current across the captured 10s boundary. */
 for(int i=1;i<=300;++i){pc_realtime=200+i*50;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==pc_realtime&&c[0x2434f]==1);}
 U32 good=*(U32*)(c+0xc),updates=packet_liveness_updates;pc_realtime+=100;
 simulate_result=0;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);simulate_result=1;
 *(U32*)&m=1;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);*(U32*)&m=0;
 simulate_sequence=simulate_ack=0;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);simulate_sequence=simulate_ack=1;
 memset(payload,255,4);pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);payload[0]=5;
 *(U32*)((U8*)&m+0x14)=3;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);*(U32*)((U8*)&m+0x14)=4;
 *(U32*)(client_ui+8)=5;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);*(U32*)(client_ui+8)=10;
 active=0;pc_packet(0,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good);active=1;
 Adr native=peer;native.tag=0;pc_packet(0,&native,&m,0,0);assert(*(U32*)(c+0xc)==good);
 pc_packet(1,&peer,&m,0,0);assert(*(U32*)(c+0xc)==good&&packet_liveness_updates==updates);
 /* With no accepted packets, the timestamp stays old: normal timeout still applies. */
 pc_realtime=good+11000;assert(pc_realtime-*(U32*)(c+0xc)>10000);
 simulate_packet=simulate_sequence=0;simulate_ack=1;simulate_result=7;pc_client_connections=0;active=stage=0;
 puts("PASS: F28 fresh parsed sequenced packets refresh UNC liveness; duplicates, rejects, malformed/OOB/runt, native and other-local traffic do not; timeout and host flag retained");
}
static void test_wire_addresses(void){
 unsigned n=sizeof(wire_callers)/sizeof(*wire_callers),i=0;
 assert(n==113);
 for(U32 p=wire_callers[0][0]-4;p<=wire_callers[n-1][1]+4;p+=4){
  while(i<n&&p>=wire_callers[i][1])++i;
  assert(wire_address(p)==(i<n&&p>=wire_callers[i][0]));
 }
 puts("PASS: binary lookup matches the full wire-address union and all gaps");
}
static void test_scope_owner(void){
 U32 was_active=active,was_stage=stage;active=0;stage=0;
 int a=pc_scope_enter();assert(a&&depth==1&&owner==(void*)1);
 thread_id=(void*)2;assert(!pc_scope_enter());pc_codec_frame();assert(depth==1&&owner==(void*)1);
 thread_id=(void*)1;pc_scope_leave(a);assert(!depth&&!owner);
 a=pc_scope_enter();assert(a);pc_codec_frame();assert(!depth&&!owner);
 thread_id=(void*)2;a=pc_scope_enter();assert(a&&owner==(void*)2);pc_scope_leave(a);assert(!owner);thread_id=(void*)1;
 active=was_active;stage=was_stage;
 puts("PASS: PC codec scope belongs to one thread; another thread's frame reset leaves it, leaving clears it");
}
int main(void){test_scope_owner();test_wire_addresses();test_entity_headers();test_event_wire();test_packet_observation();test_accepted_liveness();{int asked=refusal_frames;pc_check_timeout(0);assert(timeout_calls==1&&refusal_frames==asked+1);}   /* F135: asked on every call */
 /* F130: with an election open the game's timeout routine is not reached; afterwards it is again */
 {int before=timeout_calls;mig_hold=1;pc_check_timeout(0);pc_check_timeout(0);assert(timeout_calls==before);mig_hold=0;pc_check_timeout(0);assert(timeout_calls==before+1);}
 /* F131: the between-frames step is asked every time; a frame that reconnected does not reach the game's timeout routine */
 {int before=timeout_calls,asked=mig_outer_calls;mig_outer=1;pc_check_timeout(0);assert(timeout_calls==before&&mig_outer_calls==asked+1);mig_outer=0;pc_check_timeout(0);assert(timeout_calls==before+1&&mig_outer_calls==asked+2);}
test_fragment_return();test_stats_pump();test_serverid_sync();
 Endpoint e;U8 ip[4];
 assert(endpoint_parse("10.0.0.169:2020",&e)&&e.port==2020);
 assert(endpoint_parse("example.org",&e)&&e.port==4976);
 assert(endpoint_parse("\n example.org:65535\r\n",&e)&&e.port==65535);
 const char*bad[]={"","host:0","host:65536","host:9;quit","127.0.0.1:2 extra","http://host/","host\nquit","a@host","[::1]:4"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i)assert(!endpoint_parse(bad[i],&e));
 assert(endpoint_ipv4("10.0.0.169",ip));assert(!endpoint_ipv4("224.0.0.1",ip));assert(!endpoint_ipv4("999.0.0.1",ip));
 assert(endpoint_url("https://example.org/endpoint.txt")==2&&endpoint_url("http://host/p")==1&&!endpoint_url("file://host"));
 assert(pc_crc()==42&&pc_commonaddr(0,0,0)==1);
 Msg m={{0}};pc_usercmd(&m,0,from_cmd,to_cmd,0);assert(stock_calls==1);
 setword(from_cmd,0,1000);setword(to_cmd,0,1016);setword(to_cmd,4,0x80008000);setword(to_cmd,8,0x1000);
 setword(to_cmd,12,1200);setword(to_cmd,16,65530);setword(to_cmd,20,60);setword(to_cmd,24,3);setword(to_cmd,28,7);setword(to_cmd,32,9);
 to_cmd[36]=127;to_cmd[37]=0x81;to_cmd[38]=99;to_cmd[39]=12;to_cmd[40]=0xf6;
 sethalf(to_cmd,42,111);sethalf(to_cmd,44,222);sethalf(to_cmd,46,333);sethalf(to_cmd,48,444);to_cmd[50]=3;
 sethalf(to_cmd,52,55);to_cmd[54]=6;sethalf(to_cmd,56,7);sethalf(to_cmd,58,8);to_cmd[60]=11;to_cmd[61]=12;to_cmd[62]=13;sethalf(to_cmd,64,2222);
 active=1;stage=2;join_local=0;assert(pc_settings_read(&m)==7&&!depth&&pc_scope_kept==1);pc_writepacket(0);assert(!depth&&pc_scope_kept==3);
 /* Cross-check the emitted command with the PC-layout reader, including
    conditional location, melee and airburst blocks and the mixed byte/bit cursor. */
 HostCmd previous={0},decoded={0};previous.time=1000;
 HostReader reader={packet,size,0,0,0};assert(host_read_pc_command(&reader,0x12345678,&previous,&decoded));
 assert(reader.read==size&&!reader.error&&decoded.time==1016);
 assert(decoded.buttons[0]==0x80008000&&decoded.buttons[1]==0x1000);
 assert(decoded.angles[0]==1200&&decoded.angles[1]==65530&&decoded.angles[2]==60);
 assert(decoded.move[0]==127&&decoded.move[1]==129&&decoded.move[2]==0&&decoded.move[3]==12&&decoded.move[4]==246);
 assert(decoded.last_input==0&&decoded.damage[0]==7&&decoded.damage[1]==8);
 assert(decoded.weapon[0]==3&&decoded.weapon[1]==7&&decoded.weapon[2]==9);
 assert(decoded.location[0]==11&&decoded.location[1]==12&&decoded.location[2]==13);
 assert(decoded.charge_ent==55&&decoded.charge_dist==6&&decoded.airburst==2222);
 for(U32 cut=0;cut<size;++cut){HostReader short_reader={packet,cut,0,0,0};assert(!host_read_pc_command(&short_reader,0x12345678,&previous,&decoded));}
 for(U32 i=0;i<size;++i)printf("%02x",packet[i]);puts("");
 /* A PC baseline can differ from native history after a Wii Remote projection.
    Even when native from/to agree, all projected angle/move values must arrive. */
 extern int test_aim_projection;extern U8 test_aim_wire[68];
 HostReader baseline_reader={packet,size,0,0,0};HostCmd baseline={0};previous.time=1000;
 assert(host_read_pc_command(&baseline_reader,0x12345678,&previous,&baseline));
 memcpy(from_cmd,to_cmd,68);setword(to_cmd,0,1032);memcpy(test_aim_wire,to_cmd,68);
 baseline.angles[0]=321;baseline.angles[1]=654;baseline.move[0]=45;baseline.move[1]=22;
 U8 untouched[68];memcpy(untouched,to_cmd,68);test_aim_projection=1;size=bit=0;pc_writepacket(0);
 HostReader projected_reader={packet,size,0,0,0};HostCmd projected_cmd={0};
 assert(host_read_pc_command(&projected_reader,0x12345678,&baseline,&projected_cmd));
 assert(projected_cmd.angles[0]==1200&&projected_cmd.angles[1]==65530&&projected_cmd.move[0]==127&&projected_cmd.move[1]==129);
 assert(!memcmp(untouched,to_cmd,68)&&projected_reader.read==size);test_aim_projection=0;
 selected_schema_crc=pc_schema_cold_crc;size=bit=0;pc_writepacket(0);
 active=0;assert(pc_crc()==42&&pc_commonaddr(0,0,0)==1);pc_writepacket(0);assert(stock_calls==2);
 extern int test_host_scope;test_host_scope=1;
 assert(pc_crc()==pc_schema_cold_crc);
 pc_info(0,"netfieldchk","old");char host_crc[32];snprintf(host_crc,sizeof(host_crc),"%u",pc_schema_cold_crc);assert(!strcmp(last_info,host_crc));
 /* F127: an ordinary connect carries its challenge alone; the reconnect of a migrated match carries the proof after it; the xuid is noted */
 mig_info[0]=0;pc_info(0,"challenge","-5");assert(!strcmp(mig_info,"challenge=-5;"));
 mig_armed=1;mig_info[0]=0;pc_info(0,"challenge","-5");assert(!strcmp(mig_info,"challenge=-5;uncMigToken=proof-for--5;"));mig_armed=0;
 /* F129: the capability after the challenge on every connect when the switch is on; the proof after it on a reconnect */
 mig_cap=1;mig_info[0]=0;pc_info(0,"challenge","-5");assert(!strcmp(mig_info,"challenge=-5;uncMigCap=2.2.2;"));
 mig_armed=1;mig_info[0]=0;pc_info(0,"challenge","-5");assert(!strcmp(mig_info,"challenge=-5;uncMigCap=2.2.2;uncMigToken=proof-for--5;"));mig_armed=mig_cap=0;
 mig_info[0]=0;pc_info(0,"xuid","9000080000007");assert(!strcmp(mig_info,"xuid=9000080000007;")&&!strcmp(mig_xuid,"9000080000007"));
 test_host_scope=0;assert(pc_crc()==42);
 extern int test_host_party_scope;test_host_party_scope=1;test_host_scope=1;local_handshake_test=1;pc_resend(0);assert(test_host_party_scope==1&&test_host_scope==1);local_handshake_test=0;test_host_party_scope=0;test_host_scope=0;
 puts("parser, scoped codec routing and usercmd fixture passed; host checksum matches captured PC runtime");return 0;
}

void pc_log_force(void){pc_log_write();}void pc_log_frame(void){}
