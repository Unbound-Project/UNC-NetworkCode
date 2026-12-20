/* Host test of unc_migrate_game.c (F148) with the protocol itself (unc_migrate.c) behind it and the shared vectors as
   the other players. The game is stand-ins: the session with the Windows host is three variables, the clock, the dvar,
   the socket and the game's five routines are recorded. The linked PowerPC is not run here.

   What is checked
   - with the dvar off nothing is installed, answered or sent, and the commands and datagrams are still consumed
   - with it on: the roster by the console's XUID (from its connect message, or the party's), the acknowledgement as a
     reliable command of the joined local player, Hello on the match's socket, the vote on the host's Offer
   - on the new host's Ready: the game's own steps in the game's order, the session re-aimed at the new host, and the
     proof for the connect challenge equal to the file's
   - not followed when the player is not in the match proper; everything forgotten when the session ends or leaves the
     match; the test mode's two levels */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unc_migrate.c"
#include "unc_migrate_game.c"
#include "migrate_vectors.inc"

#define COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
volatile U32 active,stage;Adr peer;int join_local;U8 client_ui[4*UI_STRIDE];U32 pc_last_game_packet;
static U32 clock_ms=700000;U32 Sys_Milliseconds(void){return clock_ms;}
static int current_version=1,relayed;
int unc_version_current(void){return current_version;}
int unc_join_relayed(void){return relayed;}
static const char*migration_dvar;static char status_dvar[200];static int dvar_object;
void*Dvar_FindVar(const char*n){return !strcmp(n,"ub_unc_migration")&&migration_dvar?&dvar_object:0;}
const char*Dvar_GetString(const void*p){assert(p==&dvar_object);return migration_dvar;}
void Dvar_SetFromStringByName(const char*k,const char*v){assert(!strcmp(k,"ub_unc_mig")&&strlen(v)<sizeof(status_dvar));strcpy(status_dvar,v);}
static int controller_of_local=0;static U64 party_identity;
int client_controller(int local){assert(local==join_local);return controller_of_local;}
unsigned long long party_xuid(int c){assert(c==controller_of_local);return party_identity;}
typedef struct{U32 ip,port;int n;U8 bytes[64];}Sent;
static Sent sent[512];static int sent_count;
int pc_raw_send(U32 ip,U32 port,const U8*b,int n){assert(n==64||n==19);assert(sent_count<COUNT(sent));Sent*s=&sent[sent_count++];s->ip=ip;s->port=port;s->n=n;memcpy(s->bytes,b,(size_t)n);return 1;}
static char calls[256],reliable[64];static int reliable_local=-1;
void dc_migrate_to(U32 ip,U32 port){peer.ip=ip;peer.port=(unsigned short)port;strcat(calls,"aim;");}
void native_add_reliable(int local,const char*t){reliable_local=local;assert(strlen(t)<sizeof(reliable));strcpy(reliable,t);}
void native_cl_migrate(int local,const U8*session,const Adr*to,int a,int b){
 char t[32];for(int i=0;i<80;++i)assert(!session[i]);
 assert(to==&peer&&!a&&!b&&*(U32*)(client_ui+(U32)local*UI_STRIDE+UI_MIGRATION)==MIGRATION_LIMBO);   /* F131: in limbo, as the party's "migrate to" leaves a client */
 snprintf(t,sizeof(t),"migrate%d;",local);strcat(calls,t);
 *(U32*)(client_ui+(U32)local*UI_STRIDE+UI_STATE)=4;*(U32*)(client_ui+(U32)local*UI_STRIDE+UI_MIGRATION)=3;       /* as the game's routine leaves them */
}
void native_set_active_menu(int local,int menu){char t[32];snprintf(t,sizeof(t),"menu%d:%d;",local,menu);strcat(calls,t);}
void native_snd_fade_out(void){strcat(calls,"fade;");}
void native_save_migration_pers(int local){char t[32];snprintf(t,sizeof(t),"pers%d;",local);strcat(calls,t);}
/* F130: the sound back and the HUD's first snapshot (an election that ended with the old host still there); the party and the
   lobby return re-aimed at the new host; the listing the new host names */
