/* F93: our UDP socket's send and receive calls, moved off the main thread during a UNC match.
   The F92 profile of a UNC match showed the main thread spending 3.0 ms a frame in recvfrom on this socket and
   5.7 ms in each sendto, against 0.02 ms for the game's own sockets. A socket call on Wii U is a round trip to
   the system's network process, and here the main thread was the one waiting for it.

   While a match is running (net_io_want(1, ...)) one thread owns the socket calls:
   - the main thread queues outgoing datagrams (net_io_send) and takes incoming ones from a queue (net_io_recv);
   - the thread sends what is queued, in order, then reads what has arrived, and sleeps 1 ms when there was nothing.
   Everything else is unchanged: packets are checked, voice is split off and the game is fed on the main thread
   exactly as before, from the same bytes in the same order. Outside a match, and with the switch off
   (/perf_net 0), every call goes straight to the socket on the caller's thread as it always did.

   Each queue has one writer and one reader. Before the socket is closed or replaced, net_io_pause() stops the
   thread, waits until it is outside any socket call, and sends anything still queued. */
#include "net_io.h"
#ifdef NET_IO_TEST
extern void net_test_sleep(U32 ms);
extern int net_test_start(void(*entry)(int,void*));
#define sleep_ms net_test_sleep
#define barrier() ((void)0)
#else
extern void OSSleepTicks(unsigned long long);
extern void*OSGetSystemInfo(void);
extern int OSCreateThread(void*,void(*)(int,void*),int,void*,void*,U32,int,U32);
extern int OSResumeThread(void*);
extern void OSSetThreadName(void*,const char*);
static void sleep_ms(U32 ms){OSSleepTicks((unsigned long long)(*(U32*)OSGetSystemInfo()/4000u)*ms);}
#define barrier() __sync_synchronize()
#endif
#define RING 32
typedef struct { NetSock sock; int size,n; U8 data[1404]; } Datagram;
static Datagram rx[RING],tx[RING];
static volatile U32 rx_head,rx_tail,tx_head,tx_tail;
/* run: the thread may touch the socket. idle: the thread has seen run == 0 and is outside every socket call. */
static volatile U32 run,idle=1,started;
static int io_fd=-1;static NetRecv io_recv;static NetSend io_send;
volatile U32 net_io_mode=1;
U32 net_io_stats[6];
enum { ST_RX,ST_RX_FULL,ST_TX,ST_TX_FULL,ST_TX_FAILED,ST_PAUSES };

/* One round of the thread's work. Returns nonzero if anything was sent or received. */
int net_io_step(void){
 int did=0;
 for(U32 t=tx_tail;t!=__atomic_load_n(&tx_head,__ATOMIC_ACQUIRE);){
  Datagram*d=&tx[t%RING];
  if(io_send(io_fd,d->data,d->n,0x20,&d->sock,(int)sizeof(NetSock))!=d->n)++net_io_stats[ST_TX_FAILED];
  ++net_io_stats[ST_TX];__atomic_store_n(&tx_tail,++t,__ATOMIC_RELEASE);did=1;
 }
 for(int k=0;k<8;++k){
  U32 h=rx_head;
  if(h-__atomic_load_n(&rx_tail,__ATOMIC_ACQUIRE)>=RING){++net_io_stats[ST_RX_FULL];break;}
  Datagram*d=&rx[h%RING];d->size=(int)sizeof(NetSock);
  int n=io_recv(io_fd,d->data,1401,0x20,&d->sock,&d->size);
  if(n<=0)break;
  d->n=n;++net_io_stats[ST_RX];__atomic_store_n(&rx_head,h+1,__ATOMIC_RELEASE);did=1;
 }
 return did;
}
/* The thread. It checks run again after clearing idle, so a pause that began in between is honoured before
   any socket call. */
