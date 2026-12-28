#include "unc_badges.h"
#include "host_runtime.h"
#include "host_usercmd.h"
extern void aim_command(U32,U32,const U8*);
extern volatile U32 active,session_modes;
extern int is_server_running(void);
extern void *OSGetCurrentThread(void),*Dvar_FindVar(const char*);
extern const char*Dvar_GetString(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*),OSReport(const char*,...);
extern void saved_host_packet(const HostAdr*,HostMsg*),saved_host_gamestate(U8*);
extern void host_stats_ensure(U8*);                                   /* F111, host_stats_runtime.c */
extern void saved_host_snapshot(U8*,HostMsg*,int,int);
extern void saved_host_command(HostMsg*,int,const U8*,U8*);
extern const char*saved_host_info_value(const char*,const char*);
extern void saved_host_settings(HostMsg*);
extern int host_settings_convert(const U8*,U8*,U8*),saved_compress(const U8*,int,U8*,int);
extern const U8 native_gametype_buffer[3072];
extern void native_short(HostMsg*,int),native_data(HostMsg*,const void*,int);
extern void host_command_from_cafe(const U8*,HostCmd*),host_command_to_cafe(const HostCmd*,U8*);
typedef struct {void*owner;U32 depth;struct Probe*probe;} Scope;
static Scope scopes[8];
static Scope*current(void){void*t=OSGetCurrentThread();for(int i=0;i<8;++i)if(__atomic_load_n(&scopes[i].owner,__ATOMIC_ACQUIRE)==t)return &scopes[i];return 0;}
static void reset_scope(void){Scope*s=current();if(s){s->probe=0;s->depth=0;__atomic_store_n(&s->owner,(void*)0,__ATOMIC_RELEASE);}}
static volatile U32 enabled;
static U32 packet_report_time,packet_error;
static U32 native_packets,native_type;
U32 host_commands,host_rejected,host_settings_sent,host_packets;
static U32 gamestates,snapshots;
extern U32 Sys_Milliseconds(void);extern void pc_log_write(void);
static void publish_number(const char*k,U32 v){char b[16],t[12];int n=0,j=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)b[j++]=t[--n];b[j]=0;Dvar_SetFromStringByName(k,b);}
int host_enabled(void){return __atomic_load_n(&enabled,__ATOMIC_ACQUIRE)!=0;}
int host_scope(void){if(!host_enabled())return 0;Scope*s=current();return s&&s->depth;}
int host_remote(const HostAdr*a){return a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53;}
static int enter(void){
 Scope*s=current();void*t=OSGetCurrentThread();
 if(!s){for(int i=0;i<8;++i){void*empty=0;if(__atomic_compare_exchange_n(&scopes[i].owner,&empty,t,0,__ATOMIC_ACQ_REL,__ATOMIC_RELAXED)){s=&scopes[i];s->probe=0;s->depth=0;break;}}}
 if(!s||s->depth>=32)return 0;++s->depth;return 1;
}
void host_scope_leave(int e){if(!e)return;Scope*s=current();if(s&&s->depth&&!--s->depth)__atomic_store_n(&s->owner,(void*)0,__ATOMIC_RELEASE);}
U32 host_scope_pause(void){Scope*s=current();if(!s)return 0;U32 n=s->depth;s->depth=0;return n;}
void host_scope_resume(U32 n){Scope*s=current();if(n&&s)s->depth=n;}
int host_channel_enter(const void*c){return host_enabled()&&host_remote((const HostAdr*)((const U8*)c+0x10))?enter():0;}
void host_frame(void){
 reset_scope();
 void*d=Dvar_FindVar("ub_unc_host");const char*s=d?Dvar_GetString(d):0;
 int requested=s&&s[0]=='1'&&!s[1];
 int running=is_server_running();
 int ok=requested&&!active&&(session_modes&2)&&!(session_modes&4)&&running;
 if(ok&&!host_enabled()){
  __atomic_store_n(&packet_report_time,Sys_Milliseconds()-1000u,__ATOMIC_RELAXED);
  __atomic_store_n(&packet_error,0,__ATOMIC_RELAXED);
 }
 __atomic_store_n(&enabled,(U32)ok,__ATOMIC_RELEASE);
 static U32 last,writes,previous;
 static U32 observed_request,observed_ok,observed_running,start_writes,start_time;
 if((requested||observed_request) && (observed_request!=(U32)requested||observed_ok!=(U32)ok||observed_running!=(U32)running||
    (start_writes<8&&(U32)(Sys_Milliseconds()-start_time)>=5000))){
  if(!observed_request&&requested)start_writes=0;
  observed_request=requested;observed_ok=ok;observed_running=running;start_time=Sys_Milliseconds();++start_writes;
  publish_number("ub_unc_host_modes",session_modes);publish_number("ub_unc_host_running",running);publish_number("ub_unc_host_enabled",ok);
  publish_number("ub_unc_host_native_packets",__atomic_load_n(&native_packets,__ATOMIC_RELAXED));
  publish_number("ub_unc_host_native_type",__atomic_load_n(&native_type,__ATOMIC_RELAXED));
  pc_log_write();
 }
 if(ok&&(U32)(Sys_Milliseconds()-last)>=5000){last=Sys_Milliseconds();
  publish_number("ub_unc_host_packets",host_packets);publish_number("ub_unc_host_commands",host_commands);
  publish_number("ub_unc_host_rejected",host_rejected);publish_number("ub_unc_host_settings",host_settings_sent);
  publish_number("ub_unc_host_gamestates",gamestates);publish_number("ub_unc_host_snapshots",snapshots);
  if(writes<12&&previous!=host_packets){previous=host_packets;++writes;pc_log_write();}
 }
}
extern int saved_host_frame(int,int);
extern void unc_award_host_frame(void);
int host_server_frame(int controller,int time){
 reset_scope();
 int result=saved_host_frame(controller,time);
 reset_scope();
 if(host_enabled())unc_award_host_frame();
 return result;
}
/* Windows NET_DirectXnaddr_NotRetail for server userinfo/configstrings only.
   A direct peer is routed on its existing game socket; this is the metadata
   the native XNAddrToString consumes, not a new connection or identity. */
