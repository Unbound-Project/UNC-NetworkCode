#ifndef UNC_HOST_RUNTIME_H
#define UNC_HOST_RUNTIME_H
#include "endpoint.h"
typedef struct {U32 ip;unsigned short port,tag;U32 type,netid;unsigned short protocol,tag2;} HostAdr;
typedef struct {U8 bytes[64];} HostMsg;
int host_party_enabled(void);
int host_party_scope(void);
int host_party_enter(void);
int host_party_frame_enter(void);
void host_party_leave(int);
U32 host_party_pause(void);
void host_party_resume(U32);
U32 host_scope_pause(void);
void host_scope_resume(U32);
int host_party_queue(const HostAdr*,const U8*,U32);
void host_party_frame(void);
int host_scope(void);
int host_remote(const HostAdr*);
int host_enabled(void);
void host_frame(void);
int host_channel_enter(const void*);
void host_scope_leave(int);
int host_socket_get(HostAdr*,HostMsg*);
int host_socket_send(int,int,const void*,const HostAdr*);
#endif