void native_snd_fade_in(void){strcat(calls,"fadein;");}
void native_first_snapshot(int local){char t[32];snprintf(t,sizeof(t),"first%d;",local);strcat(calls,t);}
static int party_result,follow_result,listing_result;static char listing_seen[16];
static U64 party_seen;
int pc_party_migrate_to(U64 xuid){party_seen=xuid;strcat(calls,"party;");return party_result;}   /* F131: by the successor's XUID */
void pc_migrate_qport(void){strcat(calls,"qport;");}   /* F132: the reconnect keeps the join's qport */
/* F131: a frame of the game: IN_Frame (dc_frame) and, between frames, the hook in front of CL_CheckTimeout */
static void frame(void){unc_migrate_frame();unc_migrate_outer(join_local);}
int unc_follow_moved(U32 ip,U32 port){assert(ip==peer.ip&&port==peer.port);strcat(calls,"moved;");return follow_result;}
int unc_follow_listing(const char*id){assert(strlen(id)<sizeof(listing_seen));strcpy(listing_seen,id);return listing_result;}

static const VSlot*slot_of(int s){for(int i=0;i<COUNT(v_slots);++i)if(v_slots[i].slot==s)return &v_slots[i];assert(0);return 0;}
/* a command as the game hands it to the hook: the T and the words */
static int command(int local,const char*line){
 char copy[256];const char*w[40];int n=0;
 assert(strlen(line)<sizeof(copy));strcpy(copy,line);
 for(char*p=strtok(copy," ");p;p=strtok(0," ")){assert(n<40);w[n++]=p;}
 return unc_migrate_command(local,n,w);
}
static int give(const VGram*g){const VSlot*s=slot_of(g->bytes[12]);return unc_migrate_receive(s->ip,s->port,g->bytes,(U32)g->n);}
static const VGram*find(const VGram*list,int count,int op,int from,int to){
 for(int i=0;i<count;++i)if(list[i].bytes[14]==op&&list[i].bytes[12]==from&&list[i].bytes[13]==to)return &list[i];
 assert(0);return 0;
}
static void session(int local){
 unc_migrate_end();memset(client_ui,0,sizeof(client_ui));memset(&peer,0,sizeof(peer));
 active=1;stage=2;join_local=local;peer.ip=slot_of(V_HOST)->ip;peer.port=(unsigned short)slot_of(V_HOST)->port;peer.type=3;peer.netid=4;
 *(U32*)(client_ui+(U32)local*UI_STRIDE+UI_STATE)=STATE_ACTIVE;
 sent_count=0;calls[0]=reliable[0]=0;reliable_local=-1;party_identity=0;pc_last_game_packet=clock_ms;
 party_result=follow_result=listing_result=0;listing_seen[0]=0;
}
static void give_roster(int local){for(int i=0;v_bootstrap[i];++i)assert(command(local,v_bootstrap[i])==1);}
int main(void){
 const VGram*offer=find(v_ums1,COUNT(v_ums1),MIG_OP_OFFER,V_HOST,V_SELF),*vote1=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_FIRST,V_SELF),
  *ready=find(v_election,COUNT(v_election),MIG_OP_READY,V_FIRST,V_SELF),*mine=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_SELF,V_FIRST);
 char proof[33],direct[33];int n;
 /* Explicit off. The commands and the datagrams are consumed, and nothing else happens. */
 migration_dvar="0";
 session(1);unc_migrate_note_xuid(slot_of(V_SELF)->xuid);give_roster(1);
 assert(mig_state()==MIG_IDLE&&!mig_has_session());
 assert(give(&v_hello[0])==1&&!sent_count);frame();assert(!sent_count&&!calls[0]);
 assert(!command(1,"T uncxp 1 2 3 4 5 6")&&!command(1,"T unc")&&!command(1,"T")&&!unc_migrate_receive(1,2,(const U8*)"T6IX1 pong",10)&&!unc_migrate_receive(1,2,(const U8*)"UMS",3));
 /* Explicit invalid settings stay off. */
 migration_dvar="0";session(1);unc_migrate_note_xuid(slot_of(V_SELF)->xuid);give_roster(1);assert(mig_state()==MIG_IDLE);
 migration_dvar="11";session(1);unc_migrate_note_xuid(slot_of(V_SELF)->xuid);give_roster(1);assert(mig_state()==MIG_IDLE&&!mig_env_test_mode());
 /* on: the roster is installed for the XUID of the connect message (hex without leading zeros, as the game writes it) */
 migration_dvar="1";session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);
 assert(mig_state()==MIG_STANDBY&&mig_env_test_mode()&&!mig_env_crash_test()&&!strncmp(status_dvar,"1 7 ",4));
 /* ... or for the party's XUID; for neither: refused */
 session(1);party_identity=0x0009000080000007ull;give_roster(1);assert(mig_state()==MIG_STANDBY);
 session(1);party_identity=0x0009000080000008ull;unc_migrate_note_xuid("9000080000008");give_roster(1);assert(mig_state()==MIG_IDLE);
 /* revision 4: the XUID this console asked for must be the one the host admitted. Had the host replaced it, the party's XUID does not stand in:
    the player goes on outside migration */
 session(1);party_identity=0x0009000080000007ull;unc_migrate_note_xuid("9000080000008");give_roster(1);assert(mig_state()==MIG_IDLE);
 /* another local player's command, or one outside the match: consumed and not acted on */
 session(1);unc_migrate_note_xuid("9000080000007");assert(command(0,v_bootstrap[0])==1);for(int i=1;v_bootstrap[i];++i)command(1,v_bootstrap[i]);assert(mig_state()==MIG_IDLE);
 session(1);unc_migrate_note_xuid("9000080000007");stage=3;give_roster(1);assert(mig_state()==MIG_IDLE);
 /* the plan: acknowledged as a reliable command of the joined player; then Hello to both eligible peers on the match's socket */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);
 assert(command(1,v_plan)==1&&reliable_local==1&&!strcmp(reliable,v_plan_ack)&&command(1,v_plan_commit)==1);
 frame();
 n=0;for(int i=0;i<sent_count;++i)if(sent[i].n==64&&sent[i].bytes[14]==MIG_OP_HELLO)++n;
 assert(n==2&&sent_count==5&&!calls[0]);   /* two Hello, two probes, one Reach */
 for(int i=0;i<sent_count;++i){const VSlot*s=slot_of(sent[i].bytes[13]);assert(sent[i].ip==s->ip&&sent[i].port==s->port&&sent[i].bytes[12]==V_SELF);}
 /* the host's Hello is answered with an Echo; the host offers; this player votes with the file's bytes */
 sent_count=0;assert(give(&v_hello[0])==1&&sent_count==1&&sent[0].bytes[14]==MIG_OP_ECHO);
 assert(give(offer)==1&&mig_pending());clock_ms+=100;sent_count=0;frame();
 n=0;for(int i=0;i<sent_count;++i)if(sent[i].bytes[14]==MIG_OP_VOTE&&sent[i].bytes[13]==V_FIRST){assert(sent[i].n==mine->n&&!memcmp(sent[i].bytes,mine->bytes,(size_t)mine->n));++n;}
 /* F130: the election stands (the host offered): the game's start of a migration, in its order, once; and the game's timeout is
    held for the joined player while the election is open, for nobody else */
 assert(n==1&&!strcmp(calls,"menu1:22;fade;pers1;")&&*(U32*)(client_ui+UI_STRIDE+UI_MIGRATION)==1);
 assert(unc_migrate_hold(1)==1&&unc_migrate_hold(0)==0&&unc_migrate_hold(1)==1);
 clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;"));
 /* the other vote and the new host's Ready: the session, the party and the lobby return aimed at the new host, then the game's
    own reconnect */
 assert(give(vote1)==1&&give(ready)==1&&mig_state()==MIG_DECIDED&&!strcmp(calls,"menu1:22;fade;pers1;")&&!unc_migrate_hold(1));
 /* F131: IN_Frame also runs inside CG_DrawActiveFrame: from there nothing of the game is touched, however often it runs. Only the
    call between frames reconnects, for the joined player, once, and says so (the game's timeout is not judged in that frame) */
 party_result=1;follow_result=1;clock_ms+=100;unc_migrate_frame();unc_migrate_frame();
 assert(!strcmp(calls,"menu1:22;fade;pers1;")&&peer.ip==slot_of(V_HOST)->ip&&*(U32*)(client_ui+UI_STRIDE+UI_STATE)==STATE_ACTIVE);
 assert(!unc_migrate_outer(0)&&!unc_migrate_outer(2)&&!unc_migrate_outer(-1)&&!unc_migrate_outer(4)&&!strcmp(calls,"menu1:22;fade;pers1;"));
 assert(unc_migrate_outer(1)==1&&!unc_migrate_outer(1)&&party_seen==strtoull(slot_of(V_SUCCESSOR)->xuid,0,16)&&party_seen);
 assert(!strcmp(calls,"menu1:22;fade;pers1;aim;party;moved;migrate1;qport;")&&peer.ip==slot_of(V_SUCCESSOR)->ip&&peer.port==slot_of(V_SUCCESSOR)->port&&peer.type==3&&peer.netid==4);
 clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;aim;party;moved;migrate1;qport;"));       /* once */
 {U32 followed_count=0,not=0,shown=0,held_tenths=99,lobby_bits=0;
  assert(sscanf(status_dvar,"3 7 3 6 %*u %*u %*u %*u %*u %u %u %u %u",&followed_count,&shown,&held_tenths,&lobby_bits)==4);not=followed_count&255;
  assert(followed_count>>8==1&&!not&&shown==1&&held_tenths<=1&&lobby_bits==3);}
 /* the new host names its listing: passed to the lobby return, only with the switch on and in the match, and only in that form */
 listing_result=1;assert(command(1,"T uncmigl ABC234")==1&&!strcmp(listing_seen,"ABC234"));
 {U32 lobby_bits=0;assert(sscanf(status_dvar,"3 7 3 6 %*u %*u %*u %*u %*u %*u %*u %*u %u",&lobby_bits)==1&&lobby_bits==7);}
 listing_seen[0]=0;assert(command(0,"T uncmigl ABC234")==1&&command(1,"T uncmigl")==1&&command(1,"T uncmigl ABC234 9")==1&&!listing_seen[0]);
 migration_dvar="0";assert(command(1,"T uncmigl ABC234")==1&&!listing_seen[0]);migration_dvar="1";
 /* the connect message's challenge, as the game writes it (a signed decimal): the file's proof */
 {char text[16];snprintf(text,sizeof(text),"%d",(int)v_challenge);assert(unc_migrate_proof(text,proof)&&!strcmp(proof,v_proof));}
 assert(unc_migrate_proof("-1",proof)&&mig_proof(0xffffffffu,clock_ms,direct)&&!strcmp(proof,direct)&&strcmp(proof,v_proof));
 assert(!unc_migrate_proof("",proof)&&!unc_migrate_proof("12x",proof)&&!unc_migrate_proof("12345678901",proof)&&!unc_migrate_proof(0,proof));
 clock_ms+=MIG_PROOF_MS;assert(!unc_migrate_proof("1",proof));
 /* no proof outside a reconnect */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);assert(mig_state()==MIG_STANDBY&&!unc_migrate_proof("1",proof));
 /* not in the match proper when the Ready comes (loading, state 9): the game's steps are not taken */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 give(offer);clock_ms+=100;frame();give(vote1);*(U32*)(client_ui+UI_STRIDE+UI_STATE)=9;give(ready);clock_ms+=100;frame();
 assert(mig_state()==MIG_DECIDED&&!strcmp(calls,"menu1:22;fade;pers1;")&&peer.ip==slot_of(V_HOST)->ip);
 /* already in a migration state (the game's own) when the election opens: no screen of this file's, and on the Ready its
    saved values are left alone */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 *(U32*)(client_ui+UI_STRIDE+UI_MIGRATION)=1;give(offer);clock_ms+=100;frame();assert(!calls[0]);
 give(vote1);give(ready);clock_ms+=100;frame();
 assert(!strcmp(calls,"menu1:22;fade;aim;party;moved;migrate1;qport;"));
 /* F130: still loading when the election opens (state 9): no screen then; in the match proper by the Ready: the whole start
    sequence at that point */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 *(U32*)(client_ui+UI_STRIDE+UI_STATE)=9;give(offer);clock_ms+=100;frame();assert(!calls[0]&&unc_migrate_hold(1)==1);
 give(vote1);*(U32*)(client_ui+UI_STRIDE+UI_STATE)=STATE_ACTIVE;give(ready);clock_ms+=100;frame();
 assert(!strcmp(calls,"menu1:22;fade;pers1;aim;party;moved;migrate1;qport;"));
 /* F130: an election that ends with no new host while the match is still there (the old host stayed): "not migrating", the
    sound back, the HUD rebuilt, once; the game's timeout is judged again */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 give(offer);clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;")&&unc_migrate_hold(1)==1);
 clock_ms+=MIG_ELECTION_MS;frame();
 assert(mig_state()==MIG_ENDED&&!strcmp(calls,"menu1:22;fade;pers1;fadein;first1;")&&!*(U32*)(client_ui+UI_STRIDE+UI_MIGRATION)&&!unc_migrate_hold(1));
 clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;fadein;first1;"));
 /* F130: the hold has its own end, whatever the state says */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 give(offer);assert(mig_pending()&&unc_migrate_hold(1)==1);clock_ms+=HOLD_MS-1;assert(unc_migrate_hold(1)==1);clock_ms+=1;assert(mig_pending()&&!unc_migrate_hold(1));
 /* F130: the session ends with the screen up: nothing of it is left for the next session */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 give(offer);clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;"));
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 give(offer);clock_ms+=100;frame();assert(!strcmp(calls,"menu1:22;fade;pers1;"));
 /* the session leaves the match (back to the lobby), or ends: everything is forgotten */
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);assert(mig_state()==MIG_STANDBY);stage=3;frame();assert(mig_state()==MIG_IDLE);
 session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);assert(mig_state()==MIG_STANDBY);unc_migrate_end();assert(mig_state()==MIG_IDLE&&!mig_env_is_me(0x0009000080000007ull));
 /* level 2: an election may open on the host's silence; with game packets still arriving it does not */
 migration_dvar="2";session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 assert(mig_env_crash_test()&&give(&v_hello[0])==1);
 clock_ms+=MIG_SEEN_MS+100;pc_last_game_packet=clock_ms-100;frame();assert(mig_state()==MIG_STANDBY);
 clock_ms+=TRAFFIC_MS;frame();assert(mig_state()==MIG_ELECTING);
 migration_dvar="1";session(1);unc_migrate_note_xuid("9000080000007");give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 assert(give(&v_hello[0])==1);clock_ms+=60000;pc_last_game_packet=0;frame();assert(mig_state()==MIG_STANDBY);
 /* revision 5: what this build announces in a connect message, only with the switch on and only in a join */
 {char cap[8];migration_dvar="1";session(1);assert(unc_migrate_capability(cap)&&!strcmp(cap,v_cap_wiiu)&&!strcmp(v_cap_key,"uncMigCap"));
  migration_dvar="2";assert(unc_migrate_capability(cap)&&!strcmp(cap,v_cap_wiiu));
  migration_dvar=0;assert(unc_migrate_capability(cap)&&!strcmp(cap,"2.2.2"));migration_dvar="0";assert(!unc_migrate_capability(cap));
  migration_dvar="1";active=0;assert(!unc_migrate_capability(cap));active=1;}
 /* Automatic recovery on a normal LAN join. The donor and current build are
    bound on bootstrap. Never advertise as successor or through a relay. */
 migration_dvar=0;
 session(1);unc_migrate_note_xuid("9000080000007");
 char capability[8];
 current_version=0;
 assert(unc_migrate_capability(capability)&&!strcmp(capability,"2.2.2")); /* challenge precedes gamestate */
 give_roster(1);assert(!mig_has_session());
 current_version=1;relayed=1;
 assert(!unc_migrate_capability(capability));give_roster(1);assert(!mig_has_session());
 relayed=0;peer.ip=0xcb007101u;
 assert(!unc_migrate_capability(capability));give_roster(1);assert(!mig_has_session());
 peer.ip=slot_of(V_HOST)->ip;peer.port++;
 give_roster(1);assert(mig_state()==MIG_IDLE);
 peer.port--;give_roster(1);assert(mig_state()==MIG_STANDBY);
 current_version=0;frame();assert(mig_state()==MIG_IDLE&&!mig_has_session());
 current_version=1;give_roster(1);command(1,v_plan);command(1,v_plan_commit);
 assert(mig_env_crash_test()&&give(&v_hello[0]));
 clock_ms+=MIG_SEEN_MS+1;frame();assert(mig_pending()&&!mig_standing()&&unc_migrate_hold(1)&&!calls[0]);
 clock_ms+=MIG_VOTE_AFTER_MS;frame();assert(mig_standing()&&!strcmp(calls,"menu1:22;fade;pers1;"));
 assert(give(vote1)&&give(ready));assert(mig_state()==MIG_DECIDED&&!unc_migrate_proof("1",proof));
 assert(unc_migrate_outer(1)&&!unc_migrate_outer(1));
 assert(!strcmp(calls,"menu1:22;fade;pers1;aim;party;moved;migrate1;qport;"));
 current_version=0;frame();assert(unc_migrate_proof("1",proof)); /* successor gamestate pending */
 assert(!unc_migrate_proof("4294967296",proof)&&!unc_migrate_proof("-2147483649",proof));
 assert(command(1,v_transition[0])&&!pending.open);
 peer.port++;assert(!unc_migrate_proof("1",proof));peer.port--;
 current_version=1;
 for(int i=0;v_transition[i];++i)assert(command(1,v_transition[i]));
 assert(mig_state()==MIG_STANDBY&&CURRENT.roster.host==V_SUCCESSOR&&!unc_migrate_proof("1",proof));
 /* Teardown during an incomplete bootstrap must discard its partial state. */
 session(1);unc_migrate_note_xuid("9000080000007");command(1,v_bootstrap[0]);
 assert(mig_has_session()&&pending.open);unc_migrate_end();assert(!mig_has_session());
 /* an XUID that is not hex, or too long, is not taken */
 session(1);unc_migrate_note_xuid("90000800000070000");unc_migrate_note_xuid("xyz");unc_migrate_note_xuid("");assert(!mig_env_is_me(0x0009000080000007ull)&&!mig_env_is_me(0));
 puts("PASS: the migration follower in the game (F148): automatic LAN crash recovery, relay and version checks, explicit off; roster by the console's XUID; acknowledgement, Hello and the vote on the match's socket; "
      "the migration screen and the timeout hold while an election stands; on Ready the session, the party and the lobby return aimed at the new host, the game's own reconnect and the "
      "file's proof; an election without a new host undone; the new host's listing; every game step only between frames; nothing outside the match");
 return 0;
}
