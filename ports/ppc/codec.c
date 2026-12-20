#include "host_runtime.h"
#include "schema.h"
#include "event_wire.h"
#include "perf_c.h"
typedef struct {U8 bytes[64];} Msg;
typedef struct {U32 ip;unsigned short port,tag;U32 type,netid;unsigned short protocol,tag2;} Adr;
extern volatile U32 active,stage;
extern int join_local;
extern void *OSGetCurrentThread(void);
extern short saved_bigshort(short);extern U32 saved_biglong(U32);extern unsigned long long saved_big64(unsigned long long);
extern void saved_writepacket(int),saved_resend(int),saved_usercmd(Msg*,int,const U8*,const U8*,int);
extern int saved_nextfragment(void*);
extern int saved_packet(int,const Adr*,Msg*,int,int),saved_commonaddr(Adr*,const U8*,const void*);
extern const List*saved_fieldlist(int,int);
extern void saved_info(char*,const char*,const char*),saved_field(Msg*,int,const U8*,U8*,const Field*,int,int);
extern U32 saved_crc(void);
extern void *Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);
extern void native_bit0(Msg*),native_bit1(Msg*),native_bits(Msg*,int,int),native_byte(Msg*,int),native_long(Msg*,int);
extern void native_key(Msg*,int,int,int,int),native_keybit(Msg*,int,int,int),native_keybyte(Msg*,int,int,int),native_keyshort(Msg*,int,int,int);
/* Context belongs to one engine thread; never change global swap tables or
   the stock field descriptors. Network callbacks on other threads chain stock. */
