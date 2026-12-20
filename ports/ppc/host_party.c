/* UNC host adapter: PC wire, native Cafe party ownership and challenge state. */
#include "host_runtime.h"
#include "schema.h"
extern volatile U32 active,session_modes;extern U8 native_lobby[];
extern int native_party_in(void*),native_party_host(void*),client_controller(int);
extern void *Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*),pc_log_write(void);
extern U32 Sys_Milliseconds(void);extern void *OSGetCurrentThread(void);
extern int pc_scope_enter(void);extern void pc_scope_leave(int);
extern void MSG_Init(HostMsg*,void*,int),host_party_tokenize(const char*),host_party_end_tokens(void);
extern int host_party_dispatch(void*,const char*,int,const HostAdr*,HostMsg*);
extern void native_data(HostMsg*,const void*,int);
extern U32 host_lan_ip(void);
static void *owner;static U32 depth;
int host_party_enabled(void){
 if(active||!(session_modes&2)||(session_modes&4))return 0;
 void*d=Dvar_FindVar("ub_unc_host");const char*v=d?Dvar_GetString(d):0;
 return v&&v[0]=='1'&&!v[1]&&native_party_in(native_lobby)&&native_party_host(native_lobby);
}
U32 host_party_pause(void){if(owner!=OSGetCurrentThread())return 0;U32 n=depth;depth=0;return n;}
void host_party_resume(U32 n){if(n&&owner==OSGetCurrentThread())depth=n;}
int host_party_scope(void){return depth&&owner==OSGetCurrentThread();}
int host_party_enter(void){if(!host_party_enabled())return 0;void*t=OSGetCurrentThread();if(depth&&owner!=t)return 0;owner=t;++depth;return 1;}
/* Local-only host maintenance must remain native. Packet dispatch below
   explicitly enters the PC scope even before a remote member exists. */
