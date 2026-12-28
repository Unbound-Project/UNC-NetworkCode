/* UNC PC party dialect. Native party state/lifecycle stays owned by the engine.
   Scoped to an explicit UNC lobby join; never rewrite the global field table. */
#include "schema.h"
typedef struct {U32 ip;unsigned short port,tag;U32 type,netid;unsigned short protocol,tag2;} Adr;
typedef struct {U8 bytes[64];} Msg;
typedef struct {int bits,offset,size;const char*name;} PartyField;
extern volatile U32 active,stage;extern Adr peer;extern int join_local;
extern PartyField native_party_fields[43];extern U8 native_lobby[];
extern void *native_prober;
extern int pc_scope_enter(void),pc_codec_active(void);extern void pc_scope_leave(int);
extern void saved_party_frame(void*,int,int),saved_party_pump(void*,int),saved_party_handshake(void*);
extern int saved_party_connect(const U8*,int,Adr*),saved_party_register(const U8*,Adr*);
extern int saved_party_read(U8*,Msg*,int),saved_party_write(U8*,Msg*),saved_party_delta(U8*,U8*,Msg*);
extern void saved_party_writefield(U8*,Msg*,const PartyField*),native_party_readfield(U8*,Msg*,const PartyField*);
extern int native_readbit(Msg*),native_readbits(Msg*,int);
extern void native_bits(Msg*,int,int),native_bit0(Msg*),native_bit1(Msg*),native_long(Msg*,int),native_byte(Msg*,int),native_short(Msg*,int);
extern void MSG_Init(Msg*,void*,int),party_string(Msg*,const char*),party_int64(Msg*,unsigned long long);
extern unsigned long long party_xuid(int);extern int client_controller(int),client_network(int);
extern void party_oob(int,const Adr*,const void*,int),native_cl_connect(int,void*);
extern void native_party_stop(void*,int),native_prober_stop(void*);
extern int native_party_in(void*),native_party_host(void*),native_party_flags(void*,int);
extern U32 Sys_Milliseconds(void);extern void pc_log_write(void),pc_log_force(void),Dvar_SetFromStringByName(const char*,const char*),OSReport(const char*,...);
extern void saved_party_game(int,const void*,const Adr*,int,int,const char*,const char*);
extern void dc_party_game_started(void),dc_party_game_finished(void);
extern int party_game_mode(int);extern void party_set_game_mode(int,int);
static int previous_private;
static U32 joined,started,reported=~0u,refused;
U32 pc_party_enabled;
static U32 get(const void*p,U32 o){return *(const U32*)((const U8*)p+o);}
static void set(void*p,U32 o,U32 v){*(U32*)((U8*)p+o)=v;}
static void report(const char*s){Dvar_SetFromStringByName("ub_party_status",s);OSReport("[UNC party] %s\n",s);}
extern int host_party_enabled(void),host_party_scope(void),host_party_enter(void),host_party_frame_enter(void);extern void host_party_leave(int);
extern int host_party_decode(Adr*,const U8*);extern void host_party_ndir(U8*,const Adr*);extern U32 host_lan_ip(void);
static int scoped(void){return ((active&&pc_party_enabled)||host_party_scope())&&pc_codec_active();}
/* PC NDIR embeds an IPv4 byte sequence, followed by a little-endian host port. */
int pc_party_address(Adr*out,const U8*b){
 if(host_party_decode(out,b))return 1;
 if(!active||!pc_party_enabled||!b||b[0]!='N'||b[1]!='D'||b[2]!='I'||b[3]!='R'||b[4]!=1)return 0;
 U32 ip=(U32)b[5]<<24|(U32)b[6]<<16|(U32)b[7]<<8|b[8];U32 port=b[9]|(U32)b[10]<<8;
 if(!ip||!port)return 0;
 *out=peer;out->ip=ip;out->port=(unsigned short)port;out->netid=4;
 /* Only the selected host can use the private UNC socket. */
 if(ip!=peer.ip||port!=peer.port){out->tag=0;out->tag2=0;}
 return 1;
}
static void ndir(U8*b){for(int i=0;i<37;++i)b[i]=0;b[0]='N';b[1]='D';b[2]='I';b[3]='R';b[4]=1;
 for(int i=0;i<4;++i)b[5+i]=(U8)(peer.ip>>(24-i*8));b[9]=(U8)peer.port;b[10]=(U8)(peer.port>>8);
}
int pc_party_connect(const U8*s,int merging,Adr*out){if((pc_party_enabled||host_party_scope())&&pc_party_address(out,s+8))return 1;return saved_party_connect(s,merging,out);}
int pc_party_register(const U8*s,Adr*out){if((pc_party_enabled||host_party_scope())&&pc_party_address(out,s+8))return 1;return saved_party_register(s,out);}
int pc_party_flags(void*p,int c){int f=native_party_flags(p,c);return scoped()?f&~0x2e:f;}
void pc_party_handshake(void*p){
 if(!active||!pc_party_enabled){saved_party_handshake(p);return;}
 int e=pc_scope_enter();if(!e)return;
 U8 buf[512];Msg m;MSG_Init(&m,buf,sizeof(buf));party_string(&m,"2joinParty");
 extern U32 selected_schema_crc;
 native_long(&m,2091);native_long(&m,selected_schema_crc==pc_schema_crc?pc_schema_crc:pc_schema_cold_crc);native_long(&m,0);
 party_int64(&m,0);native_byte(&m,255);native_short(&m,0);native_long(&m,0x1cf6f4);
 native_byte(&m,1);native_byte(&m,1);native_long(&m,get(p,0x1dd4));native_long(&m,0);
 native_bit1(&m);party_int64(&m,party_xuid(client_controller(join_local)));native_bit0(&m);
 party_oob(client_network(join_local),&peer,buf,(int)get(&m,0x14));pc_scope_leave(e);
 report("Sent PC joinParty protocol 2091; waiting for host acceptance");
}
/* Full writers are also inlined in native memberJoin/localJoin. Intercept the
   field writer, including the extra PC connectionType before native field 16. */