static void *owner;static U32 depth;
U32 pc_biglong(U32);
U32 pc_codec_preferred;
#include "wire_callers.inc"
static int wire_address(U32 pc){
 U32 first=0,end=sizeof(wire_callers)/sizeof(*wire_callers);
 while(first<end){
  U32 mid=first+(end-first)/2;
  if(pc<wire_callers[mid][0])end=mid;
  else if(pc>=wire_callers[mid][1])first=mid+1;
  else return 1;
 }
 return 0;
}
static int wire_caller(const void*return_address){
 U32 slide=(U32)(__UINTPTR_TYPE__)pc_biglong-pc_codec_preferred;
 return wire_address((U32)(__UINTPTR_TYPE__)return_address-slide);
}
static int context(void){return (depth&&(active||host_party_scope())&&owner==OSGetCurrentThread())||host_scope();}
int pc_scope_enter(void){void*t=OSGetCurrentThread();if(depth&&owner!=t)return 0;owner=t;++depth;return 1;}
/* The owner is cleared when the last level is left, so only a thread that holds the scope can reset it. */
void pc_scope_leave(int entered){if(entered&&depth&&!--depth)owner=0;}
U32 pc_scope_kept;
extern void pc_snapshot_reset(void);
void pc_codec_reset(void){if(depth&&owner==OSGetCurrentThread()){depth=0;owner=0;}if(!active||stage!=2)pc_snapshot_reset();}
void pc_codec_frame(void){if(active&&stage==2){if(depth&&owner==OSGetCurrentThread())++pc_scope_kept;return;}pc_codec_reset();}
extern int pc_settings_body(Msg*);
int pc_settings_read(Msg*m){int e=active&&stage==2?pc_scope_enter():0;int r=pc_settings_body(m);pc_scope_leave(e);return r;}
short pc_bigshort(short v){return context()&&wire_caller(__builtin_return_address(0))?(short)__builtin_bswap16((unsigned short)v):saved_bigshort(v);}
U32 pc_biglong(U32 v){return context()&&wire_caller(__builtin_return_address(0))?__builtin_bswap32(v):saved_biglong(v);}
unsigned long long pc_big64(unsigned long long v){return context()&&wire_caller(__builtin_return_address(0))?__builtin_bswap64(v):saved_big64(v);}
extern U8 *pc_client_connections,*pc_client_actives;
extern const char*pc_config_string(int);
extern U32 Sys_Milliseconds(void);
extern void Dvar_SetFromStringByName(const char*,const char*),pc_log_write(void);
static void join_number(const char*k,U32 n){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
static void join_header_diagnostics(int local){
 static U32 last;U32 now=Sys_Milliseconds();if(now-last<5000)return;last=now;
 if(!pc_client_connections||!pc_client_actives||local<0||local>=4)return;
 const U8*c=pc_client_connections+local*0x358a8,*a=pc_client_actives+local*0x8c840;
 join_number("ub_join_local_serverid",*(const U32*)(a+0x2abc));
 join_number("ub_join_message_ack",*(const U32*)(c+0x4340));
 join_number("ub_join_reliable_ack",*(const U32*)(c+0x4344));
 join_number("ub_join_channel_qport",*(const U32*)(c+0x24374));
 const char*id=pc_config_string(3);char b[24];int i=0;while(id&&id[i]>='0'&&id[i]<='9'&&i<20){b[i]=id[i];++i;}b[i]=0;
 Dvar_SetFromStringByName("ub_join_config_serverid",id&&id[i]==0&&i?b:"invalid_or_empty");
}
extern U8 client_ui[];
/* Configstring3 is the native/PC authoritative game-state ID. Re-establish
   the outgoing copy after client initialization, only for a loaded UNC join. */
static void join_sync_serverid(int local){
 if(!active||stage!=2||local!=join_local||local<0||local>=4||!pc_client_connections||!pc_client_actives)return;
 U32 state=*(const U32*)(client_ui+local*0x464+8);
 if(state<8||state>10)return;
 U8*c=pc_client_connections+local*0x358a8;
 if(!*(const U32*)(c+0x4340))return;
 const char*s=pc_config_string(3);if(!s||!*s)return;
 U32 id=0;int n=0;
 while(*s){if(*s<'0'||*s>'9'||++n>3)return;id=id*10+(U32)(*s++-'0');if(id>255)return;}
 U32*slot=(U32*)(pc_client_actives+local*0x8c840+0x2abc);
 if(*slot!=id){*slot=id;Dvar_SetFromStringByName("ub_join_serverid_sync","configstring3");}
}
void pc_writepacket(int local){if(active&&stage==2&&local==join_local){join_sync_serverid(local);join_header_diagnostics(local);}int e=active&&stage==2&&local==join_local?pc_scope_enter():0;PERF_BEGIN(write);saved_writepacket(local);PERF_END(write,PS_WRITE_PACKET);pc_scope_leave(e);}
void pc_stats_pump(int local){
 static U32 last,pumps;U32 now=Sys_Milliseconds();
 if(!active||stage!=2||local!=join_local||local<0||local>=4||!pc_client_connections||*(U32*)(client_ui+local*0x464+8)!=7)return;
 if(now-last<100)return;last=now;
 join_number("ub_stats_pump_calls",++pumps);
 U8*c=pc_client_connections+local*0x358a8;
 join_number("ub_stats_last_packet_sent",*(U32*)(c+8));
 join_number("ub_stats_client_flags",*(U32*)(client_ui+local*0x464));
 int e=pc_scope_enter();if(!e)return;saved_resend(local);pc_scope_leave(e);
}
void pc_resend(int local){
 int remote=active&&stage==2&&local==join_local;
 /* A host party frame may call local connection setup while its outgoing
    party serialization scope is PC. The console's own client is native. */
 U32 h=remote?0:host_scope_pause(),p=remote?0:host_party_pause();
 int e=remote?pc_scope_enter():0;saved_resend(local);pc_scope_leave(e);
 if(!remote){host_party_resume(p);host_scope_resume(h);}
}
int pc_nextfragment(void*channel){
 const Adr*a=(const Adr*)((const U8*)channel+0x10);
 int e=active&&stage==2&&a->type==3&&a->tag==0x5542&&a->tag2==0x4443?pc_scope_enter():0;
 int h=host_channel_enter(channel);int result=saved_nextfragment(channel);host_scope_leave(h);pc_scope_leave(e);return result;
}
extern U32 pc_realtime;
static U32 packet_liveness_updates,packet_native_after;
static U32 packet_calls,packet_ok,packet_clock_updates,packet_last_wall,packet_result,packet_last_before,packet_last_after,packet_flags,packet_ack_before,packet_ack_after;
int pc_packet(int local,const Adr*from,Msg*msg,int time,int dummy){
 int e=active&&from->type==3&&from->tag==0x5542&&from->tag2==0x4443?pc_scope_enter():0;
 U8*c=0;U32 before=0,ack=0,sequence=0;int sequenced=0;
 if(e&&stage==2&&local==join_local&&local>=0&&local<4&&pc_client_connections){
  c=pc_client_connections+local*0x358a8;before=*(U32*)(c+0xc);ack=*(U32*)(c+0x4340);sequence=*(U32*)(c+0x2435c);
  if(msg&&*(U32*)((U8*)msg+0x14)>=4){const U8*d=*(const U8**)((U8*)msg+8);sequenced=d&&!(d[0]==255&&d[1]==255&&d[2]==255&&d[3]==255);}
 }
 int r=saved_packet(local,from,msg,time,dummy);
 if(c&&active&&stage==2&&local==join_local&&pc_client_connections&&c==pc_client_connections+local*0x358a8){
  packet_native_after=*(U32*)(c+0xc);
  U32 state=*(U32*)(client_ui+local*0x464+8),next=*(U32*)(c+0x2435c),next_ack=*(U32*)(c+0x4340);
  /* UNC liveness is proven by native netchan AND message-parser progress.
   * Do not clear hostCompromised, bypass parser errors or invent keepalives.
   * Native modes retain their original compromised-host timeout policy. */
  if(r==1&&sequenced&&state>=6&&state<=10&&!*(U32*)msg&&next>sequence&&next_ack>ack&&next_ack==next&&c[0x2434f]){
   *(U32*)(c+0xc)=pc_realtime;++packet_liveness_updates;
  }
  packet_calls++;packet_last_wall=Sys_Milliseconds();packet_result=(U32)r;
  packet_last_before=before;packet_last_after=*(U32*)(c+0xc);
  packet_flags=c[0x2434f];packet_ack_before=ack;packet_ack_after=*(U32*)(c+0x4340);
  if(r)packet_ok++;if(packet_last_after!=before)packet_clock_updates++;
 }
 pc_scope_leave(e);return r;
}
const List*pc_fieldlist(int type,int demo){
 if(context()&&!demo){if(type<0)type=0;if(type>21)type=21;return &pc_entity_lists[type];}
 return saved_fieldlist(type,demo);
}
U32 pc_crc(void){if(host_scope()||host_party_scope())return pc_schema_cold_crc;return context()?(selected_schema_crc?selected_schema_crc:pc_schema_crc):saved_crc();}
static int eq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static void decimal(char*b,U32 v){char t[12];int n=0,j=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)b[j++]=t[--n];b[j]=0;}
extern int unc_migrate_proof(const char*,char*),unc_migrate_capability(char*);extern void unc_migrate_note_xuid(const char*);   /* F127: the host-migration follower (unc_migrate_game.c) */
void pc_info(char*info,const char*key,const char*value){
 if(context()){
  if(eq(key,"protocol"))value="2091";
  if(eq(key,"netfieldchk")){char b[16];decimal(b,host_scope()?pc_schema_cold_crc:(selected_schema_crc?selected_schema_crc:pc_schema_crc));saved_info(info,key,b);return;}
  /* F127: a reconnect to the new host of a migrated match proves itself against the challenge that host just gave */
  /* F129: every connect to a Windows host says what this build can do in a migration (only with the switch on) */
  if(eq(key,"challenge")){char proof[33],cap[8];saved_info(info,key,value);if(unc_migrate_capability(cap))saved_info(info,"uncMigCap",cap);if(unc_migrate_proof(value,proof))saved_info(info,"uncMigToken",proof);return;}
  if(eq(key,"xuid")){unc_migrate_note_xuid(value);void*d=Dvar_FindVar("ub_pc_steamid");const char*s=d?Dvar_GetString(d):0;
   if(s&&*s){U32 i=0;while(s[i]>='0'&&s[i]<='9'&&i<20)++i;if(!s[i]&&i)saved_info(info,"steamid",s);}
  }
 }saved_info(info,key,value);
}
static U32 entity_read_depth;
void pc_field(Msg*m,int time,const U8*from,U8*to,const Field*f,int n,int xor){
 int scoped=context();
 U8 previous[320];const U8*input=from;
 int event=scoped&&f->bits==-94&&(f->size==1||f->size==4);
 int etype=scoped&&!entity_read_depth&&f->offset==216&&f->size==2&&eq(f->name,"eType");
 /* eType deltas refer to the PC baseline; retained snapshots use native
    event IDs. Event-array entries (-94) are absolute byte values. */
 if(etype&&from){for(int i=0;i<320;++i)previous[i]=0;*(unsigned short*)(previous+216)=(unsigned short)event_type_to_pc(*(const unsigned short*)(from+216));input=previous;}
 saved_field(m,time,input,to,f,n,xor);
 if(event){if(f->size==1)to[f->offset]=(U8)event_from_pc(to[f->offset]);else *(U32*)(to+f->offset)=event_from_pc(*(U32*)(to+f->offset));}
 if(etype)*(unsigned short*)(to+216)=(unsigned short)event_type_from_pc(*(unsigned short*)(to+216));
}
/* Entity header eType is read directly, outside MSG_ReadDeltaField.
 * Translate scratch baselines and complete output, including unchanged copies.
 * Keep event-array conversion in the field hook: those are independent values. */