extern int native_netadr_common(const HostAdr*,U8*,U32,void*);
int host_netadr_common(const HostAdr*a,U8*out,U32 size,void*security){
 if(host_enabled()&&host_remote(a)&&out&&size==37&&!security){
  for(unsigned i=0;i<37;++i)out[i]=0;
  out[0]='N';out[1]='D';out[2]='I';out[3]='R';
  return 1;
 }
 return native_netadr_common(a,out,size,security);
}
#include "probe.inc"
void host_packet(const HostAdr*a,HostMsg*m){
 if(!host_remote(a)){__atomic_fetch_add(&native_packets,1,__ATOMIC_RELAXED);__atomic_store_n(&native_type,a->type,__ATOMIC_RELAXED);}
 if(!host_enabled()){if(!host_remote(a)){U32 p=host_party_pause();saved_host_packet(a,m);host_party_resume(p);}return;}
 /* Loopback belongs to the Wii U local host. Every external UNC peer is PC. */
 if(!host_remote(a)){if(a->type==0||a->type==2){U32 n=host_scope_pause(),p=host_party_pause();saved_host_packet(a,m);host_party_resume(p);host_scope_resume(n);}return;}
 int e=enter();if(!e){++host_rejected;return;}++host_packets;
 /* Keep game qport parsing independent of an enclosing party frame. */
 U32 party=host_party_pause();
 U8*data=*(U8**)(m->bytes+8);U32 size=((U32*)m)[5];
 int sequenced=data&&size>=6&&!(data[0]==255&&data[1]==255&&data[2]==255&&data[3]==255);
 Scope *scope=current();Probe *previous=scope->probe;
 Probe *probe=0;
 U32 slot=8;
 if(sequenced&&__atomic_load_n(&probe_slots,__ATOMIC_RELAXED)<8)
  slot=__atomic_fetch_add(&probe_slots,1,__ATOMIC_RELAXED);
 int sample=0;U32 qport=0;
 if(sequenced){
  U32 now=Sys_Milliseconds(),last=__atomic_load_n(&packet_report_time,__ATOMIC_RELAXED);
  qport=(U32)data[4]|(U32)data[5]<<8;
  sample=slot<8||(now-last>=1000&&__atomic_compare_exchange_n(&packet_report_time,&last,now,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED));
  if(sample){publish_number("ub_host_wire_qport",qport);publish_number("ub_host_wire_size",size);}
 }
 if(slot<8){
  probe=&records[slot];probe->slot=slot;probe->raw_qport=(U32)data[4]|(U32)data[5]<<8;probe->wire=(U32)data[0]|(U32)data[1]<<8|(U32)data[2]<<16|(U32)data[3]<<24;
  probe->qport=probe->lookup=probe->state=probe->channel=probe->prev=probe->next=probe->serverid=probe->ack=probe->reliable=~0u;
 }
 scope->probe=probe;
 saved_host_packet(a,m);
 scope->probe=previous;
 if(probe){probe->cursor=((U32*)m)[7];probe_save(probe);}
 if(sequenced){
  U32 error=((U32*)m)[0]!=0;
  int changed=error!=__atomic_load_n(&packet_error,__ATOMIC_RELAXED);
  if(changed){__atomic_store_n(&packet_error,error,__ATOMIC_RELAXED);if(!sample){publish_number("ub_host_wire_qport",qport);publish_number("ub_host_wire_size",size);}}
  if(sample||changed){publish_number("ub_host_packet_read",((U32*)m)[7]);publish_number("ub_host_packet_overflow",error);}
  if(changed&&error)pc_log_write();
 }
 host_party_resume(party);host_scope_leave(e);
}
void host_gamestate(U8*c){
 int pc=host_enabled()&&host_remote((HostAdr*)(c+0x28));int e=pc?enter():0;
 if(pc&&!e)return;if(pc){host_stats_ensure(c);++gamestates;Probe*p=probe_current();if(p)p->gamestate=1;}U32 n=pc?0:host_scope_pause();saved_host_gamestate(c);host_scope_resume(n);host_scope_leave(e);
 if(host_enabled())unc_badge_sv_gamestate();
}
void host_snapshot(U8*c,HostMsg*m,int a,int b){
 int pc=host_enabled()&&host_remote((HostAdr*)(c+0x28));int e=pc?enter():0;
 if(pc&&!e){*(U32*)m=1;return;}if(pc)++snapshots;U32 n=pc?0:host_scope_pause();saved_host_snapshot(c,m,a,b);host_scope_resume(n);host_scope_leave(e);
}
static int eq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
const char*host_info_value(const char*i,const char*k){
 const char*v=saved_host_info_value(i,k);
 /* Preserve native protocol validation; translate only the compatible protocol. */
 if(host_scope()&&eq(k,"protocol")&&eq(v,"2091"))return "2079";
 return v;
}
void host_command(HostMsg*m,int key,const U8*from,U8*to){
 if(!host_scope()){saved_host_command(m,key,from,to);return;}
 U32*w=(U32*)m;HostCmd a,b;
 host_command_from_cafe(from,&a);
 HostReader r={*(const U8**)(m->bytes+8),w[5],w[7],w[8],w[0]};
 /* The native server decompresses packets to one contiguous message. Reject
    an unexpected split buffer instead of reading past the first allocation. */
 if(w[6]||!host_read_pc_command(&r,(U32)key,&a,&b)){
  ++host_rejected;w[0]=1;for(int i=0;i<68;++i)to[i]=from[i];return;
 }
 host_command_to_cafe(&b,to);aim_command(5,~0u,to);w[7]=r.read;w[8]=r.bit;++host_commands;
}
void host_settings(HostMsg*m){
 if(!host_scope()&&!host_party_scope()){saved_host_settings(m);return;}
 U8 out[3072],scratch[3072],compressed[3072];
 int n=host_settings_convert(native_gametype_buffer,out,scratch);
 if(n<=0||(n=saved_compress(out,n,compressed,3072))<=0||n>3072){
  *(U32*)m=1;++host_rejected;OSReport("[UNC host] settings conversion/compression rejected\n");return;
 }
 native_short(m,n);native_data(m,compressed,n);++host_settings_sent;
}

