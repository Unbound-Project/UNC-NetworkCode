#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "voice.c"
#include "voice_wire.c"
#include "test_cafe_reader.h"
volatile U32 active,stage;HostAdr peer;int join_local;U8 *host_clients;
U8 voice_capture[4*0xa30];
static U8 session[0x800],clients[18*0x4e100];
static int hosting,hostslot=0,me=1,stockroutes,stocksend,stockwrite,packets,tests,wire_calls;
static U32 now=1000,eligibility=0x3ffff;static HostAdr wire_to;static U8 wire[1264];static int wiresize;
void*voice_session(void){return session;}int voice_host(void*s){assert(s==session);return hostslot;}
int client_controller(int l){return l;}int client_network(int l){return l;}
int party_registered(void*s,int i){return ((U8*)s)[0x68+i*0x58];}
int voice_should_send(void*s,int l,int i){(void)s;(void)l;return (eligibility>>i)&1;}
int host_enabled(void){return hosting;}int host_remote(const HostAdr*a){return a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53;}
void saved_voice_routes(void*s,int l,int i,U32*o){(void)s;(void)l;(void)i;++stockroutes;o[0]=123;}
void saved_voice_write(int l){(void)l;++stockwrite;}
int saved_voice_send(void*s,int l,int src,int i,HostMsg*m,int t){(void)s;(void)l;(void)src;(void)i;(void)m;(void)t;++stocksend;return 7;}
int dc_send(int from,int n,const void*p,const HostAdr*a){assert(from==0);wire_to=*a;wiresize=n;memcpy(wire,p,n);++wire_calls;return 1;}
U32 Sys_Milliseconds(void){return now;}void Dvar_SetFromStringByName(const char*k,const char*v){(void)k;(void)v;}
void*Dvar_FindVar(const char*k){(void)k;return (void*)1;}int Dvar_GetInt(const void*p){(void)p;return 18;}void pc_log_write(void){}
void MSG_Init(HostMsg*m,U8*p,int n){memset(m,0,sizeof(*m));memcpy(m->bytes+8,&p,sizeof(p));*(U32*)(m->bytes+0x10)=n;}
static U32 last_clock;
void native_voice_packet(int l,HostMsg*m){
 assert(l==0);CafeReader r=cafe_reader(m);
 assert(r.split_size==0&&r.readcount==2&&r.bit==0);
 int speaker=cafe_byte(&r);assert(speaker>=0&&speaker<18);U8 mask[4];cafe_data(&r,mask,4);
 int count=cafe_byte(&r);assert(count==1);
 int len=cafe_byte(&r);assert(len==8);U8 frame[254];frame[0]=len;cafe_data(&r,frame+1,len-1);
 assert(!r.null_access&&!r.overflow&&r.readcount==r.size);
 last_clock=(U32)frame[1]<<24|(U32)frame[2]<<16|(U32)frame[3]<<8|frame[4];
 assert(frame[5]==0x11&&frame[6]==0x22&&frame[7]==0x33);++packets;
}
void native_voice_test(int l,HostMsg*m){
 assert(l==0);CafeReader r=cafe_reader(m);assert(r.split_size==0&&r.readcount==3&&r.bit==0);
 int slot=cafe_byte(&r);assert(slot>=0&&slot<18&&!r.null_access&&!r.overflow&&r.readcount==r.size);++tests;
}
static void user(int i){U8*u=session+0x68+i*0x58;u[0]=u[1]=1;*(U32*)(u+8)=42;*(U32*)(u+12)=i+1;}
static void setup_msg(HostMsg*m,U8*p,int n){MSG_Init(m,p,n);*(U32*)(m->bytes+0x14)=n;}
static void remote(int i,unsigned short port){U8*c=clients+i*0x4e100;*(U32*)c=5;*(HostAdr*)(c+0x28)=(HostAdr){0x0a0000a1,port,0x5548,3,0,0x457,0x4f53};}
int main(void){
 test_cafe_reader_regression();
 U8 pc[]={ 'v',0,0,2,0,0,0,1,3,0x11,0x22,0x33 },native[1440],out[1440];U32 clock=0;
 assert(voice_convert(native,sizeof(native),pc,sizeof(pc),1,&clock)==16&&clock==20);
 assert(native[3]==0&&native[4]==0&&native[5]==0&&native[6]==2);
 assert(native[8]==8&&native[12]==20&&!memcmp(native+13,pc+9,3));
 assert(voice_convert(out,sizeof(out),native,16,0,&clock)==12&&!memcmp(pc,out,12));
 /* All malformed prefixes/lengths and capacity failures are transactional. */
 for(U32 n=0;n<sizeof(pc);++n){memset(out,0xa5,sizeof(out));U32 old=clock;assert(voice_convert(out,sizeof(out),pc,n,1,&clock)<0&&clock==old&&out[0]==0xa5);}
 assert(voice_convert(out,15,pc,12,1,&clock)<0);
 U8 bad[300];memcpy(bad,pc,12);bad[7]=0;assert(voice_convert(out,1440,bad,12,1,&clock)<0);
 bad[7]=41;assert(voice_convert(out,1440,bad,12,1,&clock)<0);
 bad[7]=1;bad[6]=1;assert(voice_convert(out,1440,bad,12,1,&clock)<0);
 memcpy(bad,pc,8);bad[8]=249;memset(bad+9,0x3c,249);assert(voice_convert(out,1440,bad,258,1,&clock)==262&&out[8]==254);
 bad[8]=250;assert(voice_convert(out,1440,bad,259,1,&clock)<0);
 U8 forty[88];memcpy(forty,pc,8);forty[7]=40;for(int i=0;i<40;++i){forty[8+i*2]=1;forty[9+i*2]=0x55;}
 clock=0;assert(voice_convert(out,1440,forty,88,1,&clock)==248&&clock==800);
 clock=0xfffffff0u;assert(voice_convert(out,1440,pc,12,1,&clock)==16&&clock==4);
 user(0);user(1);user(2);host_clients=clients;remote(1,1973);remote(2,4980);
 peer=(HostAdr){0x0a0000a1,4980,0x5542,3,4,0x457,0x4443};
 U32 route[18]={0};HostMsg m;clock=0;voice_convert(native,1440,pc,12,1,&clock);setup_msg(&m,native,16);
 /* Native online and System Link: exact original calls, no adapter traffic. */
 pc_voice_routes(session,0,1,route);assert(stockroutes==1&&route[0]==123);
 assert(pc_voice_send(session,0,0,0,&m,0)==7&&stocksend==1&&wire_calls==0);
 pc_voice_write(0);assert(stockwrite==1);
 U8 incoming[16]={255,255,255,255};memcpy(incoming+4,pc,12);assert(!pc_voice_receive(&peer,incoming,16));
 active=1;stage=3;pc_voice_frame();eligibility=5; /* Exact F35 hardware failure: joined lobby, stage 3. */
 pc_voice_routes(session,0,1,route);assert(route[0]==5&&route[1]==0&&route[2]==0);
 /* Real destination port, correct client network ID, timestamp stripped. */
 assert(pc_voice_send(session,0,0,0,&m,0));assert(wire_to.port==4980&&wire_to.netid==0&&wiresize==16&&!memcmp(wire+4,pc,12));
 assert(!pc_voice_send(session,0,0,2,&m,0));
 assert(pc_voice_receive(&peer,incoming,16));pc_voice_frame();assert(packets==1&&last_clock==20);
 now+=20;assert(pc_voice_receive(&peer,incoming,16));pc_voice_frame();assert(packets==2&&last_clock==40);
 now+=1000;assert(pc_voice_receive(&peer,incoming,16));pc_voice_frame();assert(last_clock==1060);
 HostAdr spoof=peer;spoof.port=4976;assert(pc_voice_receive(&spoof,incoming,16));pc_voice_frame();assert(packets==3);
 /* Every other speaker has an independent timestamp stream. */
 incoming[6]=2;assert(pc_voice_receive(&peer,incoming,16));pc_voice_frame();assert(packets==4&&last_clock==20);
 U8 vt[]={255,255,255,255,'v','t',0,0};assert(pc_voice_receive(&peer,vt,8));pc_voice_frame();assert(tests==1);
 stage=2;pc_voice_frame();incoming[6]=0;pc_voice_receive(&peer,incoming,16);pc_voice_frame();assert(packets==5);
 /* Host validates slot against the exact in-game source endpoint. */
 active=0;hosting=1;hostslot=0;me=0;pc_voice_frame();pc_voice_routes(session,0,0,route);assert(route[2]==4&&route[0]==0);
 eligibility=0x3ffff;pc_voice_routes(session,0,0,route);assert(route[1]==2&&route[2]==4);
 assert(pc_voice_send(session,0,0,1,&m,0)&&wire_to.port==1973&&wire_to.netid==0);
 incoming[6]=1;HostAdr h=*(HostAdr*)(clients+0x4e100+0x28);
 assert(pc_voice_receive(&h,incoming,16));pc_voice_frame();assert(packets==6&&last_clock==20);
 incoming[6]=2;assert(pc_voice_receive(&h,incoming,16));pc_voice_frame();assert(packets==6);
 /* In-flight queue is discarded across UNC exit; no native replay. */
 incoming[6]=1;pc_voice_receive(&h,incoming,16);hosting=0;pc_voice_frame();assert(packets==6&&tail==head);
 pc_voice_routes(session,0,0,route);assert(stockroutes==2);assert(pc_voice_send(session,0,0,1,&m,0)==7&&stocksend==2);
 active=1;pc_voice_frame();incoming[6]=0;pc_voice_receive(&peer,incoming,16);pc_voice_frame();assert(packets==7&&last_clock==20);
 pc_voice_reset();assert(head==0&&tail==0);
 stage=1;assert(pc_voice_receive(&peer,incoming,16)==1&&head==0);
 active=0;assert(pc_voice_receive(&peer,incoming,16)==0);
 puts("PASS: UNC voice bidirectional frame conversion, 40-frame bounds, 249-byte maximum, transactional rejects, stream clocks/wrap/gaps, source identity, actual ports, star routing with native eligibility, host/client, VT, exit/reentry and native passthrough");
}

int host_party_enabled(void){return 0;}
U8 native_lobby[0xb300];