int host_party_frame_enter(void){
 if(!host_party_enabled())return 0;
 for(U32 i=0;i<18;++i){const U8*m=native_lobby+0x208+i*320;
  if(*(const U32*)m&&host_remote((const HostAdr*)(m+0x94)))return host_party_enter();
 }
 return 0;
}
void host_party_leave(int e){if(e&&depth&&owner==OSGetCurrentThread())--depth;}
void host_party_ndir(U8*b,const HostAdr*a){for(int i=0;i<37;++i)b[i]=0;b[0]='N';b[1]='D';b[2]='I';b[3]='R';b[4]=1;
 for(int i=0;i<4;++i)b[5+i]=(U8)(a->ip>>(24-i*8));b[9]=(U8)a->port;b[10]=(U8)(a->port>>8);
}
int host_party_decode(HostAdr*out,const U8*b){
 if(!host_party_scope()||!b||b[0]!='N'||b[1]!='D'||b[2]!='I'||b[3]!='R'||b[4]!=1)return 0;
 U32 ip=(U32)b[5]<<24|(U32)b[6]<<16|(U32)b[7]<<8|b[8];unsigned short port=b[9]|(U32)b[10]<<8;
 if(!ip||!port)return 0;*out=(HostAdr){ip,port,0x5548,3,4,0x457,0x4f53};return 1;
}
extern int saved_host_party_platform(const HostAdr*,U8*);
int host_party_platform(const HostAdr*a,U8*out){
 if(!host_party_scope()||!host_remote(a))return saved_host_party_platform(a,out);
 *(HostAdr*)out=*a;host_party_ndir(out+20,a);return 1;
}
/* Only the native host state header's 37-byte address write is redirected. */
void host_party_write_address(HostMsg*m,const void*original,int n){
 if(!host_party_scope()||n!=37){native_data(m,original,n);return;}
 HostAdr a={host_lan_ip(),4976,0x5548,3,4,0x457,0x4f53};
 U8 b[37];host_party_ndir(b,&a);native_data(m,b,37);
}
typedef struct {U8 body,verb_size;} PartyHeader;
typedef struct {HostAdr a;U32 n;PartyHeader header;U8 b[1259];} Pending;
static Pending queue[16];static U32 lock,head,tail,accepted,dropped,processed,last_log;
static U32 join_requests,join_valid,deaf,last_packet,sender_count;
static struct {U32 ip,port;} senders[8];
/* How many party packets were refused, and at which step. Counts only: no bytes, names or addresses. */
static U32 parse_failed,queue_full,dispatch_failed;
static int enter(void){return !__atomic_exchange_n(&lock,1,__ATOMIC_ACQUIRE);}
static void leave(void){__atomic_store_n(&lock,0,__ATOMIC_RELEASE);}
static U32 le(const U8*b){return b[0]|(U32)b[1]<<8|(U32)b[2]<<16|(U32)b[3]<<24;}
/* Bounds protect the native fixed-size subparty staging array before dispatch. */
static int parse_party_packet(U8*b,U32 n,PartyHeader*header){
 if(n<7||n>1259||b[0]!=255||b[1]!=255||b[2]!=255||b[3]!=255||(b[4]!='2'&&b[4]!='0'))return 0;
 U32 end=4,verb_end=0;
 while(end<n&&end<100&&b[end]&&b[end]!='\n'){
  if(b[end]<32||b[end]>=127)return 0;
  if(!verb_end&&b[end]==' ')verb_end=end;
  ++end;
 }
 /* Native NET_OutOfBandPrint commands (psack, dis, leaderdis, profilesack, echoreq) carry no NUL or newline:
    their text runs to the end of the packet. psack is how a system link member stays alive, so refusing it
    timed every console client out 24 s after joining. The queue adds the NUL that native readers expect. */
 if(end==100)return 0;
 if(!verb_end)verb_end=end;
 if(verb_end<=5)return 0;
 header->body=(U8)(end+1);
 header->verb_size=(U8)(verb_end-4);
 /* Native dispatch can match case-insensitively. PC's joinParty has no
    arguments and its MSG_WriteString header ends at NUL. Refuse aliases
    before sending any unchecked body into the stock join handler. */
 static const char join[]="joinParty";
 int is_join=header->verb_size==sizeof(join);
 for(unsigned i=0;is_join&&i<sizeof(join)-1;++i)
  is_join=(b[5+i]|32)==(join[i]|32);
 if(is_join){
  ++join_requests;
  if(end==n||verb_end!=end||b[end]!=0)return 0;
  for(unsigned i=0;i<sizeof(join)-1;++i)if(b[5+i]!=(U8)join[i])return 0;
  U32 at=end+1;if(n-at<28)return 0;
  if(le(b+at)!=2091||le(b+at+4)!=pc_schema_cold_crc)return 0;
  U32 count=b[at+27];if(!count||count>18||n-at<28+count*9+1)return 0;
  U32 players=0;for(U32 i=0;i<count;++i){U32 c=b[at+28+i*9];if(!c||c>4||(players+=c)>18)return 0;}
  U32 read=at+28+count*9,bit=0,ids=0;
  for(;;){
   if(!(bit&7)){if(read>=n)return 0;bit=read++*8;}
   U32 more=(b[bit>>3]>>(bit&7))&1;++bit;
   if(!more)break;
   if(++ids>players||read+8>n)return 0;
   U32 nonzero=0;for(int j=0;j<8;++j)nonzero|=b[read+j];if(!nonzero)return 0;read+=8;
  }
  if(ids!=players||read!=n)return 0;
  /* Keep Cafe's protocol gate intact: validate PC first, then normalize. */
  b[at]=0x1f;b[at+1]=8;b[at+2]=b[at+3]=0;
  ++join_valid;
 }
 return 1;
}
static void note_sender(const HostAdr*a){
 last_packet=Sys_Milliseconds();
 for(U32 i=0;i<sender_count;++i)if(senders[i].ip==a->ip&&senders[i].port==a->port)return;
 if(sender_count<8){senders[sender_count].ip=a->ip;senders[sender_count].port=a->port;++sender_count;}
}
int host_party_queue(const HostAdr*a,const U8*b,U32 n){
 if(n<5||b[0]!=255||b[1]!=255||b[2]!=255||b[3]!=255||(b[4]!='2'&&b[4]!='0'))return 0;
 int on=host_party_enabled();
 if(n>1259||!enter())return 1;
 note_sender(a);
 /* Listed, but the party is asleep or gone: the visitor gets no answer. */
 if(!on){++deaf;leave();return 1;}
 if(head-tail>=16){++dropped;++queue_full;leave();return 1;}
 Pending*q=&queue[head&15];q->a=*a;q->n=n;for(U32 i=0;i<n;++i)q->b[i]=b[i];
 if(!parse_party_packet(q->b,n,&q->header)){++dropped;++parse_failed;leave();return 1;}
 if(q->header.body>n){q->b[n]=0;q->n=n+1;}
 ++head;++accepted;leave();return 1;
}
/* Diagnostics only. Read without the queue lock, so a count can lag by one packet.
   Voice routes trust a slot's address, so a ghost is an address left in a free slot. */
