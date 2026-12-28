#include "host_runtime.h"
int pc_voice_receive(const HostAdr*a,const unsigned char*p,unsigned n){(void)a;(void)p;(void)n;return 0;}
void pc_voice_reset(void){}
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned clock_ms,socket_writes;
unsigned Sys_Milliseconds(void){return clock_ms;}
void Dvar_SetFromStringByName(const char*k,const char*v){(void)v;if(!strncmp(k,"ub_unc_sock_",12))++socket_writes;}
static int index_packets,keep_socket;
int unc_receive(unsigned int ip,unsigned short p,const unsigned char*b,unsigned int n){(void)ip;(void)p;if(n>=6&&!memcmp(b,"T6IX1 ",6)){++index_packets;return 1;}return 0;}
int unc_socket_keep(void){return keep_socket;}
static int migrate_packets;int unc_migrate_receive(unsigned int ip,unsigned int p,const unsigned char*b,unsigned int n){(void)ip;(void)p;if(n>=4&&(!memcmp(b,"UMS1",4)||!memcmp(b,"UMR1",4))){++migrate_packets;return 1;}return 0;}   /* F127 */
static int defer_retire;
#define NET_TEST_RETIRE(reopening) ((void)(reopening),!defer_retire)
#include "transport.c"
volatile U32 active,stage,tx,rx,bad_packets;Adr peer;int join_local;
int unc_is_index(U32 ip){return ip==0x7f000009;}
static U8 sent[1264],incoming[1401];static int sent_size,incoming_size,stock_send,stock_get,infos,closed;
int saved_get(Adr*a,Msg*m){(void)m;++stock_get;a->type=3;return 1;}
int saved_send(int a,int b,const void*c,const Adr*d){(void)a;(void)b;(void)c;(void)d;++stock_send;return 9;}
int client_network(int n){return n;}
int checksum_copy(U8*out,const U8*in,int n){memcpy(out,in,(size_t)n);return 0x3456;}
int OSDynLoad_Acquire(const char*n,U32*h){(void)n;*h=1;return 0;}
int OSDynLoad_FindExport(U32 h,int a,const char*n,void*p){(void)h;(void)a;(void)n;(void)p;return -1;}
/* F143: the system's setsockopt, as the socket's receive buffer is asked for */
static int opt_fd=-1,opt_level,opt_name,opt_len,opt_calls,opt_answer;static U32 opt_size;
static int option_stub(int s,int level,int name,const void*v,int n){opt_fd=s;opt_level=level;opt_name=name;opt_size=*(const U32*)v;opt_len=n;++opt_calls;return opt_answer;}
void OSDynLoad_Release(U32 n){(void)n;}
void*Dvar_FindVar(const char*n){(void)n;return 0;}const char*Dvar_GetString(const void*p){(void)p;return "1";}
void pc_host_info(const U8*p,U32 n){assert(n==5&&p[0]==255);++infos;}
static int queued_index,source_length=16,source_family=2;
static int send_stub(int socket,const void*p,int n,int flags,const void*to,int len){assert(socket==5&&flags==0x20&&len==16);const Sock*s=to;assert(s->port==4976&&s->address[0]==10&&s->address[3]==161);memcpy(sent,p,(size_t)n);sent_size=n;return n;}
static int recv_stub(int socket,void*p,int cap,int flags,void*source,int*len){assert(socket==5&&flags==0x20&&cap==1401);if(!incoming_size&&!queued_index)return -1;assert(cap>=incoming_size);Sock*s=source;memset(s,0,sizeof(*s));s->family=(unsigned short)source_family;s->port=peer.port;s->address[0]=10;s->address[3]=161;*len=source_length;if(queued_index){--queued_index;memcpy(p,"T6IX1 x",7);return 7;}int n=incoming_size;incoming_size=0;memcpy(p,incoming,(size_t)n);return n;}
static int close_stub(int socket){assert(socket==5||socket==6);++closed;return 0;}
static int open_replacement(int a,int b,int c){assert(a==2&&b==2&&c==17&&fd==5&&!closed);return 6;}
static int bind_replacement(int socket,const void*p,int n){assert(socket==6&&fd==5&&!closed&&n==16);const Sock*s=p;assert(s->family==2&&s->port==0);return 0;}
static void message(Msg*m,U8*p){memset(m,0,sizeof(*m));memcpy(m->bytes+8,&p,sizeof(p));store(m,0x10,1264);}
int main(void){
 peer=(Adr){0x0a0000a1,4976,0x5542,3,4,0x457,0x4443};Adr from=peer;Msg msg;U8 buffer[1264],payload[]={255,255,255,255,'x'};
 fd=5;send_packet=send_stub;read_packet=recv_stub;close_socket=close_stub;
 assert(dc_send(0,5,payload,&peer)==9&&stock_send==1);
 active=1;stage=2;assert(dc_send(0,5,payload,&peer)==1&&sent_size==10&&tx==1);
 assert(sent[0]==0x57&&sent[1]==4&&sent[2]==0x40&&sent[8]==0x56&&sent[9]==0x34);
 memcpy(incoming,sent,10);incoming[2]=4;incoming_size=10;message(&msg,buffer);assert(pc_get(&from,&msg)==1&&rx==1);
 assert(load(&msg,0x14)==5&&load(&msg,0x2c)==0&&load(&msg,0x1c)==0&&from.tag==0x5542&&from.netid==4);
 memcpy(incoming,sent,10);incoming[2]=4;incoming[9]^=1;incoming_size=10;message(&msg,buffer);assert(pc_get(&from,&msg)==1&&bad_packets==1&&stock_get==1&&from.tag==0&&from.tag2==0);
 /* Exact-capacity payload: envelope must not consume the engine buffer.
    Repeated reads must preserve the data pointer and sentinels. */
 U8 bounded[1261];memset(bounded,0xa5,sizeof(bounded));
 memset(incoming,0x5a,1264);incoming[0]=0x57;incoming[1]=4;incoming[2]=4;incoming[1262]=0x56;incoming[1263]=0x34;
 incoming_size=1264;message(&msg,bounded+1);store(&msg,0x10,1259);store(&msg,0,1);
 U32 prior_rx=rx;assert(pc_get(&from,&msg)==1&&rx==prior_rx+1);
 U8*base=0;memcpy(&base,msg.bytes+8,sizeof(base));assert(base==bounded+1&&load(&msg,0x14)==1259&&load(&msg,0)==0);
 assert(bounded[0]==0xa5&&bounded[1260]==0xa5);
 memset(bounded,0xa5,sizeof(bounded));incoming_size=1264;message(&msg,bounded+1);store(&msg,0x10,1258);
 prior_rx=rx;pc_get(&from,&msg);assert(rx==prior_rx);for(unsigned j=0;j<sizeof(bounded);++j)assert(bounded[j]==0xa5);
 /* Five index responses must not defer the queued gameplay packet. */
 queued_index=5;memcpy(incoming,sent,10);incoming[2]=4;incoming_size=10;message(&msg,buffer);
 prior_rx=rx;assert(pc_get(&from,&msg)==1&&rx==prior_rx+1&&queued_index==0);
 assert(index_packets==5);index_packets=0;
 stage=1;memcpy(incoming,sent,10);incoming[2]=4;incoming_size=10;message(&msg,buffer);pc_get(&from,&msg);assert(infos==1);
 framed=0;assert(dc_send(0,5,payload,&peer)==1&&sent_size==5&&!memcmp(sent,payload,5));
 active=0;from=peer;message(&msg,buffer);pc_get(&from,&msg);assert(from.tag==0&&from.tag2==0);assert(dc_send(0,5,payload,&peer)==9&&stock_send==2);
 assert(pc_socket_open()&&fd==5);const char*raw="T6IX1 list - 2091 * mp - wiiu";
 assert(pc_index_send(peer.ip,peer.port,raw,(int)strlen(raw)));assert(sent_size==(int)strlen(raw)&&!memcmp(sent,raw,sent_size));
 /* F127: a raw datagram to any address on the same socket; an empty or oversize one, or no address, is not sent */
 {static const U8 probe[19]="UMR1";assert(pc_raw_send(0x0a0000a1,4976,probe,19)&&sent_size==19&&!memcmp(sent,probe,19));
  assert(!pc_raw_send(0x0a0000a1,4976,probe,0)&&!pc_raw_send(0x0a0000a1,4976,probe,1401)&&!pc_raw_send(0,4976,probe,19)&&!pc_raw_send(0x0a0000a1,0,probe,19)&&!pc_raw_send(0x0a0000a1,70000,probe,19));}
 memcpy(incoming,raw,strlen(raw));incoming_size=(int)strlen(raw);pc_index_poll();assert(index_packets==1&&ix_raw==1&&ix_invalid==0&&ix_empty);
 source_length=8;queued_index=1;pc_index_poll();assert(index_packets==1&&ix_raw==2&&ix_invalid==1);
 source_length=16;source_family=0x1002;queued_index=1;pc_index_poll();assert(index_packets==1&&ix_raw==3&&ix_invalid==2);
 source_family=2;
 memset(incoming,'x',1400);memcpy(incoming,"T6IX1 ",6);incoming_size=1400;pc_index_poll();assert(index_packets==2);
 incoming_size=1401;pc_index_poll();assert(index_packets==2&&ix_invalid==3);index_packets=1;
 active=1;memcpy(incoming,raw,strlen(raw));incoming_size=(int)strlen(raw);message(&msg,buffer);pc_get(&from,&msg);assert(index_packets==2);
 keep_socket=1;pc_socket_close();assert(fd==5&&!closed&&retired);
 assert(pc_socket_open()&&fd==5); /* live traffic must not rotate */
 /* F143: a socket that is made asks for the game's own receive buffer, once; what the system answered is kept; a refusal stops nothing */
 assert(pc_socket_room()==-2);set_option=option_stub;
 active=0;open_socket=open_replacement;bind_socket=bind_replacement;
 assert(pc_socket_open()&&fd==6&&closed==1&&!retired);
 assert(opt_calls==1&&opt_fd==6&&opt_level==-1&&opt_name==0x1002&&opt_size==0x8000&&opt_len==4&&pc_socket_room()==0);
 opt_answer=-1;socket_room(6);assert(opt_calls==2&&pc_socket_room()==-1);set_option=0;socket_room(6);assert(opt_calls==2&&pc_socket_room()==-3);
 assert(pc_socket_open()&&fd==6&&closed==1); /* same attempt remains stable */
 fd=5;int before_empty=(int)ix_empty;
 unsigned before_writes=socket_writes;
 for(int i=0;i<60;++i){clock_ms+=16;pc_index_poll();}
 assert(ix_empty==(unsigned)before_empty+60&&socket_writes==before_writes+11);
 clock_ms+=1000;pc_index_poll();assert(socket_writes==before_writes+22);
 fd=6;keep_socket=0;pc_last_game_packet=123;defer_retire=1;
 pc_socket_close();
 assert(fd==6&&closed==1&&retired&&pending_close&&!pc_last_game_packet);
 assert(!pc_socket_open()&&fd==6&&closed==1);
 assert(!pc_index_send(peer.ip,peer.port,raw,(int)strlen(raw)));
 assert(!pc_raw_send(peer.ip,peer.port,(const U8*)raw,(int)strlen(raw)));
 int before_poll=(int)ix_empty;pc_index_poll();assert((int)ix_empty==before_poll);
 message(&msg,buffer);pc_get(&from,&msg);assert(fd==6&&closed==1);
 defer_retire=0;pc_get(&from,&msg);
 assert(fd==-1&&closed==2&&!pending_close&&!retired);
 pc_get(&from,&msg);assert(closed==2);
 puts("PASS: busy socket stays quarantined until acknowledged, then closed once");

 puts("PASS: UDP framing, checksum rejection, inactive fallback, UNC raw dispatch and polling, same-fd reuse/retention, stale-marker cleanup, socket close");return 0;
}
