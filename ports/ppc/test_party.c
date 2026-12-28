#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "party.c"
U32 selected_schema_crc;
void mm_party_ui(U8*p){(void)p;}
volatile U32 active,stage;Adr peer;int join_local;U8 native_lobby[0xb300],prober[0x2000];void*native_prober=prober;
static int scope,stock,fields,reads,ready,host,timeout;static int widths[64],offsets[64];static U32 now;
#include "party_fixture.inc"
int pc_scope_enter(void){++scope;return 1;}void pc_scope_leave(int e){if(e)--scope;}int pc_codec_active(void){return scope;}
void saved_party_frame(void*p,int c,int ms){(void)p;(void)c;(void)ms;assert(scope);}
void saved_party_pump(void*p,int c){assert(p==prober&&c==2&&scope);}
void saved_party_handshake(void*p){(void)p;++stock;}
int saved_party_connect(const U8*s,int m,Adr*a){(void)s;(void)m;(void)a;++stock;return 9;}
int saved_party_register(const U8*s,Adr*a){return saved_party_connect(s,0,a);}
int saved_party_read(U8*b,Msg*m,int c){(void)b;(void)m;(void)c;++stock;return 7;}
int saved_party_write(U8*b,Msg*m){native_bit0(m);for(int i=0;i<43;++i)pc_party_writefield(b,m,native_party_fields+i);return 1;}
int saved_party_delta(U8*f,U8*t,Msg*m){(void)f;(void)t;(void)m;++stock;return 8;}
static int hosting_wire,host_unlock;static U32 sent_flags;
int unc_effective_unlock(void){return host_unlock;}
void saved_party_writefield(U8*b,Msg*m,const PartyField*f){(void)m;assert(fields<64);widths[fields]=f->bits;offsets[fields++]=f->offset;if(f->offset==0x114)sent_flags=get(b,0x114);}
void native_party_readfield(U8*b,Msg*m,const PartyField*f){(void)b;(void)m;assert(reads<44&&f->bits==pc_widths[reads]);++reads;}
static int bit_mode,bit_calls;
int native_readbit(Msg*m){(void)m;++bit_calls;return bit_calls==1?bit_mode:1;}
int native_readbits(Msg*m,int n){(void)m;assert(reads==16&&n==2);++reads;return 0;}
void native_bits(Msg*m,int v,int n){(void)m;assert(v==0&&n==2);widths[fields]=n;offsets[fields++]=-1;}
void native_bit0(Msg*m){(void)m;}void native_bit1(Msg*m){(void)m;}
static U8 connection_storage[0x358a8];U8 *pc_client_connections=connection_storage;
static U8 wire[512];static int wire_n;
void native_byte(Msg*m,int v){wire[wire_n++]=(U8)v;set(m,0x14,wire_n);}
void native_long(Msg*m,int v){for(int i=0;i<4;++i)native_byte(m,(U32)v>>(8*i));}
void native_short(Msg*m,int v){native_byte(m,v);native_byte(m,v>>8);}
void party_int64(Msg*m,unsigned long long v){for(int i=0;i<8;++i)native_byte(m,v>>(8*i));}
void party_string(Msg*m,const char*s){do{native_byte(m,*s);}while(*s++);}
void MSG_Init(Msg*m,void*b,int n){(void)b;(void)n;memset(m,0,sizeof(*m));wire_n=0;}
unsigned long long party_xuid(int c){assert(c==0);return 0x123456789abcdef0ULL;}
int client_controller(int c){return c;}int client_network(int c){return c;}
void party_oob(int c,const Adr*a,const void*b,int n){(void)b;assert(c==0&&a==&peer&&n==wire_n);assert(!memcmp(wire,"2joinParty",11));assert(wire[11]==0x2b&&wire[12]==8&&wire[13]==0&&wire[14]==0);}
void native_cl_connect(int c,void*s){assert(c==0&&get(s,0x40)==18&&((U8*)s)[0x3b]=='T'&&((U8*)s)[0x3c]=='6');Adr a;assert(pc_party_address(&a,s)&&a.ip==peer.ip&&a.port==peer.port);}
void native_party_stop(void*p,int x){(void)x;assert(p==native_lobby);ready=0;}
void native_prober_stop(void*p){assert(p==prober);}
int native_party_in(void*p){assert(p==native_lobby);return ready;}int native_party_host(void*p){assert(p==native_lobby);return host;}
int native_party_flags(void*p,int c){(void)p;(void)c;return 0xff;}
U32 Sys_Milliseconds(void){return now;}void pc_log_write(void){}static int forced;void pc_log_force(void){++forced;}
void Dvar_SetFromStringByName(const char*k,const char*v){(void)k;(void)v;}void OSReport(const char*s,...){(void)s;}
static int transition_guard;void saved_party_game(int c,const void*s,const Adr*a,int x,int y,const char*m,const char*g){(void)c;(void)s;(void)a;(void)x;(void)y;(void)m;(void)g;if(active&&pc_party_enabled&&a&&a->ip==peer.ip&&a->port==peer.port)assert(transition_guard&&a->type==3&&a->tag==0x5542&&a->tag2==0x4443);++stock;}
void dc_party_game_started(void){stage=2;transition_guard=1;}void dc_party_game_finished(void){assert(transition_guard);transition_guard=0;}
int party_game_mode(int m){assert(m==1);return 0;}void party_set_game_mode(int m,int v){assert(m==1);(void)v;}
int party_xuid_local(unsigned long long x){return x==1;}
int saved_party_rebuild(U8*p,int i){(void)p;(void)i;return 13;}int party_registered(void*p,int i){(void)p;(void)i;return 0;}void party_update_address(void*p,int i,const Adr*a){(void)p;(void)i;(void)a;}
int saved_party_connection_status(const Adr*a){(void)a;return 3;}
static int setup_qport;
void saved_netchan_setup(int src,void*channel,const Adr*a,int q,void*f,int fs,void*b,int bs){(void)src;(void)a;(void)f;(void)fs;(void)b;(void)bs;setup_qport=q;set(channel,0x24,(U32)q);}
static void test_channel_setup(void){
 active=1;stage=2;join_local=0;join_qport=65;peer=(Adr){0x0a0000a1,4976,0x5542,3,4,0,0x4443};
 U8*ch=connection_storage+0x24350;
 pc_netchan_setup(0,ch,&peer,-23296,0,0,0,0);assert(setup_qport==65&&get(ch,0x24)==65);
 active=0;pc_netchan_setup(0,ch,&peer,123,0,0,0,0);assert(setup_qport==123);
 active=1;stage=3;pc_netchan_setup(0,ch,&peer,124,0,0,0,0);assert(setup_qport==124);
 stage=2;Adr other=peer;other.port++;pc_netchan_setup(0,ch,&other,125,0,0,0,0);assert(setup_qport==125);
 U8 unrelated[64]={0};pc_netchan_setup(0,unrelated,&peer,126,0,0,0,0);assert(setup_qport==126);
 active=0;stage=0;join_qport=0;
}
static void test_host_source(void){
 Adr a={0},source={0};U8 session[64]={0};
 source.ip=0x0a0000a1;source.port=4976;source.type=3;source.tag=0x5542;source.tag2=0x4443;source.netid=4;
 peer=source;active=1;pc_party_enabled=1;scope=1;
 int before=stock;assert(pc_party_host_register(session,&a,&source)==1);assert(!memcmp(&a,&source,sizeof(a))&&stock==before);
 source.port++;assert(pc_party_host_register(session,&a,&source)==9);source.port--;
 source.tag=0;assert(pc_party_host_register(session,&a,&source)==9);source.tag=0x5542;
 scope=0;assert(pc_party_host_register(session,&a,&source)==9);scope=1;
 active=0;assert(pc_party_host_register(session,&a,&source)==9);active=1;pc_party_enabled=0;
 assert(pc_party_host_register(session,&a,&source)==9);scope=0;active=0;stock=0;
}
static int map_missing;int mm_map_available(const char*m){return !map_missing;}
int main(void){test_channel_setup();test_host_source();
 Msg m={{0}};U8 member[320]={0};Adr a;U8 session[80]={0};
 assert(pc_party_read(member,&m,0)==7);assert(pc_party_delta(member,member,&m)==8);assert(pc_party_connect(session,0,&a)==9);
 active=1;peer=(Adr){0x0a0000a1,4980,0x5542,3,4,0x457,0x4443};pc_party_start();assert(pc_party_enabled&&!scope);ndir(session+8);
 assert(pc_party_connect(session,0,&a)==1&&a.port==4980&&a.ip==peer.ip&&a.tag==0x5542);
 assert(pc_party_connection_status(&a)==2);a.tag=0;assert(pc_party_connection_status(&a)==3);a=peer;++a.port;assert(pc_party_connection_status(&a)==3);a=peer;++a.ip;assert(pc_party_connection_status(&a)==3);
 pc_party_enabled=0;assert(pc_party_connection_status(&peer)==3);pc_party_enabled=1;

 session[8+10]=0;assert(pc_party_address(&a,session+8)&&a.tag==0);session[8+4]=2;assert(!pc_party_address(&a,session+8));
 pc_party_handshake(prober);assert(!scope);
 for(int variant=0;variant<3;++variant){
  selected_schema_crc=variant==0?pc_schema_crc:variant==1?pc_schema_cold_crc:123u;
  pc_party_handshake(prober);assert(!scope);
  U32 expected=variant==0?pc_schema_crc:pc_schema_cold_crc;
  for(int i=0;i<4;++i)assert(wire[15+i]==(U8)(expected>>(i*8)));
 }
 selected_schema_crc=0;pc_party_pump(prober,2);pc_party_frame(native_lobby,0,16);assert(!scope);
 scope=1;set(native_lobby,0x9408,0);U8*hostmember=native_lobby+0x208;
 hosting_wire=host_unlock=1;set(hostmember,0x114,0x42);
 pc_party_writefield(hostmember,&m,native_party_fields+30);assert(sent_flags==0xc2&&get(hostmember,0x114)==0x42);
 pc_party_writefield(member,&m,native_party_fields+30);assert(!sent_flags);
 host_unlock=0;set(hostmember,0x114,0xc2);
 pc_party_writefield(hostmember,&m,native_party_fields+30);assert(sent_flags==0x42&&get(hostmember,0x114)==0xc2);
 fields=hosting_wire=0;
 *(Adr*)(hostmember+0x94)=(Adr){peer.ip,2020,0,4,4,0x457,0};
 assert(!pc_party_member_local(2,hostmember,native_lobby));assert(((Adr*)(hostmember+0x94))->port==4980&&((Adr*)(hostmember+0x94))->type==3);
 Adr newaddr=peer;newaddr.type=4;assert(pc_party_newaddr_time(&newaddr)==now&&newaddr.type==3);
 assert(pc_party_flags(0,0)==(0xff&~0x2e));assert(pc_party_delta(member,member,&m)==1&&fields==44);
 for(int i=0;i<44;++i)assert(widths[i]==pc_widths[i]);assert(offsets[16]==-1);
 bit_calls=reads=0;assert(pc_party_read(member,&m,0)==1&&reads==44&&get(member,0x58)==~0u);
 bit_mode=1;bit_calls=reads=0;pc_party_read(member,&m,1);assert(reads==44&&bit_calls==45);scope=0;
 assert(pc_party_flags(0,0)==0xff);assert(pc_party_tick()==0);ready=1;assert(pc_party_tick()==1);
 Adr go=peer;go.type=4;go.tag=0;go.tag2=0;map_missing=1;stage=3;int before_missing=stock;pc_party_game(0,0,&go,0,0,"mp_missing","tdm");assert(stage==3&&stock==before_missing&&!transition_guard);map_missing=0;pc_party_game(0,0,&go,0,0,"mp_nuketown_2020","tdm");assert(stage==2);U32 first_qport=get(connection_storage,0);assert(first_qport&&first_qport<=32767&&get(connection_storage,0x24374)==first_qport&&!transition_guard);pc_party_game(0,0,&peer,0,0,"mp_nuketown_2020","tdm");assert(get(connection_storage,0)!=first_qport);active=0;U32 q=get(connection_storage,0);pc_party_game(0,0,&peer,0,0,"mp_nuketown_2020","tdm");assert(get(connection_storage,0)==q);active=1;ready=0;set(native_lobby,0x9518,1);assert(pc_party_tick()==1);set(native_lobby,0x9518,0);assert(pc_party_tick()==-1);pc_party_cancel();assert(!pc_party_enabled);
 join_qport=32767;active=1;stage=2;join_local=0;
 pc_party_game(0,0,&peer,0,0,"mp_nuketown_2020","tdm");
 assert(join_qport>0&&join_qport<=32767);
 /* Party milestones save the log at once; a missing prober is skipped on cancel. */
 pc_party_enabled=1;reported=~0u;forced=0;pc_party_tick();assert(forced>=1);
 native_prober=0;pc_party_enabled=1;pc_party_cancel();assert(!pc_party_enabled);native_prober=prober;
 /* F87: a refused join ends at once with its reason: state 16, the reason at +0x1f58 (full is @EXE_SERVERISFULL). */
 {U32 saved=get(prober,0x1db8);memset(native_lobby+0x9510,0,12);
  pc_party_enabled=1;joined=0;refused=0;started=Sys_Milliseconds();set(prober,0x1db8,16);strcpy((char*)prober+0x1f58,"@EXE_SERVERISFULL");
  assert(pc_party_tick()==-1&&pc_party_refused()==1);
  joined=0;refused=0;strcpy((char*)prober+0x1f58,"@XBOXLIVE_WRONGNETCODE");assert(pc_party_tick()==-1&&pc_party_refused()==2);
  joined=0;refused=0;strcpy((char*)prober+0x1f58,"@EXE_SERVERISFULLX");assert(pc_party_tick()==-1&&pc_party_refused()==2);
  /* Still handshaking (another state) is not a refusal. */
  joined=0;refused=0;started=Sys_Milliseconds();set(prober,0x1db8,3);assert(pc_party_tick()==0&&!pc_party_refused());
  set(prober,0x1db8,saved);pc_party_enabled=0;}
 /* F131: after a migration the party follows the member with the successor's XUID, whatever alias of its address the old party
    listed; a member that is not present, or two with that XUID, change nothing */
 {const unsigned long long successor=0x03e5dbe0dc23dde3ULL;
  U8*third=native_lobby+0x208+3*0x140;U8*other=native_lobby+0x208+4*0x140;
  Adr old=peer;U32 was_active=active,was_enabled=pc_party_enabled;
  active=1;pc_party_enabled=1;set(native_lobby,0x9408,0);memset(native_lobby,0,16);memset(native_lobby+0x9398,0,0x60);
  for(int i=0;i<18;++i)native_lobby[0x208+i*0x140]=0;
  peer.ip=0x0a000006;peer.port=4977;
  U8 target[37];ndir(target);memcpy(other+0xa8,target,sizeof(target));
  other[0]=3;set(other,0x30,(U32)(successor>>32));set(other,0x34,(U32)successor+1);
  set(third,0x30,(U32)(successor>>32));set(third,0x34,(U32)successor);
  assert(!pc_party_migrate_to(0)&&!pc_party_migrate_to(successor)&&get(native_lobby,0x9408)==0);
  third[0]=2;set(other,0x34,(U32)successor);
  assert(!pc_party_migrate_to(successor)&&get(native_lobby,0x9408)==0);
  set(other,0x34,(U32)successor+1);
  pc_party_enabled=0;assert(!pc_party_migrate_to(successor));pc_party_enabled=1;
  active=0;assert(!pc_party_migrate_to(successor));active=1;
  for(int alias=0;alias<2;++alias){
   memcpy(third+0xa8,target,sizeof(target));
   third[0xa8+5]=(U8)(alias?198:127);third[0xa8+6]=(U8)(alias?51:0);
   third[0xa8+7]=(U8)(alias?100:0);third[0xa8+8]=1;
   assert(pc_party_migrate_to(successor)&&get(native_lobby,0x9408)==3);
   assert(!memcmp(third+0x94,&peer,sizeof(Adr))&&!memcmp(native_lobby+0x9398,&peer,sizeof(Adr)));
   assert(!memcmp(third+0xa8,target,sizeof(target))&&!memcmp(native_lobby+0x9398+0x1c,target,sizeof(target)));
  }
  memset(third,0,0x140);memset(other,0,0x140);memset(native_lobby+0x9398,0,0x60);set(native_lobby,0x9408,0);
  peer=old;active=was_active;pc_party_enabled=was_enabled;}
 /* F132: after CL_Migrate the connection gets the join's qport back, in both places the join put it; only in a match of the
    joined player, and only when the join had one */
 {U32 was_active=active,was_stage=stage,was_qport=join_qport;int was_local=join_local;
  memset(connection_storage,0,sizeof(connection_storage));set(connection_storage,0,13707);
  active=1;stage=2;join_local=0;join_qport=0;pc_migrate_qport();assert(get(connection_storage,0)==13707);
  join_qport=27607;stage=3;pc_migrate_qport();assert(get(connection_storage,0)==13707);stage=2;
  active=0;pc_migrate_qport();assert(get(connection_storage,0)==13707);active=1;
  join_local=4;pc_migrate_qport();assert(get(connection_storage,0)==13707);join_local=-1;pc_migrate_qport();assert(get(connection_storage,0)==13707);join_local=0;
  pc_migrate_qport();assert(get(connection_storage,0)==27607&&get(connection_storage,0x24374)==27607);
  active=was_active;stage=was_stage;join_local=was_local;join_qport=was_qport;memset(connection_storage,0,sizeof(connection_storage));}
 puts("PASS: PC party full/delta 44-field shapes, native offsets, 12-bit map flags, NDIR endian/tag scope, 2091 join, native passthrough, scoped frame/pump ABI, join/go/leave lifecycle; F87 a refused join ends at once, full told apart");
}


int host_party_enabled(void){return 0;}
int host_party_scope(void){return hosting_wire;}
int host_party_enter(void){return 0;}
void host_party_leave(int e){(void)e;}
int host_party_decode(Adr*a,const U8*b){(void)a;(void)b;return 0;}
void host_party_ndir(U8*b,const Adr*a){(void)b;(void)a;}
U32 host_lan_ip(void){return 0;}

int host_party_frame_enter(void){return 0;}