void host_party_stats(U32*o){
 o[0]=accepted;o[1]=dropped;o[2]=processed;o[3]=deaf;o[4]=join_requests;o[5]=join_valid;o[6]=sender_count;o[7]=last_packet;
 U32 live=0,ghost=0;
 for(U32 i=0;i<18;++i){const U8*m=native_lobby+0x208+i*320;
  if(host_remote((const HostAdr*)(m+0x94))){if(*(const U32*)m)++live;else ++ghost;}
 }
 o[8]=live;o[9]=ghost;
}
static char*put_text(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*put_number(char*p,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}
void host_party_report(void){
 char b[64];
 char*p=put_text(b,"parse=");p=put_number(p,parse_failed);p=put_text(p," full=");p=put_number(p,queue_full);p=put_text(p," dispatch=");put_number(p,dispatch_failed);
 Dvar_SetFromStringByName("ub_lobby_rej",b);
}
void host_party_frame(void){
 /* Called once per frame at top level: a scope still held here was left by a native error that never returned. */
 if(depth&&owner==OSGetCurrentThread())depth=0;
 if(!host_party_enabled()){if(enter()){tail=head;leave();}return;}
 for(int budget=0;budget<8;++budget){Pending p;if(!enter())break;if(head==tail){leave();break;}p=queue[tail++&15];leave();
  p.b[p.header.body-1]=0;
  char *command=(char*)p.b+4,verb[100];
  for(unsigned i=0;i<p.header.verb_size;++i)verb[i]=command[i];
  verb[p.header.verb_size]=0;
  HostMsg m={0};MSG_Init(&m,p.b,p.n);*(U32*)(m.bytes+0x14)=p.n;*(U32*)(m.bytes+0x1c)=p.header.body;
  int h=host_party_enter(),e=h?pc_scope_enter():0;if(!h||!e){host_party_leave(h);continue;}
  if((U32)client_controller(0)>3){pc_scope_leave(e);host_party_leave(h);++dropped;++dispatch_failed;continue;}
  /* Persist before entering native code: a stalled/crashed handler cannot
     report its own completion. Never log tokens, PINs or ticket material. */
  static U32 trace_count;U32 now=Sys_Milliseconds();int record=trace_count<8||now-last_log>=1000;
  Dvar_SetFromStringByName("ub_host_party_command",verb);
  Dvar_SetFromStringByName("ub_host_party_status","dispatching");if(record){++trace_count;last_log=now;pc_log_write();}
  host_party_tokenize(command);int ok=host_party_dispatch(native_lobby,verb,client_controller(0),&p.a,&m);host_party_end_tokens();
  pc_scope_leave(e);host_party_leave(h);if(ok)++processed;else{++dropped;++dispatch_failed;}
  Dvar_SetFromStringByName("ub_host_party_command",verb);Dvar_SetFromStringByName("ub_host_party_status",ok?"native_pc_party_dispatched":"unknown_party_command");
  if(record)pc_log_write();
 }
}

void host_party_write_session(HostMsg*m,const void*original,int n){
 if(!host_party_scope()||n!=61){native_data(m,original,n);return;}
 U8 b[61];for(int i=0;i<61;++i)b[i]=((const U8*)original)[i];HostAdr a={host_lan_ip(),4976,0x5548,3,4,0x457,0x4f53};
 host_party_ndir(b+8,&a);native_data(m,b,61);
}