extern int saved_read_entity(Msg*,int,const U8*,U8*,U32,int,int,int);
int pc_read_entity(Msg*m,int time,const U8*from,U8*to,U32 number,int bits,int mode,int client){
 if(!context())return saved_read_entity(m,time,from,to,number,bits,mode,client);
 U32 scratch[64];U8*wire=(U8*)scratch;const U8*input=from;
 U8 neighbor=from?from[247]:to[247];
 if(from){unsigned short type=*(const unsigned short*)(from+216);
  unsigned short translated=(unsigned short)event_type_to_pc(type);
  if(translated!=type){for(int i=0;i<256;++i)wire[i]=from[i];*(unsigned short*)(wire+216)=translated;input=wire;}
 }
 ++entity_read_depth;int removed=saved_read_entity(m,time,input,to,number,bits,mode,client);--entity_read_depth;
 /* All 22 PC and Cafe descriptors encode un1 at 246 as one byte. The
    decoder owns that byte. Byte 247 is an unrelated Cafe neighbor. */
 if(!removed&&!*(U32*)m){U32 raw=*(unsigned short*)(to+216);*(unsigned short*)(to+216)=(unsigned short)event_type_from_pc(raw);to[247]=neighbor;}
 return removed;
}
int pc_commonaddr(Adr*out,const U8*bytes,const void*id){
 if(context()){
  extern int pc_party_address(Adr*,const U8*);
  if(pc_party_address(out,bytes))return 1;
  /* Raw direct traffic has no DW endpoint. Do not feed PC platform blobs
     into Cafe's router. Peer voice/DW addresses are unavailable in this test. */
  U8*p=(U8*)out;for(int i=0;i<20;++i)p[i]=0;out->type=1;return 0;
 }return saved_commonaddr(out,bytes,id);
}
static U32 word(const U8*p,int o){return *(const U32*)(p+o);}
static int half(const U8*p,int o){return *(const short*)(p+o);}
/* PC source 00674060: full delta encoding, using Cafe usercmd storage.
   The upmove slot exists at 38 but native Cafe never serializes it. */
