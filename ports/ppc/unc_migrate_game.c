/* F148: host migration, the follower's side in the game (the protocol is unc_migrate.c).

   A direct private game connection with the negotiated UNC version can follow
   a Windows donor. With no ub_unc_migration override both orderly leave and
   committed-plan crash recovery are enabled. 0 disables them, 1 limits recovery
   to an Offer, 2 enables both. No public or relayed routes.

   Where it stands in the game
   - unc_migrate_command   from unc_cg_deploy (unc_award.c), the client's server-command routine: T uncmig... commands
   - unc_migrate_receive   from pc_get (transport.c), before the game sees a datagram: UMS1 and UMR1
   - unc_migrate_frame     from dc_frame (direct.c), every frame of the match: the protocol only, nothing of the game
   - unc_migrate_proof     from pc_info (codec.c), where the connect message gets its challenge: adds uncMigToken
   - unc_migrate_note_xuid from pc_info, where the connect message gets its xuid: the identity the host knows
   - unc_migrate_outer     from pc_check_timeout (codec.c), between frames: every step that changes the game (F131)
   - unc_migrate_hold      from pc_check_timeout (codec.c), in front of the game's CL_CheckTimeout (F130)
   - unc_migrate_end       from direct.c when the session with the Windows host ends

   The game's own steps, in the order its own migration uses on a client.
   - When an election stands (the host offered, or this player voted): cl_migration's start message, as the Windows build
     shows its migration screen while an election is pending: the migration menu, the sound fade, "old host leaving"
     (migration state 1) and the scoreboard's persistent values saved. While the election is open the game's connection
     timeout is not judged (F130): the election has limits of its own (45 s, 10 s from the first Claim).
   - On the new host's Ready: the party's session-info message: the session, the party and the lobby return are aimed at the
     new host, then CL_Migrate to its address, which clears the connection, sets "connecting" and lets the next frame send
     the challenge request. The address is the old host's with the new IP and port, so the socket, the framing, the codec
     and voice go on as they are.
   - An election that ends with no new host: if the old host is still there the game goes on ("not migrating", the sound
     back, the HUD rebuilt by the first-snapshot routine, as on Windows); if it is gone the game's own timeout ends the match.

   Run against a Windows host on 2026-11-30 (F132 with the menu M60T, in Cemu): a Multiplayer match and a Zombies match;
   the owner: "migration fully worked". Not in the notes: a run on a Wii U console. (Until F147 this header still said
   that none of it had run against a Windows build; that was written at F127 to F129 and was stale.) */
#include "port_target.h"
#include "unc_migrate.h"
typedef struct {U32 ip;unsigned short port,tag;U32 type,netid;unsigned short protocol,tag2;} Adr;
enum{UI_STRIDE=0x464,UI_STATE=8,UI_MIGRATION=0x10,STATE_ACTIVE=10,MIGRATION_LIMBO=2,MIGRATION_MENU=0x16,TRAFFIC_MS=3000,HOLD_MS=60000};
extern int unc_version_current(void),unc_join_relayed(void);
extern volatile U32 active,stage;extern Adr peer;extern int join_local;
extern U8 client_ui[];
extern U32 Sys_Milliseconds(void);
extern void*Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);extern void Dvar_SetFromStringByName(const char*,const char*);
extern int client_controller(int);extern unsigned long long party_xuid(int);
extern int pc_raw_send(U32,U32,const U8*,int);extern U32 pc_last_game_packet;     /* transport.c */
extern void dc_migrate_to(U32,U32);                                               /* direct.c */
extern void pc_migrate_qport(void);extern int pc_party_migrate_to(U64);                                              /* party.c: the party lobby follows the new host */
extern int unc_follow_moved(U32,U32),unc_follow_listing(const char*);             /* unc.c: the return to the lobby after the match */
/* the game's: CL_AddReliableCommand, CL_Migrate, UI_SetActiveMenu, SND_FadeOut, cl_migration's CL_SaveMigrationPers,
   SND_FadeIn, CL_FirstSnapshot */
extern void native_add_reliable(int,const char*),native_cl_migrate(int,const U8*,const Adr*,int,int);
extern void native_set_active_menu(int,int),native_snd_fade_out(void),native_save_migration_pers(int);
extern void native_snd_fade_in(void),native_first_snapshot(int);

