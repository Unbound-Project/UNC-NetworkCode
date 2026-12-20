static int party_test;
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "host_runtime.c"
void unc_award_host_frame(void){assert(!host_scope());}
#include "host_command_adapter.c"
volatile U32 active,session_modes;
static int thread=1,running,packet_calls,gamestate_calls,snapshot_calls,command_calls,settings_calls,raw_calls,lan_calls,pc_seen,conversion_ok=1;
static char option[2]="0";
static int thread_reads,wire_reports;static U32 now;
void*OSGetCurrentThread(void){++thread_reads;return (void*)(__UINTPTR_TYPE__)thread;}
int is_server_running(void){return running;}
void*Dvar_FindVar(const char*k){assert(!strcmp(k,"ub_unc_host"));return option;}
const char*Dvar_GetString(const void*d){return d;}
void Dvar_SetFromStringByName(const char*k,const char*v){(void)v;if(!strcmp(k,"ub_host_wire_qport")||!strcmp(k,"ub_host_wire_size")||!strcmp(k,"ub_host_packet_read")||!strcmp(k,"ub_host_packet_overflow"))++wire_reports;}
void OSReport(const char*f,...){(void)f;}
static int exercise,hit,accept,executions,drops;static U32 mock_client[32];
void saved_host_packet(const HostAdr*a,HostMsg*m){(void)a;(void)m;++packet_calls;pc_seen=host_scope();
 if(exercise){U8*c=probe_find(a,31205);if(!c)return;if(!probe_channel(mock_client,m))return;
 assert(probe_sid(m)==42&&probe_ack(m)==123&&probe_rel(m)==123);probe_execute(c,m);}
}
void saved_host_gamestate(U8*c){(void)c;++gamestate_calls;pc_seen=host_scope();}
void saved_host_snapshot(U8*c,HostMsg*m,int a,int b){(void)c;(void)m;(void)a;(void)b;++snapshot_calls;pc_seen=host_scope();}
void saved_host_command(HostMsg*m,int k,const U8*a,U8*b){(void)m;(void)k;(void)a;(void)b;++command_calls;}
const char*saved_host_info_value(const char*i,const char*k){(void)k;return i;}
void saved_host_settings(HostMsg*m){(void)m;++settings_calls;}
const U8 native_gametype_buffer[3072]={0};
int host_settings_convert(const U8*a,U8*b,U8*c){(void)c;assert(a==native_gametype_buffer);b[0]=55;return conversion_ok?48:0;}
int saved_compress(const U8*a,int n,U8*b,int cap){assert(n==48&&cap==3072&&a[0]==55);b[0]=99;return 1;}
void native_short(HostMsg*m,int n){assert(n==1);((U32*)m)[5]+=2;}
void native_data(HostMsg*m,const void*p,int n){assert(n==1&&*(const U8*)p==99);((U32*)m)[5]++;}
int saved_host_rawudp(void){++raw_calls;return 0;}
int saved_host_lan_checksum(int slot,unsigned long long*out){(void)slot;*out=123;++lan_calls;return 0;}
static int frame_result;
int saved_host_frame(int a,int b){assert(a==2&&b==50);assert(!host_scope());return frame_result;}
static int startup_logs;
U32 Sys_Milliseconds(void){return now;}void pc_log_write(void){++startup_logs;}
static int ensures,urgent_logs;void host_stats_ensure(U8*c){assert(c);++ensures;}void pc_log_urgent(void){++urgent_logs;}   /* F111 */
void saved_host_begin(U8*c,HostMsg*m,U8*b,int z){(void)c;(void)m;(void)b;(void)z;}
void saved_host_end(U8*c,HostMsg*m){(void)c;(void)m;}
static int host_sends;void saved_host_send(HostMsg*m,U8*c,int z){(void)c;(void)m;(void)z;++host_sends;}
void saved_host_snapshot_job(void*p){(void)p;}
int main(void){
 assert(!host_scope()&&thread_reads==0);
 HostAdr remote={1,4976,0x5548,3,0,0x457,0x4f53},native=remote,loop={0};native.tag=0;loop.type=2;
 HostMsg m={0};U8 client[96]={0};memcpy(client+0x28,&remote,sizeof(remote));
 for(int request=0;request<2;++request)for(int run=0;run<2;++run)for(int join=0;join<2;++join)for(U32 mode=0;mode<32;++mode){
  option[0]=(char)('0'+request);running=run;active=join;session_modes=mode;host_frame();
  assert(host_enabled()==(request&&run&&!join&&(mode&2)&&!(mode&4)));
 }
 option[0]='0';host_frame();host_packet(&native,&m);assert(packet_calls==1&&!pc_seen);host_packet(&remote,&m);assert(packet_calls==1);
 option[0]='1';running=1;active=0;session_modes=2;host_frame();assert(host_enabled());assert(startup_logs>0&&host_packets==0);
 host_packet(&remote,&m);assert(packet_calls==2&&pc_seen&&!host_scope());host_packet(&native,&m);assert(packet_calls==2);
 host_packet(&loop,&m);assert(packet_calls==3&&!pc_seen);
 host_gamestate(client);assert(gamestate_calls==1&&pc_seen&&!host_scope()&&ensures==1);
 {U8 local[96]={0};host_gamestate(local);assert(gamestate_calls==2&&ensures==1);}        /* F111: a native client's stats are the game's own business */
host_snapshot(client,&m,0,0);assert(snapshot_calls==1&&pc_seen&&!host_scope());
 int e=enter();assert(e&&host_scope());thread=2;assert(!host_scope());int worker=enter();assert(worker&&host_scope());host_scope_leave(worker);assert(!host_scope());thread=1;assert(host_scope());
 assert(!strcmp(host_info_value("2091","protocol"),"2079"));assert(!strcmp(host_info_value("2092","protocol"),"2092"));
 assert(!strcmp(host_info_value("2091","other"),"2091"));assert(host_rawudp()==0&&raw_calls==0);party_test=1;assert(host_rawudp()==0);party_test=0;
 unsigned long long checksum=1;assert(host_lan_checksum(0,&checksum)&&!checksum&&!lan_calls);
 host_settings(&m);assert(host_settings_sent==1&&((U32*)&m)[5]==3);conversion_ok=0;host_settings(&m);assert(((U32*)&m)[0]);
 host_scope_leave(e);assert(!host_scope());assert(!host_rawudp()&&raw_calls==1);party_test=1;assert(host_rawudp()==1);party_test=0;assert(!host_lan_checksum(0,&checksum)&&checksum==123&&lan_calls==1);
 host_settings(&m);assert(settings_calls==1);
 HostCmd input={0},roundtrip;input.time=1234;input.angles[0]=65535;input.angles[1]=32768;input.buttons[0]=0x80000000;input.last_input=0xbeef;input.weapon[0]=35;input.move[2]=254;input.damage[0]=0xffff;
 U8 bytes[68];host_command_to_cafe(&input,bytes);assert(bytes[42]==255&&bytes[43]==255&&bytes[44]==128&&!bytes[45]&&bytes[50]==2&&bytes[51]==0xa7);
 host_command_from_cafe(bytes,&roundtrip);assert(roundtrip.time==input.time&&roundtrip.angles[1]==32768&&roundtrip.buttons[0]==input.buttons[0]&&roundtrip.weapon[0]==35&&roundtrip.move[2]==254&&roundtrip.damage[0]==65535);
 for(int enabled_test=0;enabled_test<2;++enabled_test){
  option[0]=(char)('0'+enabled_test);host_frame();
  const int values[]={0,1,16,50,100,250,-1};
  for(unsigned i=0;i<sizeof(values)/sizeof(*values);++i){frame_result=values[i];int scope=enter();assert(scope);assert(host_server_frame(2,50)==frame_result);assert(!host_scope());}
 }
 option[0]='1';session_modes=2;active=0;running=1;host_frame();exercise=1;
 U8 data[17]={1,0,0,0,0xe5,0x79};memset(&m,0,sizeof(m));*(U8**)(m.bytes+8)=data;((U32*)&m)[5]=17;
 host_packet(&remote,&m);assert(records[0].lookup==0&&records[0].channel==~0u&&records[0].raw_qport==31205);
 hit=1;host_packet(&remote,&m);assert(records[1].lookup==1&&records[1].channel==0&&records[1].ack==~0u);
 accept=1;host_packet(&remote,&m);assert(records[2].channel==1&&records[2].execute&&records[2].ack==123&&records[2].reliable==123&&executions==1);
 for(int i=0;i<12;++i)host_packet(&remote,&m);assert(probe_slots==8&&executions==13);
 int before=wire_reports;
 for(int i=0;i<60;++i){now+=16;host_packet(&remote,&m);}
 assert(wire_reports==before);
 now=1000;host_packet(&remote,&m);assert(wire_reports==before+4);
 ((U32*)&m)[0]=1;host_packet(&remote,&m);assert(wire_reports==before+8);
 host_packet(&remote,&m);assert(wire_reports==before+8);
 ((U32*)&m)[0]=0;host_packet(&remote,&m);assert(wire_reports==before+12);
 U8 marker[39];memset(marker,0xa5,sizeof(marker));
 assert(host_netadr_common(&remote,marker+1,37,0)==1&&!memcmp(marker+1,"NDIR",4));
 for(int i=5;i<=37;++i)assert(!marker[i]);assert(marker[0]==0xa5&&marker[38]==0xa5);
 assert(host_netadr_common(&loop,marker,37,0)==7&&host_netadr_common(&remote,marker,36,0)==7);
 assert(host_netadr_common(&remote,marker,37,client)==7);
 option[0]='0';host_frame();assert(host_netadr_common(&remote,marker,37,0)==7);
 option[0]='1';host_frame();
 /* F111: the first drop is recorded whatever it is; after it a player's own leaving is not, a kick always is, at once */
 {int logs=startup_logs;
  probe_drop(client,"EXE_DISCONNECTED",1);assert(drops==1&&startup_logs==logs+1&&!urgent_logs);
  probe_drop(client,"EXE_DISCONNECTED",1);assert(drops==2&&startup_logs==logs+1&&!urgent_logs);
  probe_drop(client,"EXE_TEST",1);assert(drops==3&&startup_logs==logs+1&&urgent_logs==1);
  probe_drop(client,"EXE_NEEDSTATS",1);assert(drops==4&&urgent_logs==2);
  U8 local[96]={0};probe_drop(local,"EXE_TEST",1);assert(drops==5&&urgent_logs==2);}
 /* Every scope slot taken: the refused snapshot begin leaves an empty, overflowed message, and it is not sent. */
 {U32 was=enabled;enabled=1;void*owners[8];for(int i=0;i<8;++i){owners[i]=scopes[i].owner;scopes[i].owner=(void*)(__UINTPTR_TYPE__)(0x1000+i);}
  U8 c[0x40]={0};HostAdr r={0x0a0000a1,4980,0x5548,3,0,0x457,0x4f53};memcpy(c+0x28,&r,sizeof(r));HostMsg m;memset(&m,0xa5,sizeof(m));
  host_begin_snapshot(c,&m,0,0);U32*w=(U32*)&m;assert(w[0]==1);for(int i=1;i<9;++i)assert(!w[i]);
  for(int i=0;i<8;++i)scopes[i].owner=owners[i];int sends=host_sends;host_send_message(&m,c,0);assert(host_sends==sends&&!host_scope());enabled=was;}
 puts("PASS: exact SV_Frame return forwarding, scope cleanup, 256 mode combinations, native/loopback separation and PC conversion scope");
}

void aim_command(U32 k,U32 l,const U8*p){(void)k;(void)l;(void)p;}

int host_party_enabled(void){return 0;}
int host_party_scope(void){return party_test;}
int host_party_enter(void){return 0;}
void host_party_leave(int e){(void)e;}

U32 host_party_pause(void){return 0;}
void host_party_resume(U32 n){(void)n;}
U32 pc_crc(void){return 42;}
int native_session_zm(void){return 0;}

int host_party_frame_enter(void){return 0;}

U8* native_find_client(const HostAdr*a,int q){(void)a;assert(q==31205);return hit?(U8*)mock_client:0;}
int pc_netchan(void*c,void*m){(void)c;(void)m;return accept;}
int probe_native_byte(HostMsg*m){(void)m;return 42;}
int probe_native_long(HostMsg*m){(void)m;return 123;}
void probe_native_execute(U8*c,HostMsg*m){(void)c;(void)m;++executions;}

U32 pc_codec_preferred;U32 pc_biglong(U32 v){return v;}
void saved_probe_drop(U8*c,const char*r,int notify){assert(c&&r&&notify==1);++drops;}

int native_netadr_common(const HostAdr*a,U8*out,U32 size,void*security){(void)a;(void)out;(void)size;(void)security;return 7;}
