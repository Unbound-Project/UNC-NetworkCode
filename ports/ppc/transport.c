#include "host_runtime.h"
#include "endpoint.h"
#include "perf_c.h"
/* F93: during a match the socket calls run on net_io.c's thread. The RPL build defines UB_NET_IO; the host
   tests of this file do not, and there every call is the direct one, as before. */
#ifdef UB_NET_IO
#include "net_io.h"
#define NET_RECV(b,cap,s,z) net_io_recv(fd,(NetRecv)read_packet,b,cap,(NetSock*)(s),z)
#define NET_SEND(p,n,to) net_io_send(fd,(NetSend)send_packet,p,n,(const NetSock*)(to))
#define NET_WANT(on) net_io_want(on,fd,(NetRecv)read_packet,(NetSend)send_packet)
#define NET_RETIRE(reopening) net_io_retire(reopening)
#else
#define NET_RECV(b,cap,s,z) read_packet(fd,b,cap,0x20,s,z)
#define NET_SEND(p,n,to) send_packet(fd,p,n,0x20,to,sizeof(Sock))
#define NET_WANT(on) ((void)0)
#ifdef NET_TEST_RETIRE
#define NET_RETIRE(reopening) NET_TEST_RETIRE(reopening)
#else
#define NET_RETIRE(reopening) ((void)(reopening),1)
#endif
#endif