static U64 told_xuid;                 /* the xuid this console put in its connect message */
static U32 followed,not_followed,commands,published[7];
static int screen;                    /* an election stands and this file put the game into "migrating" for it */
static U32 screens,held_since,held,lobby;   /* lobby: 1 the party re-aimed, 2 the index return re-aimed, 4 the new host named its listing */
static int in_match(void){return active&&stage==2&&(U32)join_local<4;}
static U32 ui(int local,U32 at){return *(volatile U32*)(client_ui+(U32)local*UI_STRIDE+at);}
static void set_ui(int local,U32 at,U32 v){*(volatile U32*)(client_ui+(U32)local*UI_STRIDE+at)=v;}
static int mode(void){
 if(!UNC_WIIU_FOLLOWER)return 0;
 if(!active||peer.type!=3||!mig_private_ip(peer.ip)||!peer.port||unc_join_relayed())return 0;
 void*d=Dvar_FindVar("ub_unc_migration");
 if(!d)return 2;
 const char*s=Dvar_GetString(d);
 return s&&(s[0]=='1'||s[0]=='2')&&!s[1]?s[0]-'0':0;
}
int mig_env_host(U32 ip,U32 port){return in_match()&&mode()&&unc_version_current()&&ip==peer.ip&&port==peer.port;}
int mig_env_send(U32 ip,U32 port,const U8*b,int n){return in_match()&&mig_private_ip(ip)?pc_raw_send(ip,port,b,n):0;}
void mig_env_reliable(const char*t){if(in_match())native_add_reliable(join_local,t);}
int mig_env_test_mode(void){return mode()>=1&&unc_version_current();}
int mig_env_crash_test(void){return mode()==2;}
int mig_env_self(void){return -1;}     /* the roster's slot is the host's number for this player; the XUID is what this console can check */
int mig_env_is_me(U64 xuid){
 int controller=client_controller(join_local);
 if(!xuid)return 0;
 /* the XUID this console asked to be admitted under (its connect message), which the host must have kept; the party's only
    where no connect message was seen. If the host replaced it, this player stays outside migration. */
 if(told_xuid)return xuid==told_xuid;
 return controller>=0&&controller<4&&xuid==party_xuid(controller);
}
/* one line for the support log: state, roster epoch, election epoch, voters, last refusal and its kind, datagrams taken
   and refused, commands seen, reconnects made and not made, migration screens opened, frames the timeout was held in
   tenths of a second, and what was done for the lobby (1 party, 2 index return, 4 listing named) */
static void publish(void){
 U32 now[7]={mig_status[MIG_ST_STATE],mig_status[MIG_ST_EPOCH],mig_status[MIG_ST_LAST]<<8|mig_status[MIG_ST_LAST_KIND],commands,followed<<8|not_followed,screens<<8|lobby,held/100};
 char b[160],*p=b;const U32 v[13]={mig_status[MIG_ST_STATE],mig_status[MIG_ST_EPOCH],mig_status[MIG_ST_ELECTION],mig_status[MIG_ST_VOTERS],mig_status[MIG_ST_LAST],
  mig_status[MIG_ST_LAST_KIND],mig_status[MIG_ST_TAKEN],mig_status[MIG_ST_REFUSED],commands,followed<<8|not_followed,screens,held/100,lobby};
 int same=1;
 for(int i=0;i<7;++i){if(published[i]!=now[i])same=0;published[i]=now[i];}
 if(same)return;
 for(int i=0;i<13;++i){char t[12];int n=0;U32 x=v[i];do{t[n++]=(char)('0'+x%10);x/=10;}while(x);while(n)*p++=t[--n];*p++=i<12?' ':0;}
 Dvar_SetFromStringByName("ub_unc_mig",b);
}
/* A server command whose second word begins "uncmig". 1: it was one (taken or not); the caller passes it no further. */
int unc_migrate_command(int local,int count,const char*const*w){
 const char*name=count>=2&&w&&w[1]?w[1]:0;
 if(!name||name[0]!='u'||name[1]!='n'||name[2]!='c'||name[3]!='m'||name[4]!='i'||name[5]!='g')return 0;
 ++commands;
 if(!in_match()||local!=join_local||!mig_env_test_mode())return 1;
 if(name[6]=='l'&&!name[7]){
  /* F130: T uncmigl <listing id>: the host of the match names the index listing of its lobby. After a migration that is where
     this player returns when the match ends (unc.c). Taken only with the switch on, in the match, from the joined player's host. */
  if(count==3&&w[2]&&unc_follow_listing(w[2]))lobby|=4;
 }else mig_command(count-1,w+1,Sys_Milliseconds());
 publish();
 return 1;
}
/* A datagram from the match's socket. 1: one of this protocol's (answered or not); the game does not see it. */
int unc_migrate_receive(U32 ip,U32 port,const U8*b,U32 n){
 if(!b||n<4||b[0]!='U'||b[1]!='M'||(b[2]!='S'&&b[2]!='R')||b[3]!='1')return 0;
 if(in_match()&&mig_private_ip(ip)&&n<=0x7fffffffu&&mig_env_test_mode())mig_receive(ip,port,b,(int)n,Sys_Milliseconds());
 return 1;
}
void unc_migrate_end(void){
 if(mig_has_session())mig_reset();
 told_xuid=0;screen=0;held_since=0;lobby=0;publish();
}
/* F130. pc_check_timeout, in front of the game's CL_CheckTimeout: 1 while an election is open, and the game's connection timeout
   is then not judged. The retail game does the same by another road: in a migration's limbo it waits its connect timeout, not
   the match's. Bounded twice: the election's own limits end the state (45 s from its opening, 10 s from the first Claim), and
   the hold itself stops HOLD_MS after it began whatever the state says. Afterwards the game judges the true age of the last
   packet: an election that found no host ends by the game's own rule at once. */
