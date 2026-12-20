#include "host_core.h"
void host_clear(HostCore*h){U32 token=h->next_token+1;U32 g=h->generation+1;if(!g)g=1;U8*p=(U8*)h;for(U32 i=0;i<sizeof(*h);++i)p[i]=0;h->generation=g;h->next_token=token?token:1;h->scope_slot=-1;}
int host_begin(HostCore*h,int optin,int lan,int mp,int running,int joining){
 if(h->depth)return 0;host_clear(h);if(!optin||!lan||!mp||!running||joining)return 0;h->enabled=1;return 1;
}
int host_lookup(const HostCore*h,U32 ip,U32 port){if(!h->enabled)return -1;for(int i=0;i<HOST_PEERS;++i)if(h->peers[i].used&&h->peers[i].generation==h->generation&&h->peers[i].ip==ip&&h->peers[i].port==port)return i;return -1;}
int host_bind_validated(HostCore*h,int slot,U32 ip,U32 port){
 if(!h->enabled||h->depth||slot<0||slot>=HOST_PEERS||!ip||ip==0xffffffffu||!port||port>65535)return 0;
 int existing=host_lookup(h,ip,port);if(existing>=0&&existing!=slot)return 0;
 HostPeer*p=h->peers+slot;if(p->used&&(p->ip!=ip||p->port!=port))return 0;
 if(!p->used){if(!++h->next_token)++h->next_token;p->token=h->next_token;}p->used=1;p->generation=h->generation;p->ip=ip;p->port=port;return 1;
}
void host_drop(HostCore*h,int slot){if(slot<0||slot>=HOST_PEERS)return;h->peers[slot].used=0;if(h->scope_slot==slot){h->depth=0;h->owner=0;h->scope_slot=-1;}}
int host_enter(HostCore*h,int slot,__UINTPTR_TYPE__ thread,U32 generation){
 if(!h->enabled||!thread||slot<0||slot>=HOST_PEERS||!h->peers[slot].used||h->peers[slot].generation!=h->generation||h->peers[slot].token!=generation)return 0;
 if(h->depth&&(h->owner!=thread||h->scope_slot!=slot||h->scope_generation!=generation))return 0;
 if(h->depth>=32)return 0;h->owner=thread;h->scope_slot=slot;h->scope_generation=generation;++h->depth;return 1;
}
int host_leave(HostCore*h,__UINTPTR_TYPE__ thread,U32 generation){
 if(!h->depth||h->owner!=thread||h->scope_generation!=generation)return 0;
 if(!--h->depth){h->owner=0;h->scope_slot=-1;}return 1;
}
int host_pc_scope(const HostCore*h,__UINTPTR_TYPE__ thread){return h->enabled&&h->depth&&h->owner==thread&&h->scope_slot>=0&&h->scope_slot<HOST_PEERS&&h->peers[h->scope_slot].used&&h->peers[h->scope_slot].generation==h->generation&&h->peers[h->scope_slot].token==h->scope_generation;}
int host_can_advertise(const HostCore*h){return h->enabled&&(h->ready&HOST_ALL)==HOST_ALL;}