extern int saved_host_rawudp(void),saved_host_lan_checksum(int,unsigned long long*);
/* Party framing uses raw UDP, but PC game channels carry qport. A game
 * packet can run inside a party frame: game scope must take precedence. */
int host_rawudp(void){return host_scope()?0:(host_party_scope()?1:saved_host_rawudp());}
int host_lan_checksum(int slot,unsigned long long*out){
 if(!host_scope())return saved_host_lan_checksum(slot,out);
 /* PC LAN gamestate carries a zero platform-specific checksum. Its ordinary
    getchallenge/connect validation is still performed by SV_DirectConnect. */
 *out=0;return 1;
}

extern void saved_host_begin(U8*,HostMsg*,U8*,int),saved_host_end(U8*,HostMsg*),saved_host_send(HostMsg*,U8*,int);
void host_begin_snapshot(U8*c,HostMsg*m,U8*b,int z){
 /* Refused: the native begin never initialises m, so empty it and mark it overflowed rather than leave stack garbage. */
 int pc=host_enabled()&&host_remote((HostAdr*)(c+0x28));int e=pc?enter():0;if(pc&&!e){U32*w=(U32*)m;for(int i=0;i<9;++i)w[i]=0;w[0]=1;return;}
 U32 n=pc?0:host_scope_pause();saved_host_begin(c,m,b,z);host_scope_resume(n);host_scope_leave(e);
}
void host_end_snapshot(U8*c,HostMsg*m){
 int pc=host_enabled()&&host_remote((HostAdr*)(c+0x28));int e=pc?enter():0;if(pc&&!e){*(U32*)m=1;return;}
 U32 n=pc?0:host_scope_pause();saved_host_end(c,m);host_scope_resume(n);host_scope_leave(e);
}
void host_send_message(HostMsg*m,U8*c,int z){
 int pc=host_enabled()&&host_remote((HostAdr*)(c+0x28));int e=pc?enter():0;if(pc&&!e)return;
 if(pc&&!((U32*)m)[2]){host_scope_leave(e);return;}
 U32 n=pc?0:host_scope_pause();saved_host_send(m,c,z);host_scope_resume(n);host_scope_leave(e);
}
extern void saved_host_snapshot_job(void*);
void host_snapshot_job(void*job){reset_scope();saved_host_snapshot_job(job);reset_scope();}

extern U32 pc_crc(void);
extern int native_session_zm(void);
const char*host_connect_info(const char*i,const char*k){
 const char*v=host_info_value(i,k);
 void*d=Dvar_FindVar("ub_unc_host");const char*on=d?Dvar_GetString(d):0;
 if(on&&on[0]=='1'&&!on[1]){
  if(eq(k,"protocol"))Dvar_SetFromStringByName("ub_host_connect_protocol",v);
  if(eq(k,"netfieldchk")){Dvar_SetFromStringByName("ub_host_connect_crc",v);publish_number("ub_host_connect_expected_crc",pc_crc());}
  if(eq(k,"sessionmode")){Dvar_SetFromStringByName("ub_host_connect_mode",v);publish_number("ub_host_connect_expected_mode",native_session_zm());}
  publish_number("ub_host_connect_pc_scope",host_scope()!=0);pc_log_write();
 }
 return v;
}