extern int unc_effective_unlock(void);
void pc_party_writefield(U8*member,Msg*m,const PartyField*f){
 if(!scoped()){saved_party_writefield(member,m,f);return;}
 if(f==native_party_fields+16)native_bits(m,0,2);
 PartyField adapted=*f;if(f==native_party_fields+20)adapted.bits=12;
 /* Only the owner's wire copy carries the UNC bit. Keep every other flag,
    including the native in-memory flags, intact. */
 if(f==native_party_fields+30&&host_party_scope()){
  U32 index=get(native_lobby,0x9408);
  if(index<18&&member==native_lobby+0x208+320*index){
   U32 copy[80];
   for(int i=0;i<80;++i)copy[i]=get(member,i*4);
   copy[0x114/4]=(copy[0x114/4]&~0x80u)|(unc_effective_unlock()?0x80u:0);
   saved_party_writefield((U8*)copy,m,&adapted);return;
  }
 }
 if(host_party_scope()&&f==native_party_fields+19){
  U8 copy[320];for(int i=0;i<320;++i)copy[i]=member[i];Adr a=*(Adr*)(member+0x94);
  if(a.type==0||a.type==2){a.ip=host_lan_ip();a.port=4976;}
  host_party_ndir(copy+0xa8,&a);saved_party_writefield(copy,m,&adapted);return;
 }
 saved_party_writefield(member,m,&adapted);
}
int pc_party_delta(U8*from,U8*to,Msg*m){
 if(!scoped())return saved_party_delta(from,to,m);
 /* PC decoder accepts full member updates. Avoid changing native delta masks. */
 return saved_party_write(to,m);
}
int pc_party_read(U8*member,Msg*m,int compare){
 if(!scoped())return saved_party_read(member,m,compare);
 U8 old[320];if(compare)for(int i=0;i<320;++i)old[i]=member[i];
 int delta=native_readbit(m);
 for(int i=0;i<44;++i){
  int present=!delta||native_readbit(m)>0;
  if(i==16){if(present)(void)native_readbits(m,2);continue;}
  if(present){int j=i>16?i-1:i;PartyField f=native_party_fields[j];if(j==20)f.bits=12;native_party_readfield(member,m,&f);}
 }
 /* Preserve the native post-read team reconciliation and connectivity invalidation. */
 if(get(member,0xf0)!=get(member,0xf4)&&!get(member,0xf8))set(member,0xf4,get(member,0xf0));
 int changed=!compare;if(compare)for(int i=0;i<320;++i)if(old[i]!=member[i]){changed=1;break;}
 set(member,0x58,~0u);return changed;
}
extern void mm_party_ui(U8*);
void pc_party_frame(void*p,int controller,int ms){
 int h=p==native_lobby?host_party_frame_enter():0;
 int e=((active&&pc_party_enabled)||h)&&p==native_lobby?pc_scope_enter():0;
 saved_party_frame(p,controller,ms);mm_party_ui(p);pc_scope_leave(e);host_party_leave(h);
}
void pc_party_pump(void*p,int controller){int e=active&&pc_party_enabled&&p==native_prober?pc_scope_enter():0;saved_party_pump(p,controller);pc_scope_leave(e);}
extern int mm_map_available(const char*);
extern U8 *pc_client_connections;
static U32 join_qport;
void pc_party_game(int c,const void*s,const Adr*a,int x,int y,const char*map,const char*mode){
 int following=active&&pc_party_enabled&&a&&a->ip==peer.ip&&a->port==peer.port;
 /* Check only the authoritative final go, never tentative vote candidates. */
 if(following&&map&&*map&&!mm_map_available(map)){
  Dvar_SetFromStringByName("ub_unc_missing_map",map);report("Selected map is not installed; returning to Unbound Online lobby");pc_log_write();return;
 }
 if(following){a=&peer;dc_party_game_started();report("PC party go received; following host into match");}
 if(active&&a&&a->type==3&&a->tag==0x5542&&a->tag2==0x4443&&a->ip==peer.ip&&a->port==peer.port){
  if(map&&*map){Dvar_SetFromStringByName("ui_mapname",map);Dvar_SetFromStringByName("ub_dc_mapname",map);}
  if(mode&&*mode)Dvar_SetFromStringByName("ui_gametype",mode);
 }
 saved_party_game(c,s,a,x,y,map,mode);
 /* Native CL_ConnectFromParty initializes clc.qport synchronously, before
    CL_CheckForResend sends its first challenge. Change only this client's
    stored qport, not g_qport or the normal networking defaults. */
 if(active&&stage==2&&a&&a->type==3&&a->tag==0x5542&&a->tag2==0x4443&&a->ip==peer.ip&&a->port==peer.port&&join_local>=0&&join_local<4&&pc_client_connections){
  U8*clc=pc_client_connections+join_local*0x358a8;U32 original=get(clc,0);
  /* PC MSG_ReadShort sign-extends while client lookup compares full ints.
     Keep UNC identifiers nonzero and signed-positive in both handshake forms. */
  if(!join_qport)join_qport=(Sys_Milliseconds()^peer.ip^original)&32767;
  do{join_qport=(join_qport+1)&32767;}while(!join_qport||join_qport==original);
  set(clc,0,join_qport);set(clc,0x24374,join_qport);char b[12],t[12];U32 n=join_qport;int i=0,j=0;
  do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;
  Dvar_SetFromStringByName("ub_pc_join_qport",b);OSReport("[UNC join] new client qport=%u previous=%u\n",join_qport,original);
 }
 if(following)dc_party_game_finished();
}
void pc_party_start(void){
 U8 server[80] __attribute__((aligned(4)))={0};ndir(server);set(server,0x40,18);
 /* Same nonzero direct session token as PC CL_PartyJoin_StartDirect_S12.
    Native go deliberately ignores an all-zero session ID. */
 for(int i=0;i<4;++i)server[0x35+i]=(U8)(peer.ip>>(24-i*8));
 server[0x39]=(U8)peer.port;server[0x3a]=(U8)(peer.port>>8);server[0x3b]='T';server[0x3c]='6';
 previous_private=party_game_mode(1);party_set_game_mode(1,1);
 pc_party_enabled=1;joined=0;refused=0;started=Sys_Milliseconds();reported=~0u;
 Dvar_SetFromStringByName("ub_party_joined","0");report("Starting PC party invite");
 int e=pc_scope_enter();native_cl_connect(join_local,server);pc_scope_leave(e);pc_log_write();
}
void pc_party_cancel(void){
 if(pc_party_enabled){if(native_prober)native_prober_stop(native_prober);native_party_stop(native_lobby,0);party_set_game_mode(1,previous_private);}
 pc_party_enabled=0;joined=0;Dvar_SetFromStringByName("ub_party_joined","0");
}
/* The post-match follow's lobby join has reached the host's party. */
int pc_party_follow_joined(void){return pc_party_enabled&&joined;}
/* F87: 1 the last lobby join was refused as full, 2 refused for another reason, 0 neither. */
int pc_party_refused(void){return (int)refused;}
/* 1 joined, 0 pending, -1 ended. Native lifecycle continues handling go/keepParty.
   Prober changes, joining and the end save the log at once, so a hang soon after still shows how far the join got. */