extern int pc_voice_receive(const HostAdr*,const U8*,U32);
extern void pc_voice_reset(void);
typedef struct {U32 ip;unsigned short port,tag;U32 type,netid;unsigned short protocol,tag2;} Adr;
typedef struct {U8 bytes[64];} Msg;
typedef struct {unsigned short family,port;U8 address[4],padding[8];} Sock;
extern volatile U32 active,stage,tx,rx,bad_packets;
extern Adr peer;extern int join_local;
extern int saved_get(Adr*,Msg*),saved_send(int,int,const void*,const Adr*),client_network(int);
extern int checksum_copy(U8*,const U8*,int);
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*);
extern void OSDynLoad_Release(U32);
extern void *Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
static void wire_number(const char*k,U32 n){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
static U32 wire32(const U8*p){return (U32)p[0]|(U32)p[1]<<8|(U32)p[2]<<16|(U32)p[3]<<24;}
extern void pc_host_info(const U8*,U32);
extern int unc_receive(U32,unsigned short,const U8*,U32),unc_socket_keep(void);
extern int unc_migrate_receive(U32,U32,const U8*,U32);   /* F127: UMS1 and UMR1, the host-migration follower (unc_migrate_game.c) */
static U32 net;static int fd=-1,retired;
static int(*socket_error)(void);
/* F143: the receive buffer the game's own sockets ask for when they are made (bdPlatformSocket::create, 0x02a8c334:
   setsockopt(fd, -1, 0x1002, &0x8000, 4)). UNC's socket ran on the system's default, and the index answers a list with
   every page at once: seven datagrams for the Zombies list of 2026-12-05, two for Multiplayer's. The Windows client sets
   its own too (net_direct_socket.cpp). What the system answered is kept for the support log (unc.c, ub_unc_list buf=):
   0 set, -2 no socket made yet, -3 no setsockopt in the system's library. A refusal changes nothing else. */
static int(*set_option)(int,int,int,const void*,int);static int room_result=-2;
static void socket_room(int s){U32 size=0x8000;room_result=set_option?set_option(s,-1,0x1002,&size,(int)sizeof(size)):-3;}
int pc_socket_room(void){return room_result;}
static U32 ix_raw,ix_invalid,ix_empty;
static struct {
 U32 published,at,ip;
 int result,error,last_error,length;
 unsigned short family,port;
} ix_diag;
extern U32 Sys_Milliseconds(void);
static void publish_socket(int new_event){
 U32 now=Sys_Milliseconds();
 if(ix_diag.published&&!new_event&&ix_diag.error==ix_diag.last_error&&now-ix_diag.at<1000)return;
 ix_diag.published=1;ix_diag.at=now;ix_diag.last_error=ix_diag.error;
 wire_number("ub_unc_sock_capacity",1401);wire_number("ub_unc_sock_fd",(U32)fd);
 wire_number("ub_unc_sock_result",(U32)ix_diag.result);wire_number("ub_unc_sock_error",(U32)ix_diag.error);
 wire_number("ub_unc_sock_empty",ix_empty);wire_number("ub_unc_sock_raw",ix_raw);
 wire_number("ub_unc_sock_invalid",ix_invalid);wire_number("ub_unc_sock_length",(U32)ix_diag.length);
 wire_number("ub_unc_sock_family",ix_diag.family);wire_number("ub_unc_sock_port",ix_diag.port);
 wire_number("ub_unc_sock_ip",ix_diag.ip);
}
static int(*open_socket)(int,int,int),(*close_socket)(int),(*bind_socket)(int,const void*,int);
static int(*send_packet)(int,const void*,int,int,const void*,int),(*read_packet)(int,void*,int,int,void*,int*);
static int sym(const char*n,void*p){return !OSDynLoad_FindExport(net,0,n,p);}
static U32 load(const void*p,int o){return *(const U32*)((const U8*)p+o);}
static void store(void*p,int o,U32 v){*(U32*)((U8*)p+o)=v;}
static U32 framed=1;
U32 pc_last_game_packet;
static int pending_close,keep_retired;
/* Keep the descriptor and its library alive during a blocked system call.
   This owner is also polled from pc_get when there is no browser traffic. */
static int finish_socket_close(int reopening){
 if(!pending_close)return 1;
 if(!NET_RETIRE(reopening))return 0;
 pending_close=0;
 if(!keep_retired){
  if(fd>=0&&close_socket)close_socket(fd);
  fd=-1;retired=0;
  if(net)OSDynLoad_Release(net);
  net=0;
 }
 return 1;
}
int pc_socket_open(void){
 if(!finish_socket_close(!active))return 0;
 if(fd>=0){
  if(!retired||active)return 1;
  /* Bind the replacement while the old socket is still open, so the OS
     cannot immediately assign its source port to the new attempt. */
  int next=open_socket(2,2,17);if(next<0)return 0;
 socket_room(next);
  Sock local={0};local.family=2;
  if(bind_socket(next,&local,sizeof(local))<0){close_socket(next);return 0;}
  close_socket(fd);fd=next;retired=0;ix_diag.published=0;return 1;
 }
 if(OSDynLoad_Acquire("nsysnet.rpl",&net))return 0;
 if(!sym("socket",&open_socket)||!sym("socketclose",&close_socket)||!sym("bind",&bind_socket)||!sym("sendto",&send_packet)||!sym("recvfrom",&read_packet))goto fail;
 sym("socketlasterr",&socket_error);sym("setsockopt",&set_option);
 fd=open_socket(2,2,17);if(fd<0)goto fail;
 socket_room(fd);
 Sock local={0};local.family=2;if(bind_socket(fd,&local,sizeof(local))<0)goto fail;
 {void*d=Dvar_FindVar("ub_pc_framed");const char*s=d?Dvar_GetString(d):0;framed=!s||*s!='0';}
 ix_diag.published=0;return 1;
 fail:if(fd>=0&&close_socket)close_socket(fd);fd=-1;if(net)OSDynLoad_Release(net);net=0;return 0;
}
void pc_socket_close(void){
 pc_voice_reset();pc_last_game_packet=0;
 keep_retired=unc_socket_keep();retired=1;pending_close=1;
 (void)finish_socket_close(0);
}
int pc_index_send(U32 ip,unsigned short port,const char*b,int n){
 if(retired&&(!pc_socket_open()||retired))return 0;
 if(fd<0||n<6||n>1400)return 0;Sock to={0};to.family=2;to.port=port;for(int i=0;i<4;++i)to.address[i]=(U8)(ip>>(24-8*i));
 return NET_SEND((const U8*)b,n,&to)==n;
}
/* F127: a datagram as it is, to any address, on the socket the match uses (the host-migration follower's Hello, Echo,
   Reach, Vote and probes go to the other players, not to the host alone). No frame: the Windows build reads these raw. */
/* pc_last_game_packet is also cleared on session retirement. */
int pc_raw_send(U32 ip,U32 port,const U8*b,int n){
 if(fd<0||retired||!b||n<1||n>1400||!ip||!port||port>65535)return 0;
 Sock to={0};to.family=2;to.port=(unsigned short)port;for(int i=0;i<4;++i)to.address[i]=(U8)(ip>>(24-8*i));
 return NET_SEND(b,n,&to)==n;
}
/* Match the existing Cafe host reader: 1400-byte protocol ceiling plus
 * one byte to reject oversize packets without treating truncation as valid.
 * Hardware F43 rejected the former 1601-byte read with EMSGSIZE. */
void pc_index_poll(void){
 if(active||fd<0||retired)return;
#ifdef UB_NET_IO
 if(net_io_active())return;
#endif
 int new_event=0;
 for(int i=0;i<16;++i){U8 b[1401];Sock s={0};int z=sizeof(s);int n=read_packet(fd,b,sizeof(b),0x20,&s,&z);
  ix_diag.result=n;ix_diag.error=n<0&&socket_error?socket_error():0;
  if(n<=0){++ix_empty;break;}
  if(++ix_raw==1)new_event=1;
  ix_diag.length=z;ix_diag.family=s.family;ix_diag.port=s.port;
  ix_diag.ip=(U32)s.address[0]<<24|(U32)s.address[1]<<16|(U32)s.address[2]<<8|s.address[3];
  if(z!=sizeof(s)||s.family!=2||n>1400){if(++ix_invalid==1)new_event=1;}
  else unc_receive(ix_diag.ip,s.port,b,(U32)n);
 }
 publish_socket(new_event);
}
int dc_send(int from,int n,const void*data,const Adr*to){
 if(host_remote((const HostAdr*)to))return host_socket_send(from,n,data,(const HostAdr*)to);
 if(!active||to->type!=3||to->tag!=0x5542||to->tag2!=0x4443||to->ip!=peer.ip||to->port!=peer.port)return saved_send(from,n,data,to);
 if(retired||fd<0||from<0||from>=5||to->netid>=5||n<0||n>1259)return 0;
 U8 buffer[1264];const U8*p=data;U32 size=(U32)n;
 if(stage==2&&n>=15&&!(p[3]&0x80)&&(tx<20||!(tx&63))){
  wire_number("ub_join_wire_qport",(U32)p[4]|(U32)p[5]<<8);wire_number("ub_join_wire_serverid",p[6]);
  wire_number("ub_join_wire_ack",wire32(p+7));wire_number("ub_join_wire_reliable_ack",wire32(p+11));
 }
 if(framed){
  buffer[0]=0x57;buffer[1]=4;buffer[2]=(U8)((to->netid<<4)|(U32)from);
  int sum=checksum_copy(buffer+3,data,n);if((short)sum==-1)return 0;
  buffer[n+3]=(U8)sum;buffer[n+4]=(U8)((U32)sum>>8);p=buffer;size+=5;
 }
 Sock target={0};target.family=2;target.port=to->port;
 for(int i=0;i<4;++i)target.address[i]=(U8)(to->ip>>(24-i*8));
 int result=NET_SEND(p,(int)size,&target);if(result==(int)size){++tx;}return result==(int)size;
}
/* F123: why a datagram was not taken, for the support log (ub_net_reject). Counts since the start: [0] another sender
   than the host we are talking to, [1] not the relay's frame, [2] its size or address form. Then the last one:
   [3] its sender (1 the host's address, 2 the UNC server, 3 someone else), [4] its port, [5] the host's port then,
   [6] its first four bytes, [7] which of the three it was, plus one. No address is kept. */
volatile U32 pc_reject[8];
extern int unc_is_index(U32);
static void rejected(U32 why,U32 ip,U32 port,const U8*b,int n){
 ++pc_reject[why];pc_reject[3]=ip==peer.ip?1:unc_is_index(ip)?2:3;pc_reject[4]=port;pc_reject[5]=peer.port;
 pc_reject[6]=n>=4?(U32)b[0]<<24|(U32)b[1]<<16|(U32)b[2]<<8|b[3]:0;pc_reject[7]=why+1;
}
int pc_get(Adr*from,Msg*msg){
 if(pending_close)(void)finish_socket_close(0);
 NET_WANT(active&&stage==2&&fd>=0&&!retired);
 if(host_socket_get((HostAdr*)from,(HostMsg*)msg))return 1;
 if(active&&fd>=0&&!retired){
  U8*data=*(U8**)(msg->bytes+8);U32 cap=load(msg,0x10);PERF_BEGIN(ours);
  /* Match the current PC receiver's bounded drain: index replies and rejected
     packets must not stop a queued game packet after only four datagrams. */
  for(int attempt=0;attempt<64;++attempt){
   U8 incoming[1401];Sock source={0};int source_size=sizeof(source);int n=NET_RECV(incoming,sizeof(incoming),&source,&source_size);if(n<=0)break;
   U32 ip=((U32)source.address[0]<<24)|((U32)source.address[1]<<16)|((U32)source.address[2]<<8)|source.address[3];
   if(source_size!=(int)sizeof(source)||source.family!=2||n>1400){++bad_packets;rejected(2,ip,source.port,incoming,n);continue;}
   if(unc_migrate_receive(ip,source.port,incoming,(U32)n))continue;
   if(unc_receive(ip,source.port,incoming,(U32)n))continue;
   if(n>1400){++bad_packets;rejected(2,ip,source.port,incoming,n);continue;}
   if(ip!=peer.ip||source.port!=peer.port){++bad_packets;rejected(0,ip,source.port,incoming,n);continue;}
   U32 skip=0,payload=(U32)n,src=4,dst=(U32)client_network(join_local);
   if(framed){
    if(n<9||n>1264||incoming[0]!=0x57||incoming[1]!=4||(incoming[2]&15)>=5||(incoming[2]>>4)>=5){++bad_packets;rejected(1,ip,source.port,incoming,n);continue;}
    U8 tmp[1264];int sum=checksum_copy(tmp,incoming+3,n-5);
    if((short)sum==-1||(U8)sum!=incoming[n-2]||(U8)((U32)sum>>8)!=incoming[n-1]){++bad_packets;rejected(1,ip,source.port,incoming,n);continue;}
    src=incoming[2]&15;dst=incoming[2]>>4;skip=3;payload=(U32)n-5;
   }
   if(payload<4||!data||payload>cap){++bad_packets;rejected(2,ip,source.port,incoming,n);continue;}
   HostAdr voice_from=*(HostAdr*)&peer;voice_from.netid=src;
   if(pc_voice_receive(&voice_from,incoming+skip,payload))continue;
   ++rx;if(stage==1){pc_host_info(incoming+skip,payload);continue;}
   pc_last_game_packet=Sys_Milliseconds();
   /* The engine buffer holds the payload, not the UDP envelope. Preserve its
      base and capacity for fragment reassembly and subsequent packet reads. */
   for(U32 i=0;i<payload;++i)data[i]=incoming[skip+i];
   *from=peer;from->netid=src;store(msg,0,0);store(msg,0x14,payload);store(msg,0x18,0);store(msg,0x1c,0);store(msg,0x20,0);store(msg,0x2c,dst);PERF_END(ours,PS_NET_OURS);return 1;
  }
  PERF_END(ours,PS_NET_OURS);
 }
 PERF_BEGIN(native);int result=saved_get(from,msg);PERF_END(native,PS_NET_NATIVE);
 /* Native LAN receives leave both padding halfwords untouched. A recycled
    address must not inherit the direct marker when returning to System Link. */
 if(result){from->tag=0;from->tag2=0;}
 return result;
}
