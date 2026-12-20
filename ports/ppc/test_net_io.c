/* F93 network thread: with it off every call is direct; with it on the main thread never touches the socket,
   packets go out and come in through the queues in order, a full queue drops and counts, and a pause leaves
   nothing in flight before the socket is handed back. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define NET_IO_TEST 1
#include "net_io.c"
static int sleeps,starts,start_ok=1,in_thread;
static void(*thread_entry)(int,void*);
void net_test_sleep(U32 ms){assert(ms==1||ms==5);++sleeps;}
int net_test_start(void(*entry)(int,void*)){++starts;thread_entry=entry;return start_ok;}
/* The socket: a list of datagrams waiting to be read and a log of what was sent, with the thread that called. */
static U8 wire_in[80][64];static int wire_in_n[80],wire_in_count,wire_in_next;
static U8 wire_out[80][64];static int wire_out_n[80],wire_out_count,recv_calls_main,recv_calls_thread,send_calls_main,send_calls_thread;
static unsigned short wire_out_port[80];
static int recv_stub(int fd,void*b,int cap,int flags,void*from,int*size){
 assert(fd==5&&flags==0x20&&cap>=64&&*size==(int)sizeof(NetSock));
 if(in_thread)++recv_calls_thread;else ++recv_calls_main;
 if(wire_in_next==wire_in_count)return -1;
 int n=wire_in_n[wire_in_next];memcpy(b,wire_in[wire_in_next],(size_t)n);NetSock*s=from;memset(s,0,sizeof(*s));
 s->family=2;s->port=(unsigned short)(1000+wire_in_next);s->address[0]=10;s->address[3]=(U8)wire_in_next;++wire_in_next;return n;
}
static int send_fail;
static int send_stub(int fd,const void*b,int n,int flags,const void*to,int size){
 assert(fd==5&&flags==0x20&&size==(int)sizeof(NetSock)&&n<=64&&wire_out_count<80);
 if(in_thread)++send_calls_thread;else ++send_calls_main;
 memcpy(wire_out[wire_out_count],b,(size_t)n);wire_out_n[wire_out_count]=n;wire_out_port[wire_out_count]=((const NetSock*)to)->port;++wire_out_count;
 return send_fail?-1:n;
}
static void arrive(const char*s){strcpy((char*)wire_in[wire_in_count],s);wire_in_n[wire_in_count++]=(int)strlen(s);}
static void thread_round(void){in_thread=1;thread_entry(0,0);in_thread=0;}
static int send(const char*s,unsigned short port){NetSock to={0};to.family=2;to.port=port;return net_io_send(5,send_stub,(const U8*)s,(int)strlen(s),&to);}
static int recv(char*out,NetSock*from){int z=(int)sizeof(NetSock);memset(out,0,64);return net_io_recv(5,recv_stub,(U8*)out,64,from,&z);}
int main(void){
 char b[64];NetSock from;
 /* Off: both calls go straight to the socket on the main thread, and no thread is started. */
 arrive("one");assert(recv(b,&from)==3&&!strcmp(b,"one")&&from.port==1000&&recv_calls_main==1);
 assert(recv(b,&from)==-1&&recv_calls_main==2);
 assert(send("out1",77)==4&&send_calls_main==1&&wire_out_port[0]==77&&!net_io_active()&&!starts);
 /* The switch off, no socket or a missing call keeps it off. */
 net_io_mode=0;net_io_want(1,5,recv_stub,send_stub);assert(!net_io_active()&&!starts);net_io_mode=1;
 net_io_want(1,-1,recv_stub,send_stub);net_io_want(1,5,0,send_stub);net_io_want(0,5,recv_stub,send_stub);assert(!net_io_active()&&!starts);
 /* A thread that cannot start leaves everything direct. */
 start_ok=0;net_io_want(1,5,recv_stub,send_stub);assert(!net_io_active()&&starts==1);start_ok=1;
 /* On: the thread starts once, and the main thread makes no socket call from here. */
 net_io_want(1,5,recv_stub,send_stub);assert(net_io_active()&&starts==2);
 net_io_want(1,5,recv_stub,send_stub);assert(starts==2);
 int main_recv=recv_calls_main,main_send=send_calls_main;
 assert(recv(b,&from)==0);
 assert(send("a",1)==1&&send("bb",2)==2&&send("ccc",3)==3&&wire_out_count==1);
 arrive("x1");arrive("x22");arrive("x333");
 thread_round();
 /* Sent in order, then received in order, each with its sender. */
 assert(wire_out_count==4&&!strcmp((char*)wire_out[1],"a")&&!strcmp((char*)wire_out[2],"bb")&&!strcmp((char*)wire_out[3],"ccc")&&wire_out_port[3]==3);
 assert(recv(b,&from)==2&&!strcmp(b,"x1")&&from.port==1001&&from.address[3]==1);
 assert(recv(b,&from)==3&&!strcmp(b,"x22")&&from.port==1002);
 assert(recv(b,&from)==4&&!strcmp(b,"x333")&&recv(b,&from)==0);
 assert(recv_calls_main==main_recv&&send_calls_main==main_send&&send_calls_thread==3);
 /* A round with nothing to do sleeps 1 ms; a round with work does not. */
 int s=sleeps;thread_round();assert(sleeps==s+1);
 arrive("y");s=sleeps;thread_round();assert(sleeps==s&&recv(b,&from)==1);
 /* The thread reads at most eight datagrams a round, and stops when the receive queue is full, without losing any. */
 for(int i=0;i<40;++i){char t[8];snprintf(t,sizeof(t),"p%d",i);arrive(t);}
 thread_round();assert(net_io_stats[ST_RX]==4+8);
 for(int i=0;i<6;++i)thread_round();
 assert(net_io_stats[ST_RX]==4+32&&net_io_stats[ST_RX_FULL]>=1);
 for(int i=0;i<32;++i){char t[8];snprintf(t,sizeof(t),"p%d",i);assert(recv(b,&from)==(int)strlen(t)&&!strcmp(b,t));}
 thread_round();for(int i=32;i<40;++i){char t[8];snprintf(t,sizeof(t),"p%d",i);assert(recv(b,&from)==(int)strlen(t)&&!strcmp(b,t));}
 assert(recv(b,&from)==0);
 /* A full send queue drops the datagram, says so and counts it; an oversize one is refused too. */
 for(int i=0;i<32;++i)assert(send("q",9)==1);
 assert(send("r",9)==-1&&net_io_stats[ST_TX_FULL]==1);
 {NetSock to={0};static U8 big[1500];assert(net_io_send(5,send_stub,big,1405,&to)==-1&&net_io_stats[ST_TX_FULL]==2);}
 thread_round();assert(wire_out_count==4+32&&send("r",9)==1);
 /* A failed send is counted and does not stop the queue. */
 send_fail=1;thread_round();send_fail=0;assert(net_io_stats[ST_TX_FAILED]==1&&wire_out_count==4+33);
 /* A pause sends what is still queued on the main thread, in order, and hands the socket back. */
 assert(send("last1",5)==5&&send("last2",6)==5);arrive("late");
 /* The thread saw the pause: one round with run cleared marks it idle. */
 run=0;thread_round();run=1;assert(idle==1);idle=1;
 main_send=send_calls_main;net_io_pause();
 assert(!net_io_active()&&send_calls_main==main_send+2&&!strcmp((char*)wire_out[wire_out_count-2],"last1")&&!strcmp((char*)wire_out[wire_out_count-1],"last2"));
 /* After the pause the main thread reads the socket itself again. */
 main_recv=recv_calls_main;assert(recv(b,&from)==4&&!strcmp(b,"late")&&recv_calls_main==main_recv+1);
 assert(send("direct",8)==6&&send_calls_main==main_send+3);
 /* Datagrams the thread had already read before a pause are still delivered first. */
 net_io_want(1,5,recv_stub,send_stub);assert(net_io_active()&&starts==2);
 arrive("queued");thread_round();arrive("after");
 run=0;thread_round();run=1;net_io_pause();
 assert(recv(b,&from)==6&&!strcmp(b,"queued")&&recv(b,&from)==5&&!strcmp(b,"after"));
 /* Wanting it off, or turning the switch off, pauses. */
 net_io_want(1,5,recv_stub,send_stub);net_io_want(0,5,recv_stub,send_stub);assert(!net_io_active());
 net_io_want(1,5,recv_stub,send_stub);net_io_mode=0;net_io_want(1,5,recv_stub,send_stub);assert(!net_io_active());net_io_mode=1;
 puts("PASS: F93 network thread: direct when off, queued in order when on with no socket call on the main thread, eight reads a round, "
      "full queues counted, failed sends counted, pause flushes in order and returns the socket, queued datagrams delivered first");
 return 0;
}
