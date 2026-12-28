/* F93: socket calls for our UDP socket on their own thread during a UNC match (net_io.c). */
#ifndef UB_NET_IO_H
#define UB_NET_IO_H
#ifndef UB_ENDPOINT_H
typedef unsigned int U32;
typedef unsigned char U8;
#endif
typedef struct { unsigned short family,port; U8 address[4],padding[8]; } NetSock;
typedef int (*NetRecv)(int,void*,int,int,void*,int*);
typedef int (*NetSend)(int,const void*,int,int,const void*,int);
void net_io_want(int on,int fd,NetRecv r,NetSend s);
void net_io_pause(void);
int net_io_retire(int reopening);  /* 1 only after exclusive ownership and RX retirement */
int net_io_active(void);
int net_io_recv(int fd,NetRecv direct,U8*out,int cap,NetSock*source,int*source_size);
int net_io_send(int fd,NetSend direct,const U8*p,int n,const NetSock*to);
int net_io_step(void);
void net_io_thread(int,void*);
/* 0 keeps every socket call on the caller's thread (stock); 1 uses the thread in a match. Set by /perf_net. */
extern volatile U32 net_io_mode;
/* received, receive queue full, sent, send queue full (dropped), send failed, pauses */
extern U32 net_io_stats[6];
#endif