void net_io_thread(int argc,void*argv){
 (void)argc;(void)argv;
 for(;;){
  if(!__atomic_load_n(&run,__ATOMIC_ACQUIRE)){__atomic_store_n(&idle,1,__ATOMIC_RELEASE);barrier();sleep_ms(5);
#ifdef NET_IO_TEST
   return;
#else
   continue;
#endif
  }
  __atomic_store_n(&idle,0,__ATOMIC_RELEASE);barrier();
  if(!__atomic_load_n(&run,__ATOMIC_ACQUIRE))continue;
  if(!net_io_step())sleep_ms(1);
#ifdef NET_IO_TEST
  return;
#endif
 }
}
#ifndef NET_IO_TEST
static U8 thread_object[0x6a0] __attribute__((aligned(8)));
static U8 thread_stack[0x4000] __attribute__((aligned(16)));
static int start_thread(void){
 /* Priority 16, as the game's own service threads; affinity core 0 (attribute 1), which has no game thread on a client. */
 if(!OSCreateThread(thread_object,net_io_thread,0,0,thread_stack+sizeof(thread_stack),sizeof(thread_stack),16,1))return 0;
 OSSetThreadName(thread_object,"Unbound net");
 OSResumeThread(thread_object);
 return 1;
}
#else
static int start_thread(void){return net_test_start(net_io_thread);}
#endif
int net_io_active(void){return run!=0;}
/* Main thread. Stop the thread's socket use and leave the socket to the caller: nothing is in flight on return. */
void net_io_pause(void){
 if(!run)return;
 __atomic_store_n(&run,0,__ATOMIC_RELEASE);barrier();++net_io_stats[ST_PAUSES];
 /* A socket call the thread is inside returns within milliseconds; give up after 2 s rather than hang the game. */
 for(int waited=0;!__atomic_load_n(&idle,__ATOMIC_ACQUIRE)&&waited<2000;++waited)sleep_ms(1);
 /* Anything the thread had not sent yet goes out now, in order. */
 for(U32 t=tx_tail;t!=tx_head;){
  Datagram*d=&tx[t%RING];
  if(io_fd>=0&&io_send)io_send(io_fd,d->data,d->n,0x20,&d->sock,(int)sizeof(NetSock));
  ++net_io_stats[ST_TX];tx_tail=++t;
 }
}
/* Main thread, every frame: on while a UNC match runs on this socket and the switch allows it. */
void net_io_want(int on,int fd,NetRecv r,NetSend s){
 on=on&&net_io_mode&&fd>=0&&r&&s;
 if(!on){net_io_pause();return;}
 if(run&&fd==io_fd)return;
 net_io_pause();
 if(!started){if(!start_thread())return;started=1;}
 io_fd=fd;io_recv=r;io_send=s;
 barrier();__atomic_store_n(&run,1,__ATOMIC_RELEASE);
}
/* Main thread. The next datagram: from the queue while there is one, otherwise from the socket itself when the
   thread is not running. 0 means nothing has arrived. */
int net_io_recv(int fd,NetRecv direct,U8*out,int cap,NetSock*source,int*source_size){
 U32 t=rx_tail;
 if(t!=__atomic_load_n(&rx_head,__ATOMIC_ACQUIRE)){
  const Datagram*d=&rx[t%RING];int n=d->n<cap?d->n:cap;
  for(int i=0;i<n;++i)out[i]=d->data[i];
  *source=d->sock;*source_size=d->size;
  __atomic_store_n(&rx_tail,t+1,__ATOMIC_RELEASE);
  return d->n;
 }
 if(run)return 0;
 return direct(fd,out,cap,0x20,source,source_size);
}
/* Main thread. Queue a datagram for the thread, or send it now when the thread is not running. Returns n, as
   sendto does, or -1 when the queue is full and the datagram was dropped. */
int net_io_send(int fd,NetSend direct,const U8*p,int n,const NetSock*to){
 if(!run)return direct(fd,p,n,0x20,to,(int)sizeof(NetSock));
 U32 h=tx_head;
 if(n<0||n>(int)sizeof(tx[0].data)||h-__atomic_load_n(&tx_tail,__ATOMIC_ACQUIRE)>=RING){++net_io_stats[ST_TX_FULL];return -1;}
 Datagram*d=&tx[h%RING];d->sock=*to;d->n=n;
 for(int i=0;i<n;++i)d->data[i]=p[i];
 __atomic_store_n(&tx_head,h+1,__ATOMIC_RELEASE);
 return n;
}