extern void aim_command(U32,U32,const U8*);
extern int aim_wire_command(const U8*,U8*);
void pc_usercmd(Msg*m,int key,const U8*from,const U8*to,int force){
 if(!context()){aim_command(3,(U32)join_local,to);saved_usercmd(m,key,from,to,force);return;}
 U8 wire[68];int projected=aim_wire_command(to,wire);if(projected)to=wire;
 int explicit_aim=projected||from[50]==0; /* Includes switching from Wii Remote to pad. */
 aim_command(3,(U32)join_local,to);
 U32 delta=word(to,0)-word(from,0);if(delta<256){native_bit1(m);native_byte(m,(int)delta);}else{native_bit0(m);native_long(m,(int)word(to,0));}
 native_keybit(m,key,1,1);native_keybit(m,key,1,1);
 native_keybit(m,key,(int)(word(to,4)>>31),1);
 /* Explicit values avoid comparing projected angles against native camera history. */
 native_keyshort(m,key,explicit_aim?((int)word(to,12)^65535):(int)word(from,12),(int)word(to,12));native_keyshort(m,key,explicit_aim?((int)word(to,16)^65535):(int)word(from,16),(int)word(to,16));
 for(int off=36;off<=40;++off)native_keybyte(m,key,off==38?0:explicit_aim&&off<=37?(to[off]^255):(signed char)from[off],off==38?0:(signed char)to[off]);
 native_keyshort(m,key,0,0);
 native_keyshort(m,key,half(from,56),half(to,56));native_keyshort(m,key,half(from,58),half(to,58));
 int ka=(int)word(to,0)^key;native_keyshort(m,ka,(int)word(from,20),(int)word(to,20));
 for(int off=4;off<=8;off+=4)native_key(m,ka,(int)word(from,off),(int)word(to,off),32);
 for(int off=24;off<=32;off+=4)native_key(m,ka,(int)word(from,off),(int)word(to,off),26);
 if(word(to,4)&0x8000){for(int off=60;off<=62;++off)native_keybyte(m,ka,from[off],to[off]);}
 /* Sending the explicit charge block is legal even when both values are unchanged. */
 native_bit1(m);native_key(m,ka,half(from,52),half(to,52),10);native_key(m,ka,from[54],to[54],8);
 if(word(to,8)&0x1000)native_key(m,ka,half(from,64),half(to,64),16);
}