int unc_migrate_hold(int local){
 static U32 last;U32 now=Sys_Milliseconds();
 if(local!=join_local)return 0;                                 /* the game asks for every local player, every frame */
 if(!in_match()||mig_state()!=MIG_ELECTING){held_since=0;return 0;}
 if(!held_since){held_since=now?now:1;last=now;}
 if(now-held_since>=HOLD_MS)return 0;
 held+=now-last;last=now;
 return 1;
}
/* cl_migration's start message, in its order: the migration menu, the sound fade, "old host leaving", the persistent values */
static void start_screen(int local){
 native_set_active_menu(local,MIGRATION_MENU);native_snd_fade_out();
 if(!ui(local,UI_MIGRATION)){set_ui(local,UI_MIGRATION,1);native_save_migration_pers(local);}
}
/* dc_frame (direct.c). That is the game's IN_Frame, which runs twice a frame: from CL_RunOncePerClientFrame, and from CL_Input
   inside CG_DrawActiveFrame, after the cgame has checked its snapshot. So nothing here may touch the game: the protocol's
   clock and its datagrams only. Everything that changes the game is unc_migrate_outer. */
void unc_migrate_frame(void){
 U32 now=Sys_Milliseconds();
 if(!mig_has_session())return;
 /* CL_Migrate clears the gamestate. Keep the chosen successor's proof and
  * bounded vote retransmissions through this gap. Its new roster must pass
  * the ordinary version and endpoint checks again. */
 if(!in_match()||!mode()||(mig_state()!=MIG_DECIDED&&!unc_version_current())){
  mig_reset();held_since=0;publish();return;
 }
 if(mig_state()!=MIG_IDLE)mig_frame(now,pc_last_game_packet&&now-pc_last_game_packet<TRAFFIC_MS);
 publish();
}
/* F131. pc_check_timeout (codec.c), in front of the game's CL_CheckTimeout, which only CL_Frame calls, and CL_Frame only
   Com_Frame: between frames, where the retail game runs its own migration steps (from Com_Frame's packet loop).

   Why it matters. CL_Migrate 0x02140b94 calls CL_AllocatePerLocalClientMemory with flags 3 where the join used 2. For a
   client that is the light path of AllocatePerLocalClientMemory 0x0213ff04: the client hunk is reset (the connection, the
   client's snapshots, the skeleton memory), the cgame's and the effects' memory stay, and the next gamestate restarts the
   cgame through CL_DownloadsComplete and CL_RestartCGame. F130 ran this from dc_frame. When that was the call inside
   CG_DrawActiveFrame, the frame went on to predict and animate from the memory just reset: the two crashes of the first
   live runs (CG_DoBaseOriginController, CG_PredictPlayerState). The retail steps and nothing else: no thread sync and no
   cgame shutdown here; the game does those itself when the new gamestate arrives.

   1: this call reconnected the player; the caller does not judge the timeout in the same frame. */
