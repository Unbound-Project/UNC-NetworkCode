/* Fields are hex; ~0u means that the corresponding stage was not reached. */
typedef struct Probe {
 U32 slot,wire,raw_qport,qport,lookup,state,channel,prev,next,serverid,ack,reliable,execute,gamestate,cursor;
} Probe;
static U32 probe_slots;
static Probe records[8];
extern U8 *native_find_client(const HostAdr*,int);
extern int pc_netchan(void*,void*),probe_native_byte(HostMsg*),probe_native_long(HostMsg*);
extern void probe_native_execute(U8*,HostMsg*);
static Probe*probe_current(void){
 Scope*s=current();return s&&s->depth?s->probe:0;
}
U8*probe_find(const HostAdr*a,int qport){
 U8*c=native_find_client(a,qport);Probe*p=probe_current();
 if(p){p->qport=(U32)qport;p->lookup=c!=0;if(c)p->state=*(U32*)c;}return c;
}
int probe_channel(void*chan,HostMsg*m){
 Probe*p=probe_current();if(p)p->prev=*(U32*)((U8*)chan+12);
 int rc=pc_netchan(chan,m);
 if(p){p->channel=(U32)rc;p->next=*(U32*)((U8*)chan+12);}return rc;
}
int probe_sid(HostMsg*m){int v=probe_native_byte(m);Probe*p=probe_current();if(p)p->serverid=v;return v;}
int probe_ack(HostMsg*m){int v=probe_native_long(m);Probe*p=probe_current();if(p)p->ack=v;return v;}
int probe_rel(HostMsg*m){int v=probe_native_long(m);Probe*p=probe_current();if(p)p->reliable=v;return v;}
void probe_execute(U8*c,HostMsg*m){Probe*p=probe_current();if(p)p->execute=1;probe_native_execute(c,m);}
static void probe_save(const Probe*p){
 const U32 words[]={p->wire,p->raw_qport,p->qport,p->lookup,p->state,p->channel,p->prev,p->next,p->serverid,p->ack,p->reliable,p->execute,p->gamestate,p->cursor};
 const char*hex="0123456789abcdef";char out[128],key[]="ub_host_probe_0";key[14]=(char)('0'+p->slot);
 char*q=out;for(unsigned i=0;i<sizeof(words)/sizeof(*words);++i){for(int j=28;j>=0;j-=4)*q++=hex[(words[i]>>j)&15];*q++=' ';}q[-1]=0;
 Dvar_SetFromStringByName(key,out);pc_log_write();
}

extern void saved_probe_drop(U8*,const char*,int);
extern U32 pc_codec_preferred,pc_biglong(U32);
extern void pc_log_urgent(void);
/* F111: every drop of a PC player that is not their own leaving is recorded, the latest one kept and counted
   (ub_host_kicks), and the support log is written on the next frame even during a match. Until F110 only the first
   drop since the game started was kept and the log waited for the match to end, so a kick left nothing to read. A
   player's own leaving (EXE_DISCONNECTED) is recorded only when it is the first drop, as before. */
static int probe_left(const char*r){const char*s="EXE_DISCONNECTED";if(!r)return 0;while(*s&&*s==*r){++s;++r;}return !*s&&!*r;}
void probe_drop(U8*c,const char*reason,int notify){
 static U32 captured,kicks;
 int remote=c&&host_enabled()&&host_remote((const HostAdr*)(c+0x28)),left=probe_left(reason);
 if(remote&&(__atomic_exchange_n(&captured,1,__ATOMIC_RELAXED)==0||!left)){
  char message[96];unsigned i=0;
  for(;reason&&reason[i]&&i<sizeof(message)-1;++i){
   U8 ch=(U8)reason[i];message[i]=ch>=32&&ch<127?(char)ch:' ';
  }
  message[i]=0;
  U32 slide=(U32)(__UINTPTR_TYPE__)pc_biglong-pc_codec_preferred;
  U32 caller=(U32)(__UINTPTR_TYPE__)__builtin_return_address(0)-slide;
  Dvar_SetFromStringByName("ub_host_drop_reason",message);
  publish_number("ub_host_drop_caller",caller);
  publish_number("ub_host_drop_state",*(U32*)c);
  if(left)pc_log_write();
  else{publish_number("ub_host_kicks",__atomic_add_fetch(&kicks,1,__ATOMIC_RELAXED));pc_log_urgent();}
 }
 saved_probe_drop(c,reason,notify);
}
