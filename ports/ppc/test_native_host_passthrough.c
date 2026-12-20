/* Existing client tests run with hosting disabled, just as in normal modes. */
#include "host_runtime.h"
#include <string.h>
int test_host_scope;
int test_aim_projection;U8 test_aim_wire[68];
int aim_wire_command(const U8*s,U8*d){(void)s;if(!test_aim_projection)return 0;memcpy(d,test_aim_wire,68);return 1;}
int host_scope(void){return test_host_scope;}
int host_remote(const HostAdr*a){return a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53;}
int host_channel_enter(const void*c){(void)c;return 0;}
void host_scope_leave(int e){(void)e;}
void host_frame(void){}
void host_index_frame(void){}
int host_socket_get(HostAdr*a,HostMsg*m){(void)a;(void)m;return 0;}
int host_socket_send(int a,int b,const void*c,const HostAdr*d){(void)a;(void)b;(void)c;(void)d;return 0;}

int host_party_enabled(void){return 0;}
int test_host_party_scope;
int host_party_scope(void){return test_host_party_scope;}
U32 host_party_pause(void){U32 n=test_host_party_scope;test_host_party_scope=0;return n;}
void host_party_resume(U32 n){test_host_party_scope=n;}
U32 host_scope_pause(void){U32 n=test_host_scope;test_host_scope=0;return n;}
void host_scope_resume(U32 n){test_host_scope=n;}
int host_party_enter(void){return 0;}
void host_party_leave(int e){(void)e;}
int host_party_queue(const HostAdr*a,const U8*b,U32 n){(void)a;(void)b;(void)n;return 0;}
void host_party_frame(void){}

int host_party_frame_enter(void){return 0;}

void join_gates_frame(void){}
