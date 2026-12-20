#include "host_runtime.h"
int pc_voice_receive(const HostAdr*a,const unsigned char*p,unsigned n){(void)a;(void)p;(void)n;return 0;}
void pc_voice_reset(void){}
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "host_transport.c"
static int dvar_writes,main_thread=1,send_fail;int Sys_IsMainThread(void){return main_thread;}
void Dvar_SetFromStringByName(const char*k,const char*v){(void)k;(void)v;++dvar_writes;}
static int enabled_test=1,queued,sends,index_packets,index_poll_test;
int host_index_polling(void){return index_poll_test;}
static U32 addresses[2];static int address_fail;
static int address_stub(unsigned short interface,U32*out){assert(interface<2);*out=addresses[interface];return address_fail?-1:0;}
static U8 incoming[1401],sent[1400];static int sent_length;
int host_enabled(void){return enabled_test;}
int host_remote(const HostAdr*a){return a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53;}
int host_index_receive(U32 ip,unsigned short port,const U8*b,U32 n){(void)ip;(void)port;if(n>=6&&!memcmp(b,"T6IX1 ",6)){++index_packets;return 1;}return 0;}
int OSDynLoad_Acquire(const char*n,U32*h){(void)n;*h=1;return 0;}
int OSDynLoad_FindExport(U32 a,int b,const char*c,void*d){(void)a;(void)b;(void)c;(void)d;return 1;}
void OSDynLoad_Release(U32 n){(void)n;}
int checksum_copy(U8*out,const U8*in,int n){assert(n>=0&&n<=1259);memcpy(out,in,(size_t)n);return 0x1234;}
static int send_stub(int s,const void*b,int n,int flags,const void*addr,int z){if(send_fail)return -1;assert(s==7&&flags==0x20&&z==16);const Sock*a=addr;assert(a->family==2&&a->port==4980&&a->address[3]==161);memcpy(sent,b,(size_t)n);sent_length=n;++sends;return n;}
static int recv_stub(int s,void*b,int cap,int flags,void*addr,int*z){assert(s==7&&cap==1401&&flags==0x20);if(!queued)return -1;Sock*a=addr;memset(a,0,sizeof(*a));a->family=2;a->port=4980;a->address[0]=10;a->address[3]=161;*z=16;int n=queued;queued=0;memcpy(b,incoming,(size_t)n);return n;}
static void message(HostMsg*m,U8*b,U32 cap){memset(m,0,sizeof(*m));memcpy(m->bytes+8,&b,sizeof(b));((U32*)m)[4]=cap;}
static void packet(void){U8 b[]={0x57,4,0x40,255,255,255,255,'x',0x34,0x12};memcpy(incoming,b,sizeof(b));queued=sizeof(b);}
int main(void){
 assert(host_lan_ip()==0);assigned_address=address_stub;addresses[0]=0x0a0000a9;assert(host_lan_ip()==0x0a0000a9);
 addresses[0]=0;addresses[1]=0xc0a80105;assert(host_lan_ip()==0xc0a80105);addresses[1]=0xac1f0203;assert(host_lan_ip()==0xac1f0203);
 addresses[0]=0x7f000001;addresses[1]=0x08080808;assert(!host_lan_ip());addresses[0]=0x0a0000a9;address_fail=1;assert(!host_lan_ip());address_fail=0;
 fd=7;send_packet=send_stub;read_packet=recv_stub;HostMsg m;U8 b[1300];HostAdr a;
 packet();message(&m,b,1300);assert(host_socket_get(&a,&m));assert(a.ip==0x0a0000a1&&a.port==4980&&a.netid==0&&host_remote(&a)&&((U32*)&m)[11]==4&&((U32*)&m)[5]==5&&!memcmp(b,"\xff\xff\xff\xffx",5));
 assert(host_socket_send(4,5,b,&a)&&sent_length==10&&sent[2]==4&&sent[8]==0x34&&sent[9]==0x12);
 /* A failed send on a worker thread sets no dvars; on the main thread it reports. */
 send_fail=1;main_thread=0;dvar_writes=0;assert(!host_socket_send(4,5,b,&a)&&!dvar_writes);
 main_thread=1;assert(!host_socket_send(4,5,b,&a)&&dvar_writes==7);send_fail=0;dvar_writes=0;
 packet();incoming[9]^=1;message(&m,b,1300);assert(!host_socket_get(&a,&m));
 for(int n=1;n<9;++n){packet();queued=n;message(&m,b,1300);assert(!host_socket_get(&a,&m));}
 packet();incoming[2]=0x04;message(&m,b,1300);assert(!host_socket_get(&a,&m));
 packet();message(&m,b,4);assert(!host_socket_get(&a,&m));
 memcpy(incoming,"T6IX1 cookie 0123456789abcdef",29);queued=29;message(&m,b,1300);assert(!host_socket_get(&a,&m)&&index_packets==1);
 packet();enabled_test=0;message(&m,b,1300);assert(!host_socket_get(&a,&m)&&queued==10&&!host_socket_send(4,5,b,&a));
 assert(!host_lobby_ignored);index_poll_test=1;host_index_poll();assert(!queued&&host_lobby_ignored==1); /* no game codec enabled by publishing */
 memcpy(incoming,"T6IX1 cookie 0123456789abcdef",29);queued=29;host_index_poll();assert(!queued&&index_packets==2);
 index_poll_test=0;packet();host_index_poll();assert(queued==10);
 puts("PASS: host socket framing, source/destination net IDs, checksum, truncation/capacity rejection, index dispatch and disabled isolation");

 /* F81: a UNC getinfo reply loses the session key, session id and host address and gains the ZM start
    location, as a PC host's direct reply does. Everything else, and every other packet, is untouched. */
 static const char wiiu[]="\xff\xff\xff\xffinfoResponse\n\\challenge\\3484635136\\netfieldchk\\71093125\\protocol\\2091\\sessionmode\\1\\hostname\\DeSpeedy21"
  "\\mapname\\zm_transit\\isInGame\\1\\clients\\1\\com_maxclients\\4\\gametype\\zstandard\\ff\\1\\hw\\11\\seckey\\Gt0FcWpUbCor0jp82Wb5ZA==\\secid\\H5/CQ7lbyTA=\\hostaddr\\wKgBsgIMAP8A/wAA==";
 static const char want[]="\xff\xff\xff\xffinfoResponse\n\\challenge\\3484635136\\netfieldchk\\71093125\\protocol\\2091\\sessionmode\\1\\hostname\\DeSpeedy21"
  "\\mapname\\zm_transit\\isInGame\\1\\clients\\1\\com_maxclients\\4\\gametype\\zstandard\\ff\\1\\hw\\11\\zmlocation\\town";
 U8 out[1259];int n=host_info_rewrite((const U8*)wiiu,(int)sizeof(wiiu)-1,out,(int)sizeof(out),"town");
 assert(n==(int)sizeof(want)-1&&!memcmp(out,want,(size_t)n));
 /* MP (no location), a trailing NUL, and a stale zmlocation the host already sent. */
 n=host_info_rewrite((const U8*)wiiu,(int)sizeof(wiiu),out,(int)sizeof(out),0);
 assert(n==(int)sizeof(want)-1-16+1&&!memcmp(out,want,(size_t)n-1)&&!out[n-1]&&!strstr((const char*)out+4,"seckey"));
 static const char stale[]="\xff\xff\xff\xffinfoResponse\n\\zmlocation\\farm\\mapname\\zm_transit";
 n=host_info_rewrite((const U8*)stale,(int)sizeof(stale)-1,out,(int)sizeof(out),"town");
 assert(n>0&&!memcmp(out+17,"\\mapname\\zm_transit\\zmlocation\\town",35)&&n==17+35);
 /* Not an info reply, malformed, or too big for the packet: sent unchanged. */
 assert(!host_info_rewrite((const U8*)"\xff\xff\xff\xffstatusResponse\n\\a\\b",22,out,(int)sizeof(out),"town"));
 assert(!host_info_rewrite((const U8*)"\xff\xff\xff\xffinfoResponse\nx\\a\\b",22,out,(int)sizeof(out),"town"));
 assert(!host_info_rewrite((const U8*)"\xff\xff\xff\xffinfoResponse\n\\keyonly",25,out,(int)sizeof(out),"town"));
 assert(!host_info_rewrite((const U8*)wiiu,(int)sizeof(wiiu)-1,out,40,"town"));
 assert(!host_info_rewrite((const U8*)"\xff\xff\xff\xffinfoResponse\n",17,out,(int)sizeof(out),"town"));
 /* Through the host socket: ZM sends the location, MP does not. */
 enabled_test=1;session_modes=16;strcpy(host_zm_location,"farm");memset(sent,0,sizeof(sent));
 assert(host_socket_send(0,(int)sizeof(wiiu)-1,wiiu,&a)&&strstr((const char*)sent+3,"\\zmlocation\\farm")&&!strstr((const char*)sent+3,"seckey"));
 session_modes=2;memset(sent,0,sizeof(sent));assert(host_socket_send(0,(int)sizeof(wiiu)-1,wiiu,&a)&&!strstr((const char*)sent+3,"zmlocation")&&!strstr((const char*)sent+3,"hostaddr"));
 assert(host_socket_send(4,5,b,&a)&&sent_length==10);
 puts("PASS: UNC getinfo replies drop seckey/secid/hostaddr and carry the ZM start location; other packets unchanged");
}
char host_zm_location[25];volatile U32 session_modes;

int host_party_enabled(void){return 0;}
int host_party_scope(void){return 0;}
int host_party_enter(void){return 0;}
void host_party_leave(int e){(void)e;}
int host_party_queue(const HostAdr*a,const U8*b,U32 n){(void)a;(void)b;(void)n;return 0;}
void host_party_frame(void){}

int host_party_frame_enter(void){return 0;}
