#include "host_runtime.h"
#include "voice_wire.h"
extern volatile U32 active,stage;
extern HostAdr peer;extern int join_local;
extern U8 *host_clients;
extern void *voice_session(void);
extern int voice_host(void*),voice_our_slot(int,void*),client_controller(int),client_network(int);
extern int party_registered(void*,int),voice_should_send(void*,int,int);
extern void saved_voice_routes(void*,int,int,U32*),saved_voice_write(int);
extern int saved_voice_send(void*,int,int,int,HostMsg*,int);
extern void native_voice_packet(int,HostMsg*),native_voice_test(int,HostMsg*),MSG_Init(HostMsg*,U8*,int);
extern int dc_send(int,int,const void*,const HostAdr*);
extern U32 Sys_Milliseconds(void);extern void Dvar_SetFromStringByName(const char*,const char*);
extern void *Dvar_FindVar(const char*);extern int Dvar_GetInt(const void*);extern void pc_log_write(void);
extern U8 voice_capture[];
static U32 lock,role,last_role,last_ip,last_port,last_report;
static void*last_session;
static U32 sent,received,rejected,queued,delivered,routes,captured,send_failed;
typedef struct {U32 clock,last,hi,lo,window,frames;} Stream;
static Stream streams[18];
typedef struct {U32 n;HostAdr from;U8 body[1259];} Pending;
static Pending queue[16];static U32 head,tail;
static int mode(void){return active&&(stage==2||stage==3)?1:(host_enabled()||host_party_enabled())?2:0;}
static int enter(void){return !__atomic_exchange_n(&lock,1,__ATOMIC_ACQUIRE);}
static void leave(void){__atomic_store_n(&lock,0,__ATOMIC_RELEASE);}
static void num(const char*k,U32 n){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
/* Game server client addresses are authoritative; never substitute default
 * port 4976 for a PC's actual ephemeral endpoint. */
static int host_address(int slot,HostAdr*out){
 if(slot<0||slot>=18)return 0;
 if(host_party_enabled()){
  extern U8 native_lobby[];HostAdr*a=(HostAdr*)(native_lobby+0x208+(U32)slot*320+0x94);
  if(host_remote(a)&&a->ip&&a->port&&a->netid<4){*out=*a;return 1;}
 }
 if(!host_enabled()||!host_clients)return 0;
 void*d=Dvar_FindVar("sv_maxclients");int max=d?Dvar_GetInt(d):0;
 if(max<1||max>18||slot>=max)return 0;
 U8*c=host_clients+(U32)slot*0x4e100;
 if(*(U32*)c<=4)return 0;HostAdr*a=(HostAdr*)(c+0x28);
 if(!host_remote(a)||!a->ip||!a->port||a->netid>3)return 0;*out=*a;return 1;
}
static int identity(int r,void*s,int slot,const HostAdr*a){
 if(slot<0||slot>=18||!s||!party_registered(s,slot))return 0;
 if(r==1)return a->tag==0x5542&&a->tag2==0x4443&&a->ip==peer.ip&&a->port==peer.port;
 HostAdr expected;return r==2&&host_remote(a)&&host_address(slot,&expected)&&expected.ip==a->ip&&expected.port==a->port&&expected.netid==a->netid;
}
/* Called only after envelope checksum/source validation. No engine/session
 * mutation on a socket thread. Recognized malformed voice is consumed. */
int pc_voice_receive(const HostAdr*a,const U8*p,U32 n){
 int r=mode();if((!active&&!r)||n<6||p[0]!=255||p[1]!=255||p[2]!=255||p[3]!=255||!voice_kind(p+4,n-4))return 0;
 if(!r)return 1; /* Never expose PC voice frames to the native decoder during transition. */
 if(!enter())return 1;
 if(n>1259||head-tail>=16){++rejected;leave();return 1;}
 Pending*q=&queue[head&15];q->from=*a;q->n=n-4;
 for(U32 i=0;i<q->n;++i)q->body[i]=p[i+4];++head;++queued;leave();return 1;
}
void pc_voice_reset(void){
 if(!enter())return;head=tail=0;for(int i=0;i<18;++i)streams[i]=(Stream){0};last_role=0;last_session=0;leave();
}
void pc_voice_routes(void*s,int local,int me,U32*out){
 int r=mode();if(!r||s!=voice_session()){saved_voice_routes(s,local,me,out);return;}
 for(int i=0;i<18;++i)out[i]=0;routes=0;
 if(me<0||me>=18)return;
 int host=voice_host(s);if(r==1&&(host<0||host>=18||host==me))return;
 for(int i=0;i<18;++i){
  if(i==me||!party_registered(s,i)||!voice_should_send(s,local,i))continue;
  HostAdr a;if(r==2&&!host_address(i,&a))continue;
  out[r==1?host:i]|=1u<<i;++routes;
 }
}
int pc_voice_send(void*s,int local,int source,int slot,HostMsg*m,int type){
 int r=mode();if(!r||s!=voice_session())return saved_voice_send(s,local,source,slot,m,type);
 U8*body=*(U8**)(m->bytes+8);U32 n=*(U32*)(m->bytes+0x14);
 if(!body||!voice_kind(body,n))return saved_voice_send(s,local,source,slot,m,type);
 if(*(U32*)m||local<0||local>=4||slot<0||slot>=18||!party_registered(s,slot))return 0;
 HostAdr dest;
 if(r==1){if(slot!=voice_host(s)||local!=join_local)return 0;dest=peer;dest.netid=0;}
 else if(!host_address(slot,&dest))return 0;
 U8 packet[1264];for(int i=0;i<4;++i)packet[i]=255;U32 clock=0;
 int size=voice_convert(packet+4,1255,body,n,0,&clock);
 if(size<0){++rejected;return 0;}
 /* v/vt belong to the remote local client, never NS_SERVER. The transport
 * recalculates the checksum over the converted body. */
 int ok=dc_send(client_network(local),size+4,packet,&dest);
 if(ok)++sent;else ++send_failed;return ok;
}
void pc_voice_write(int local){
 if(mode()&&local>=0&&local<4){U32 n=*(U32*)(voice_capture+(U32)local*0xa30+0xa28);if(n<=10)captured+=n;}
 saved_voice_write(local);
}
void pc_voice_frame(void){
 int r=mode();void*s=r?voice_session():0;
 if(!enter())return;
 if((U32)r!=last_role||s!=last_session||(r==1&&(last_ip!=peer.ip||last_port!=peer.port))){
  head=tail=0;for(int i=0;i<18;++i)streams[i]=(Stream){0};
  last_role=r;last_session=s;last_ip=peer.ip;last_port=peer.port;
 }
 leave();role=r;
 /* Main thread: validate against live registered identities before native
 * mute, playback and forwarding handlers receive any expanded data. */
 for(int budget=0;r&&budget<16;++budget){Pending p;
  if(!enter())break;if(tail==head){leave();break;}p=queue[tail&15];++tail;leave();
  int kind=voice_kind(p.body,p.n),slot=kind==2?(p.n==4?p.body[3]:18):(p.n>=8?p.body[2]:18);
  if(!identity(r,s,slot,&p.from)){++rejected;continue;}
  Stream*t=&streams[slot];U8*u=(U8*)s+0x68+slot*0x58;
  U32 hi=*(U32*)(u+8),lo=*(U32*)(u+12),now=Sys_Milliseconds();
  if(!hi&&!lo){++rejected;continue;}
  if(t->hi!=hi||t->lo!=lo){*t=(Stream){0};t->hi=hi;t->lo=lo;}
  U32 next=t->clock;if(t->last&&(U32)(now-t->last)>100)next+=((now-t->last)/20)*20;
  /* Native CL_VoicePacket's forwarding scratch is 1260 bytes. */
  U8 native[1260];int size=voice_convert(native,1255,p.body,p.n,1,&next);
  if(size<0){++rejected;continue;}
  if(now-t->window>=1000){t->window=now;t->frames=0;}
  U32 count=kind==1?p.body[7]:1;if(t->frames+count>75){++rejected;continue;}t->frames+=count;
  t->clock=next;t->last=now;++received;
  HostMsg msg={0};MSG_Init(&msg,native,size);*(U32*)(msg.bytes+0x14)=size;
  /* Wii U msg_t: 0x18 splitSize, 0x1c byte readcount, 0x20 bit cursor.
   * MSG_Init supplies null splitData. Never advertise a nonexistent split buffer.
   * The v/vt command has already been consumed; both cursors are byte aligned. */
  *(U32*)(msg.bytes+0x18)=0;*(U32*)(msg.bytes+0x1c)=kind==1?2:3;
  *(U32*)(msg.bytes+0x20)=0;
  if(kind==1){native_voice_packet(r==1?join_local:0,&msg);++delivered;}
  else native_voice_test(r==1?join_local:0,&msg);
 }
 U32 now=Sys_Milliseconds();if(now-last_report<1000)return;last_report=now;
 Dvar_SetFromStringByName("ub_voice_status",r==1?"unc_client_native_codec_pc_frames":r==2?"unc_host_native_codec_pc_frames":"native_passthrough");
 num("ub_voice_captured",captured);num("ub_voice_tx",sent);num("ub_voice_rx",received);num("ub_voice_queued",queued);
 num("ub_voice_rejected",rejected);num("ub_voice_routes",routes);num("ub_voice_playback_packets",delivered);num("ub_voice_send_failed",send_failed);
 static U32 last_log,writes,previous;
 U32 activity=sent+received+rejected+captured;
 if(r&&writes<60&&now-last_log>=10000){last_log=now;previous=activity;++writes;pc_log_write();}
}