int unc_migrate_outer(int local){
 MigDecision d;int state;
 if(local!=join_local||(U32)local>=4)return 0;
 if(!in_match()){screen=0;return 0;}
 state=mig_state();
 /* the migration screen while an election stands in the match proper, once */
 if(!screen&&mig_standing()&&ui(local,UI_STATE)==STATE_ACTIVE&&!ui(local,UI_MIGRATION)){start_screen(local);screen=1;++screens;}
 if(screen&&state!=MIG_ELECTING&&state!=MIG_DECIDED){
  /* it ended with no new host. The match still there (the old host stayed): the game goes on. Gone: the game's timeout follows. */
  if(ui(local,UI_STATE)==STATE_ACTIVE&&ui(local,UI_MIGRATION)==1){set_ui(local,UI_MIGRATION,0);native_snd_fade_in();native_first_snapshot(local);}
  screen=0;
 }
 if(state==MIG_IDLE||!mode()||!mig_decision(&d)){publish();return 0;}
 if(ui(local,UI_STATE)!=STATE_ACTIVE||!d.ip||!d.port){++not_followed;publish();return 0;}   /* not in the match proper (still loading, say): the game's own disconnect follows */
 {
  U8 session[80];
  /* CL_Migrate reads the session only to compare 37 bytes at +8 with this console's own address ("am I the new
     host?"); blank, as in the join, it is the ordinary client's path */
  for(U32 i=0;i<sizeof(session);++i)session[i]=0;
  if(!screen){start_screen(local);++screens;}                       /* the Ready came before the screen could open */
  screen=0;
  dc_migrate_to(d.ip,d.port);
  /* the lobby goes with the match: the party's host (a match started from the host's lobby), or the listing this player
     returns to (a match joined while it ran) */
  if(pc_party_migrate_to(d.xuid))lobby|=1;
  if(unc_follow_moved(d.ip,d.port))lobby|=2;
  /* the party's "migrate to" message puts a client in limbo before the new host's session arrives (PartyMigrate_To 0x021800b8) */
  set_ui(local,UI_MIGRATION,MIGRATION_LIMBO);
  native_cl_migrate(local,session,&peer,0,0);
  /* F132: CL_Migrate clears the connection and puts the game's own qport back; the join's is the one the channel is set up with */
  pc_migrate_qport();
  ++followed;
 }
 publish();
 return 1;
}
/* pc_info, key "challenge": the 32 hex digits for uncMigToken when this connect is the reconnect to a new host. */
int unc_migrate_proof(const char*challenge,char*out){
 U32 v=0;int negative,n=0;
 if(!in_match()||!mode()||mig_state()!=MIG_DECIDED||!challenge||!out||!mig_proof_target(peer.ip,peer.port))return 0;
 negative=*challenge=='-';if(negative)++challenge;
 for(;challenge[n];++n){
  U32 digit=(U32)(challenge[n]-'0');
  if(digit>9||n>=10||v>((negative?0x80000000u:0xffffffffu)-digit)/10)return 0;
  v=v*10+digit;
 }
 if(!n)return 0;
 return mig_proof(negative?0u-v:v,Sys_Milliseconds(),out);
}
/* pc_info, key "challenge" (a connect message, the first one or the reconnect to a new host): what this build can do in a
   migration, for the userinfo key uncMigCap: protocol 2, checkpoint family 2 (Wii U), role 2 (a follower and a voter).
   The initial challenge precedes gamestate. Version admission is enforced on
   the reliable bootstrap and all subsequent receive paths. */
int unc_migrate_capability(char*out){
 static const char value[]="2.2.2";
 if(!out||mode()<1)return 0;
 for(U32 i=0;i<sizeof(value);++i)out[i]=value[i];
 return 1;
}
/* pc_info, key "xuid": hex digits, as the game writes it */
void unc_migrate_note_xuid(const char*value){
 U64 v=0;int n=0;
 if(!value||!active)return;                                    /* only the connect message of a join to a Windows host */
 for(;value[n];++n){
  char c=value[n];int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
  if(d<0||n>=16)return;
  v=v<<4|(U64)d;
 }
 if(n)told_xuid=v;
}