int pc_party_tick(void){
 if(!pc_party_enabled)return -1;
 U32 st=native_prober?get(native_prober,0x1db8):0;
 if(st!=reported){reported=st;char b[16],t[12];U32 n=st;int i=0,j=0;do{t[i++]='0'+n%10;n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName("ub_party_state",b);OSReport("[UNC party] prober=%u inParty=%d\n",st,native_party_in(native_lobby));pc_log_force();}
 if((native_party_in(native_lobby)&&!native_party_host(native_lobby))||(joined&&get(native_lobby,0x9518)&&!get(native_lobby,0x9510))){
  if(!joined){joined=1;Dvar_SetFromStringByName("ub_party_joined","1");report("Joined PC lobby; waiting for host to start the match");pc_log_force();}return 1;
 }
 /* F87: the host refused the join. PartyProber_HandlePartyJoinFailed sets state 16 and copies the reason to +0x1f58
    ("full" becomes @EXE_SERVERISFULL). It was only noticed when the prober went idle, or after 30 s. End it now. */
 if(st==16&&!joined){
  const char*why=(const char*)native_prober+0x1f58;static const char full[]="@EXE_SERVERISFULL";U32 i=0;while(full[i]&&why[i]==full[i])++i;
  refused=!full[i]&&!why[i]?1:2;report(refused==1?"The lobby is full.":"The lobby refused the join.");pc_log_force();return -1;
 }
 if(joined||(st==0&&Sys_Milliseconds()-started>=1000&&!get(native_lobby,0x9514)&&!get(native_lobby,0x9518))||Sys_Milliseconds()-started>30000){report(joined?"PC party ended":st==0?"Native PC party join stopped; check the game error":"PC party handshake timed out");pc_log_force();return -1;}
 return 0;
}
/* These two audited inline paths overwrite the result of address decoding.
   Small ABI shims pass their live member/party locals, then tail-call the
   original XUID predicate so its return value and call-site semantics remain. */
extern int party_xuid_local(unsigned long long);
int pc_party_member_local(unsigned long long xuid,U8*member,U8*party){
 int local=party_xuid_local(xuid);
 if(scoped()&&!local){
  Adr a;U32 host_index=get(party,0x9408);
  if(!host_party_scope()&&host_index<18&&member==party+0x208+host_index*320){*(Adr*)(member+0x94)=peer;}
  else if(pc_party_address(&a,member+0xa8)){a.netid=get(member,0xa0);*(Adr*)(member+0x94)=a;}
 }
 return local;
}
U32 pc_party_newaddr_time(Adr*a){
 if(scoped()&&a->tag==0x5542&&a->tag2==0x4443&&a->ip==peer.ip&&a->port==peer.port)a->type=3;
 return Sys_Milliseconds();
}
#ifdef __powerpc__
__attribute__((naked)) int pc_party_member_shim(void){__asm__ volatile("mr 5,20\nmr 6,28\nb pc_party_member_local");}
__attribute__((naked)) U32 pc_party_newaddr_shim(void){__asm__ volatile("addi 3,1,8\nb pc_party_newaddr_time");}
#endif
extern int saved_party_rebuild(U8*,int),party_registered(void*,int);
extern void party_update_address(void*,int,const Adr*);
int pc_party_rebuild(U8*party,int index){
 if(!scoped()||party!=native_lobby||index<0||index>=18)return saved_party_rebuild(party,index);
 U8*member=party+0x208+index*320;Adr a;
 if(host_party_scope()){a=*(Adr*)(member+0x94);if(a.tag!=0x5548||a.tag2!=0x4f53)return saved_party_rebuild(party,index);}
 else if((U32)index==get(party,0x9408))a=peer;
 else {if(!pc_party_address(&a,member+0xa8))return 0;a.netid=get(member,0xa0);}
 *(Adr*)(member+0x94)=a;
 for(int i=0;i<2;++i){void*s=*(void**)(party+i*4);if(s&&party_registered(s,index))party_update_address(s,index,&a);}
 if(!host_party_scope()&&(U32)index==get(party,0x9408))*(Adr*)(party+0x9398)=a;
 return 1;
}
/* F130, F131: the match moved to another host after an election (unc_migrate_game.c; peer is already the new host). The Windows
   build re-aims its party in the same step (com_frame_client.cpp, CL_ApplyDirectMigration: the host's address, its member number
   from Party_FindMember, the session); the retail game does it in PartyMigrate_HandleSessionInfoMsg (0x0217fa9c): the member that
   is the new host becomes the party's host (party+0x9408), and its address goes into the host details (party+0x9398), the host
   details' session (+0x1c) and the party session's (+0x19).
   F131 (the Windows lane's change, from the first live runs): the member is found by the successor's XUID. The committed election
   supplies it with a verified UDP route, where a party member's NDIR can carry a loopback, private or public alias of the same
   player. Party_FindMemberByXUID 0x02153294 reads a member's status at +0 (2 and above: present) and the XUID's words at +0x30 and
   +0x34 of each 0x140-byte row. A unique present member, or nothing is changed. 1: the party now follows the new host. 0: no
   party, or no such member: the lobby ends with the match, as before. */
int pc_party_migrate_to(unsigned long long successor_xuid){
 U8*party=native_lobby;
 if(!active||!pc_party_enabled||host_party_scope()||!successor_xuid||!peer.ip||!peer.port)return 0;
 int index=-1;
 for(int i=0;i<18;++i){
  const U8*member=party+0x208+i*0x140;
  if(member[0]<2)continue;
  unsigned long long xuid=((unsigned long long)get(member,0x30)<<32)|get(member,0x34);
  if(xuid!=successor_xuid)continue;
  if(index>=0)return 0;
  index=i;
 }
 if(index<0)return 0;
 U8*member=party+0x208+index*0x140;
 Adr address=peer;
 U8 route[37];ndir(route);
 set(party,0x9408,(U32)index);
 *(Adr*)(member+0x94)=address;
 for(int k=0;k<37;++k)member[0xa8+k]=route[k];
 for(int k=0;k<2;++k){void*session=*(void**)(party+k*4);if(session&&party_registered(session,index))party_update_address(session,index,&address);}
 *(Adr*)(party+0x9398)=address;
 for(int k=0;k<37;++k)party[0x9398+0x1c+k]=route[k];
 U8*session=*(U8**)party;
 if(session)for(int k=0;k<37;++k)session[0x19+k]=route[k];
 report("PC party follows the new host after a migration");
 return 1;
}
/* F132: the reconnect of a migration keeps the join's qport. A join to a Windows host gets a qport of its own (pc_party_game above:
   in the connection, where the connect message takes it from, and in the channel), and pc_netchan_setup sets every channel of the
   session up with it. CL_Migrate clears the connection and puts the game's own qport back. Left so, the reconnect's connect
   message carries the game's qport and its channel the join's: the new host makes a client for one and gets packets for the other
   (the first F131 run: "unmatched sequenced packets", then the server's disconnect). Called right after CL_Migrate. */
void pc_migrate_qport(void){
 if(!active||stage!=2||join_local<0||join_local>=4||!pc_client_connections||!join_qport)return;
 U8*clc=pc_client_connections+join_local*0x358a8;
 set(clc,0,join_qport);set(clc,0x24374,join_qport);
 OSReport("[UNC join] reconnect keeps client qport=%u\n",join_qport);
}

/* A direct UDP peer has no Demonware bdConnectionStore association. The native
   prober queries dwGetConnectionStatus (not dwGetConnectionTaskStatus).
   Report transport readiness only for the explicitly selected UNC party peer;
   this does not simulate partyAccept, membership, or a successful remote join. */
extern int saved_party_connection_status(const Adr*);
int pc_party_connection_status(const Adr*a){
 if(active&&pc_party_enabled&&a&&a->type==3&&a->tag==0x5542&&a->tag2==0x4443&&a->ip==peer.ip&&a->port==peer.port)return 2;
 if(host_party_scope()&&a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53)return 2;
 return saved_party_connection_status(a);
}

/* PartyClient_ParsePartyStateHeaderData host registration only. Match the PC
   direct transport rule: the validated packet source is the host route, not
   the host's platform-specific session address. Never use this for members. */
int pc_party_host_register(const U8*s,Adr*out,const Adr*source){
 if(scoped()&&out&&source&&source->type==3&&source->tag==0x5542&&source->tag2==0x4443&&source->ip==peer.ip&&source->port==peer.port){
  *out=*source;
  report("Registered PC party host using verified direct packet source");
  return 1;
 }
 return saved_party_register(s,out);
}
#ifdef __powerpc__
__attribute__((naked)) int pc_party_host_register_shim(void){__asm__ volatile("mr 5,26\nb pc_party_host_register");}
#endif

/* The connect response constructs netchan after CL_ConnectFromParty. Override
   its qport argument here, not only the earlier scratch channel contents. */
extern void saved_netchan_setup(int,void*,const Adr*,int,void*,int,void*,int);
void pc_netchan_setup(int src,void*channel,const Adr*a,int qport,void*fragment,int fragment_size,void*buffer,int buffer_size){
 int selected=active&&stage==2&&join_local>=0&&join_local<4&&pc_client_connections&&join_qport&&
  channel==pc_client_connections+join_local*0x358a8+0x24350&&a&&a->ip==peer.ip&&a->port==peer.port;
 if(selected)qport=(int)join_qport;
 saved_netchan_setup(src,channel,a,qport,fragment,fragment_size,buffer,buffer_size);
 if(selected){set(channel,0x24,join_qport);OSReport("[UNC join] channel setup qport=%u\n",join_qport);}
}
