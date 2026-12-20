#ifndef UNC_HOST_CORE_H
#define UNC_HOST_CORE_H
#include "endpoint.h"
#define HOST_PEERS 18
typedef struct {U32 ip,port,generation,token,used;} HostPeer;
typedef struct {HostPeer peers[HOST_PEERS];U32 enabled,generation,next_token,ready,depth,scope_generation;int scope_slot;__UINTPTR_TYPE__ owner;} HostCore;
enum {HOST_WIRE=1,HOST_SETTINGS=2,HOST_STATS=4,HOST_COMMANDS=8,HOST_SNAPSHOTS=16,HOST_CONTENT=32,HOST_JOIN=64,HOST_ALL=127};
void host_clear(HostCore*);
int host_begin(HostCore*,int optin,int local_lan,int mp,int map_running,int joining_pc);
/* Only call after the native challenge/session validation accepts a PC endpoint. */
int host_bind_validated(HostCore*,int slot,U32 ip,U32 port);
int host_lookup(const HostCore*,U32 ip,U32 port);
void host_drop(HostCore*,int slot);
int host_enter(HostCore*,int slot,__UINTPTR_TYPE__ thread,U32 generation);
int host_leave(HostCore*,__UINTPTR_TYPE__ thread,U32 generation);
int host_pc_scope(const HostCore*,__UINTPTR_TYPE__ thread);
int host_can_advertise(const HostCore*);
#endif