int pc_codec_active(void){return context();}

/* Native CL_PacketEvent stores cls.realtime at clc+0xc; CL_CheckTimeout reads
   the same clock and clientActive+0x48. Observe before the native drop clears
   them. Only accepted UNC packets may refresh the clock; timeout duration and
   stock connection paths are unchanged. */
extern U32 pc_realtime;
extern float Dvar_GetFloat(const void*);
extern void saved_check_timeout(int),pc_preserve_timeout(void);extern int unc_migrate_hold(int),unc_migrate_outer(int);
extern void host_weapon_refusal_frame(void);   /* F135, weapon_table.c */
void pc_check_timeout(int local){
 static U32 last;
 /* F135: a UNC host's weapon-table refusal, kept while the game started, is raised here: between frames, where the game's own
    CL_CheckTimeout raises its drop errors */
 host_weapon_refusal_frame();
 if(active&&stage==2&&local==join_local&&local>=0&&local<4&&pc_client_connections&&pc_client_actives){
  U8*c=pc_client_connections+local*0x358a8,*a=pc_client_actives+local*0x8c840;
  U32 count=*(U32*)(a+0x48),now=Sys_Milliseconds();
  if(count>=5||(U32)(now-last)>=1000){
   last=now;
   join_number("ub_packet_liveness_updates",packet_liveness_updates);join_number("ub_packet_native_after",packet_native_after);
   join_number("ub_packet_calls",packet_calls);join_number("ub_packet_ok",packet_ok);
   join_number("ub_packet_clock_updates",packet_clock_updates);join_number("ub_packet_last_wall",packet_last_wall);
   join_number("ub_packet_result",packet_result);join_number("ub_packet_before",packet_last_before);
   join_number("ub_packet_after",packet_last_after);join_number("ub_packet_flag",packet_flags);
   join_number("ub_packet_ack_before",packet_ack_before);join_number("ub_packet_ack_after",packet_ack_after);
   join_number("ub_timeout_host_flag",c[0x2434f]);
   join_number("ub_timeout_realtime",pc_realtime);
   join_number("ub_timeout_last_packet",*(U32*)(c+0xc));
   join_number("ub_timeout_age",pc_realtime-*(U32*)(c+0xc));
   join_number("ub_timeout_count",count);
   join_number("ub_timeout_state",*(U32*)(client_ui+local*0x464+8));
   join_number("ub_timeout_migration",*(U32*)(client_ui+local*0x464+0x10));
   join_number("ub_timeout_ack",*(U32*)(c+0x4340));
   void*d=Dvar_FindVar("cl_timeout");join_number("ub_timeout_limit_ms",d?(U32)(Dvar_GetFloat(d)*1000.0f):0);
   d=Dvar_FindVar("cl_connectTimeout");join_number("ub_timeout_connect_limit_ms",d?(U32)(Dvar_GetFloat(d)*1000.0f):0);
   pc_log_write();if(count==5)pc_preserve_timeout();
  }
 }
 /* F130: while a host-migration election is open the game's connection timeout is not judged (unc_migrate_game.c) */
 /* F131: the migration steps that change the game run here, between frames (CL_Frame is called by Com_Frame only); a frame
    that reconnected does not judge the timeout of the connection it just left */
 if(unc_migrate_outer(local))return;
 if(unc_migrate_hold(local))return;
 saved_check_timeout(local);
}
