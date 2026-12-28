#include "unc_badges.h"
/* F148: earning into the local UNC profile. The matching PC protocol is 0706af4f.

   The Windows build of UNC (Erick's, ERICK-upstream-20261122, WII_U_MATCHMAKING_PROGRESSION_MIGRATION.md) awards
   rank XP, career totals, wins and the match report with reliable server commands of its own, because a System
   Link match has no stats link between host and player. This file is both ends of those commands on the console,
   word for word the Windows formats, so a Wii U player earns on a Windows host and a Windows player on a Wii U host.

     T uncxp <match lo> <match hi> <authority lo> <authority hi> <sequence> <amount>
     T unccareer <match lo> <match hi> <mode> <score> <kills> <deaths> <assists> <headshots> <outcome 0..3>
     T uncaar <match lo> <match hi>
     T uncwin <match start time> <award: a game type's number, or 32 for Combat Training>
     T uncgunxp <item> <xp>
     T uncmod <match lo> <match hi>
     T unczmstats 0
     T unczmstat <slot> <name> <delta>

   Every number is decimal text. A 64-bit id travels as two 32-bit words, low word first.

   The player's side (any host):
   - unc_cg_deploy   entry hook on CG_DeployServerCommand(local client). A command whose first word is T and whose
                     second begins with "unc" is taken here. Persistent awards require an armed public UNC session
                     and the primary player's mounted earned profile. Display-only Zombies rows work even when
                     the match blocks earning. A playlist alone grants no eligibility.
     uncxp           once for each (match, authority, sequence): a known stream takes only a higher sequence. The XP is
                     held to the rank table's maximum. On a rank-up: RANK, MINXP and MAXXP of the new rank, and each
                     passed rank's unlock tokens, as the game's own host code does for an online player
                     (GScr_AddRankXPToPlayerEnt). The first award of a match copies the stats to the stable set.
     unccareer       once for each match id: score, CAREER_SCORE, kills, deaths, assists, headshots, wins, losses, ties
                     in PlayerStatsList, and the same (but CAREER_SCORE) in PlayerStatsByGameType for the mode.
     uncaar          once for each match id: AfterActionReportStats (xpEarned = what uncxp gave in this match,
                     matchBonus 0, miscBonus 0, valid 1, lobbyPopup "summary"), and the stable set's RANKXP and RANK
                     put back to what they were before this match's XP, which is what the stock report subtracts.
     uncwin          once for each (connection, start time): wins for the game type, or combatTrainingWins.
   - unc_aar_self    (F146) stands at Engine.GetAARScoreboard's test of which scoreboard row is the player's: see it.

   The host's side (this console hosts a UNC Multiplayer matchmaking match):
   - unc_should_award    stands at GScr_AddRankXP's call of LiveStats_ShouldSetStats: yes for such a match, so the
                         script's XP events reach the award call as they do online; otherwise the game's answer.
   - unc_award_site      (unc_award.S) stands at GScr_AddRankXP's call of GScr_AddRankXPToPlayerEnt. For such a match the
                         XP is sent and the routine ends there, before its medal, player-stat and weapon-XP parts, as on
                         Windows; otherwise the game's call.
   - unc_add_rank_xp     entry hook on GScr_AddRankXPToPlayerEnt(entity, client, value): for such a match the XP is sent
                         to that player as uncxp and the game's routine (which writes the host's copy of the player's
                         online stats) is not run; otherwise the game's routine.
   - unc_sv_match_end    stands at GScr_ExitLevel's call of SV_MatchEnd: when the match ended as a match (g_gameEnded
                         is 1), each active player who is not a spectator gets unccareer and everyone gets uncaar.
   - unc_award_new_game  called from the G_InitGame hook: a new match gets a new match id; a round restart keeps it.

   F122 adds T unczm <stat 0..10> <delta>, both ends, for a Zombies matchmaking game (see add_zm and unc_zm_stat_gate).

   The untagged commands use the native reliable command cursor. They cannot deduplicate a command
   resent by a different host as a new award without a protocol change. */
#include "endpoint.h"
extern int primary_client(void),Dvar_GetInt(const void*),Dvar_GetBool(const void*),is_server_running(void);
extern void*Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);
extern U32 Sys_Milliseconds(void);
extern volatile U32 session_modes;
extern volatile U8 client_ui[];
extern U8*host_clients;
extern U8*native_cgs,*pc_client_connections;
extern volatile U32 active,stage;
extern int join_local,host_enabled(void),unc_match_modified(void),unc_effective_unlock(void),unc_legacy_host(void);
extern int native_xp_path(void*,int),native_item_valid(int),unc_gun_cap(int);
extern unsigned long long native_gun_scaled(int,const int*);
extern const U8*native_score_row(int,int);
extern U8*unc_profile_stats(int);extern int unc_profile_owner(void),unc_profile_slot(void);extern void unc_profile_make_stable(void),unc_rank_changed(void);
extern int unc_profile_note_read(const char*,char*,U32),unc_profile_note_write(const char*,const char*,U32);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern int unc_achievement(const char*,int),unc_link_session(void),unc_migrate_command(int,int,const char*const*);extern U8 native_g_entities[];   /* F125 */
extern void saved_cg_deploy(int),saved_add_rank_xp(void*,int,const int*);
extern int unc_chat_command(int,int,const char*const*);   /* F131: unc_chat.c */
/* the game's */
extern U8*native_sys_value(int);extern const char*native_va(const char*,...);
extern void native_sv_send_command(int,int,const char*),native_sv_match_end(void),native_random8(U8*,U32);
extern int native_set_player_stat(int,int,const char**,U8*,U32),native_get_player_stat(int,const char**,const U8*);
extern int native_ddl_move_to_path(const void*,void*,int,const char**),native_ddl_set_string(void*,const char*,U8*),native_ddl_set_uint(void*,U32,U8*);
extern U32 native_ddl_get_uint(void*,const U8*);
extern int native_unlock_path(void*,int),native_rank_for_xp(int),native_max_xp(void),native_min_xp_for_rank(int),native_max_xp_for_rank(int);
extern const U8*native_unlocks_for_rank(int);
extern int native_scr_type(int,U32),Scr_GetNumParam(int),native_scr_int(int,U32);extern const char*Scr_GetString(int,U32);   /* F122: a script call's parameters */
extern const char*native_gametype_name(int);extern int native_gametype_index(const char*),native_should_set_stats(void);
extern U8 native_stats_root[],native_rank_table[];
extern void*volatile native_disable_setdstat;extern U8*volatile native_level_clients;extern volatile int native_team_scores[];

enum{SYSTEM_LINK=2,ONLINE=4,ZOMBIES=16,UI_STRIDE=0x464,UI_STATE=8,PRIMED=9,
     ARGS_COUNT=0x84,ARGS_VALUES=0xa4,RANK_TABLE_VALID=0xc04,UNLOCK_SLOTS=20,
     SLOTS=18,SV_CLIENT=0x4e100,SV_ACTIVE=5,G_CLIENT=0x5880,G_TEAM=0x5544,G_SCORE=0x5618,G_KILLS=0x561c,G_ASSISTS=0x5620,G_DEATHS=0x5624,G_HEADSHOTS=0x5648,
     TEAM_ALLIES=1,TEAM_AXIS=2,TEAM_SPECTATOR=9,COMBAT_TRAINING=32,RELIABLE=1,SCRIPT_STRING=2,SCRIPT_INTEGER=7,G_ENTITY=0x340,G_ENTITY_CLIENT=0x15c};
typedef struct{U32 lo,hi;}Id;
typedef struct{Id match,authority;U32 sequence;}Stamp;
typedef struct{U32 words[8];}State;                      /* room for the game's ddlState_t (24 bytes) */
static int same(Id a,Id b){return a.lo==b.lo&&a.hi==b.hi;}
static int none(Id a){return !(a.lo|a.hi);}

/* ---- counters for the support log ---- */
static U32 n_xp,n_gain,n_dup,n_career,n_report,n_win,n_refused,n_other,n_sent,n_zm,n_win_sent,n_ach_sent;
static U32 n_gun,n_local;
static char status_text[320];
static char*put(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*dec(char*p,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}
const char*unc_award_status(void){
 char*p=put(status_text,"xp=");p=dec(p,n_xp);p=put(p," gain=");p=dec(p,n_gain);p=put(p," dup=");p=dec(p,n_dup);
 p=put(p," career=");p=dec(p,n_career);p=put(p," report=");p=dec(p,n_report);p=put(p," win=");p=dec(p,n_win);
 p=put(p," refused=");p=dec(p,n_refused);p=put(p," other=");p=dec(p,n_other);p=put(p," sent=");p=dec(p,n_sent);p=put(p," zm=");p=dec(p,n_zm);p=put(p," wins_sent=");p=dec(p,n_win_sent);p=put(p," ach_sent=");p=dec(p,n_ach_sent);
 p=put(p," gun=");p=dec(p,n_gun);p=put(p," local=");dec(p,n_local);
 return status_text;
}

/* ---- shared ---- */
static int is(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static int lower(int c){return c>='A'&&c<='Z'?c+32:c;}
static int same_name(const char*a,const char*b){while(*a&&lower(*a)==lower(*b)){++a;++b;}return !*a&&!*b;}
static int hosting(void){
 return !active&&host_enabled()&&(session_modes&SYSTEM_LINK)&&!(session_modes&ONLINE);
}
static int remote_armed,join_denied,match_denied,migrating,authority_seen,guest_playing;
static Id denied_match;
static U32 host_denied,notice_sent;
static int modded(void){
 return unc_match_modified()||(!(session_modes&ZOMBIES)&&unc_effective_unlock());
}
static int host_restricted(void){
 static void*pin;
 if(!pin)pin=Dvar_FindVar("ub_unc_host_pin");
 const char*s=pin?Dvar_GetString(pin):0;
 return (s&&*s)||modded();
}
int unc_award_host_blocked(void){
 if(host_restricted())__atomic_store_n(&host_denied,1,__ATOMIC_RELEASE);
 return __atomic_load_n(&host_denied,__ATOMIC_ACQUIRE)!=0;
}
static int guest(void){return active&&stage==2&&remote_armed&&join_local==primary_client()&&!migrating;}
int unc_award_blocked(void){
 if(!unc_link_session())return 1;
 if(hosting())return unc_award_host_blocked();
 if(!guest()||join_denied||match_denied)return 1;
 if(modded())match_denied=1;
 return match_denied;
}
static int primed(int local){
 if((U32)local>=4||local!=primary_client())return 0;
 U32 s=*(volatile U32*)(client_ui+(U32)local*UI_STRIDE+UI_STATE);
 return s==PRIMED||s==PRIMED+1;
}
static int armed(int local){
 return primed(local)&&unc_link_session()&&(hosting()||guest());
}
static int progression(void){return hosting()&&!(session_modes&ZOMBIES)&&!unc_award_host_blocked();}
static int word(const char*s,U32*out){
 if(!s||!*s)return 0;
 U32 v=0;
 for(;*s;++s){if(*s<'0'||*s>'9')return 0;U32 d=(U32)(*s-'0');if(v>(0xffffffffu-d)/10)return 0;v=v*10+d;}
 *out=v;return 1;
}
static int number(const char*s,int*out){                 /* a whole number with an optional minus sign */
 if(!s)return 0;int neg=*s=='-';if(neg)++s;
 U32 v;if(!word(s,&v)||v>(neg?0x80000000u:0x7fffffffu))return 0;
 *out=neg?(int)(0u-v):(int)v;return 1;
}

/* ---- the player's side ---- */
static const char*const LIST="PlayerStatsList",*const BY_MODE="PlayerStatsByGameType",*const VALUE="StatValue",*const REPORT="AfterActionReportStats";
static U32 get_stat(const U8*stats,const char*name){const char*p[3]={LIST,name,VALUE};return (U32)native_get_player_stat(3,p,stats);}
static int set_stat(U8*stats,const char*name,U32 v){const char*p[3]={LIST,name,VALUE};return native_set_player_stat(0,3,p,stats,v);}
/* Add to a counter and keep the old value if the field cannot hold the sum. */
static void add_path(U8*stats,int n,const char**p,U32 delta){
 if(!delta)return;
 U32 old=(U32)native_get_player_stat(n,p,stats),sum=old+delta;
 if(sum<old||(int)sum<0||!native_set_player_stat(0,n,p,stats,sum)||(U32)native_get_player_stat(n,p,stats)!=sum)native_set_player_stat(0,n,p,stats,old);
}
static struct{Id match;U32 xp;int complete;}report;
/* F146: the stock match report's own row (the owner, 2026-12-06: the report had the XP bar and no K/D or other figures).
   The game's report builds its STATS pane from the saved match scoreboard's row marked isSelf, and marks a row so when its
   player id is the console account's (Engine.GetAARScoreboard, 0x028d6f58: bl Live_GetXuid). On a UNC match's scoreboard
   the ids are the host's, so no row was the player's and the pane stayed empty. unc_aar_self stands at that call
   (unc_aar_self_site, unc_award.S) and answers a 64-bit value the game compares with the row's id: the id itself when the
   row is this player's, its complement when not. For the match whose UNC report was just completed that is decided by
   the client number this console had in it (aar_client, taken when the report's command arrived; forgotten at the next
   connection); at any other time, and when the scoreboard does not have the row, by the game's own test.
   The match scoreboard: 0xd38 bytes a local client at 0x102a50e8, rows of 0x98 (id at +0, client number at +0x18), the
   number of rows at +0xbb4; a row's place by score is turned into its stored row by the game's own routine (0x02093048). */
extern unsigned long long native_live_xuid(int);
extern int native_cg_client_num(int),native_sb_row_by_score(int,int,int);
extern volatile U8 native_match_scoreboard[];
enum{SB_LOCAL=0xd38,SB_ROW=0x98,SB_ROW_CLIENT=0x18,SB_COUNT=0xbb4,SB_ROWS=18,SB_ALL_TEAMS=10};
static int aar_client=-1,zm_self=-1;
static U32 aar_headshots;static Id aar_headshots_match;          /* the host's career message of a match: its headshots, for that match's report */
static Stamp streams[32];static U32 next_stream;
static Id careers[32];static U32 next_career;
static Id reports[32];static U32 next_report;
static struct{U32 connection;int start,valid;}wins[16];static U32 next_win,connection,was_connected;
static struct{U32 seq;int valid;}cursor;
static struct{int valid,client,score;Stamp award;}fallback;

/* CG_ExecuteNewServerCommands increments cgs.serverCommandSequence before calling CL_GetServerCommand.
   The latter publishes lastExecutedServerCommand on this very connection before dispatching tokens.
   Require both sides of that handoff for untagged deltas, including during reconnect. */
static int reliable(int local){
 if(!native_cgs||!pc_client_connections)return 0;
 U32 s=*(volatile U32*)(native_cgs+(U32)local*0x5968+0x24);
 const volatile U8*c=pc_client_connections+(U32)local*0x358a8;
 if(!s||s!=*(const volatile U32*)(c+0x4348)||(int)(*(const volatile U32*)(c+0x4344)-s)<0)return 0;
 if(cursor.valid&&(int)(s-cursor.seq)<=0)return 0;
 cursor.seq=s;cursor.valid=1;
 return 1;
}

static U8*earning(int local,int zombies){                  /* F122: the Multiplayer commands in Multiplayer, unczm in Zombies */
 if(!armed(local)||!(session_modes&ZOMBIES)!=!zombies||unc_award_blocked())return 0;
 return unc_profile_slot()==0?unc_profile_stats(0):0;       /* F121: the earned profile only; the unlock-all one earns nothing */
}
/* A saved level ahead of RANKXP must survive the first earned point. Raise
   XP to the corresponding native floor before the stable copy and do not pay
   historical levels a second time. Prestige resets both fields in the profile. */
static int reconcile_rank(U8*stats,int max){
 U32 xp=get_stat(stats,"RANKXP"),saved=get_stat(stats,"RANK");
 if(max<=0||xp>(U32)max)return 0;
 if(!saved||saved>=(U32)96||native_rank_for_xp((int)xp)>=(int)saved)return 1;
 if((int)saved>native_rank_for_xp(max))return 0;
 int floor=native_min_xp_for_rank((int)saved);
 if(floor<=(int)xp||floor>max||native_rank_for_xp(floor)!=(int)saved)return 0;
 if(!set_stat(stats,"RANKXP",(U32)floor)||get_stat(stats,"RANKXP")!=(U32)floor){
  set_stat(stats,"RANKXP",xp);return 0;
 }
 set_stat(stats,"MINXP",(U32)floor);
 set_stat(stats,"MAXXP",(U32)native_max_xp_for_rank((int)saved));
 unc_rank_changed();
 return 1;
}
static void add_xp(U8*stats,const Stamp*a,U32 amount){
 if(!native_rank_table[RANK_TABLE_VALID]||none(a->match)||none(a->authority)||!a->sequence){++n_refused;return;}
 Stamp*known=0;
 for(U32 i=0;i<32;++i)if(streams[i].sequence&&same(streams[i].match,a->match)&&same(streams[i].authority,a->authority))known=streams+i;
 if(known&&a->sequence<=known->sequence){++n_dup;return;}
 int max=native_max_xp();
 if(!reconcile_rank(stats,max)){++n_refused;return;}
 U32 old=get_stat(stats,"RANKXP");
 if(old>=(U32)max){++n_refused;return;}
 U32 gain=amount>(U32)max-old?(U32)max-old:amount,now=old+gain;
 int first=!same(report.match,a->match);
 if(first)unc_profile_make_stable();
 if(!set_stat(stats,"RANKXP",now)||get_stat(stats,"RANKXP")!=now){set_stat(stats,"RANKXP",old);++n_refused;return;}
 if(known)known->sequence=a->sequence;else streams[next_stream++%32]=*a;
 if(first){report.match=a->match;report.xp=0;report.complete=0;}
 report.xp+=gain;++n_xp;n_gain+=gain;
 int was=native_rank_for_xp((int)old),rank=native_rank_for_xp((int)now);
 int saved=(int)get_stat(stats,"RANK");
 if(saved>was&&saved<=native_rank_for_xp(max))was=saved;
 if(rank<=saved)return;
 if(!set_stat(stats,"RANK",(U32)rank))return;
 unc_rank_changed();
 set_stat(stats,"MINXP",(U32)native_min_xp_for_rank(rank));
 set_stat(stats,"MAXXP",(U32)native_max_xp_for_rank(rank));
 for(int r=was+1;r<=rank;++r){
  const U8*tokens=native_unlocks_for_rank(r);
  if(!tokens)continue;
  for(int slot=0;slot<UNLOCK_SLOTS;++slot){
   State s;
   if(tokens[slot]&&native_unlock_path(&s,slot)){
    U32 before=native_ddl_get_uint(&s,stats),after=before+tokens[slot];
    if(after>before&&(!native_ddl_set_uint(&s,after,stats)||native_ddl_get_uint(&s,stats)!=after))
     native_ddl_set_uint(&s,before,stats);
   }
  }
 }
}
static void add_career(U8*stats,Id match,const U32*v){     /* mode score kills deaths assists headshots outcome */
 if(none(match)||v[0]>=32||v[1]>0x7fffffffu||v[2]>65535||v[3]>65535||v[4]>65535||v[5]>65535||v[6]>3){++n_refused;return;}
 for(U32 i=0;i<32;++i)if(same(careers[i],match)){++n_dup;return;}
 const char*mode=native_gametype_name((int)v[0]);
 if(!mode||!*mode){++n_refused;return;}
 careers[next_career++%32]=match;
 aar_headshots=v[5];aar_headshots_match=match;                 /* F146 */
 const struct{const char*name;U32 delta;}c[9]={{"score",v[1]},{"CAREER_SCORE",v[1]},{"kills",v[2]},{"deaths",v[3]},{"assists",v[4]},{"headshots",v[5]},
                                                {"wins",v[6]==1},{"losses",v[6]==2},{"ties",v[6]==3}};
 for(int i=0;i<9;++i){
  const char*a[3]={LIST,c[i].name,VALUE},*b[4]={BY_MODE,mode,c[i].name,VALUE};
  add_path(stats,3,a,c[i].delta);
  if(i!=1)add_path(stats,4,b,c[i].delta);
 }
 ++n_career;
}
static void complete_report(U8*stats,Id match){
 if(none(match)){++n_refused;return;}
 for(U32 i=0;i<32;++i)if(same(reports[i],match)){++n_dup;return;}
 U32 xp=same(report.match,match)?report.xp:0,now=get_stat(stats,"RANKXP");
 U8*stable=unc_profile_stats(2);
 if(now<xp||!stable){++n_refused;return;}
 if(!set_stat(stable,"RANKXP",now-xp)||!set_stat(stable,"RANK",(U32)native_rank_for_xp((int)(now-xp)))){++n_refused;return;}
 const char*earned[2]={REPORT,"xpEarned"},*bonus[2]={REPORT,"matchBonus"},*misc[2]={REPORT,"miscBonus"},*valid[2]={REPORT,"valid"},*popup[2]={REPORT,"lobbyPopup"};
 State s;
 if(native_set_player_stat(0,2,earned,stats,xp)&&native_set_player_stat(0,2,bonus,stats,0)&&native_set_player_stat(0,2,misc,stats,0)&&
    native_set_player_stat(0,2,valid,stats,1)&&native_ddl_move_to_path(native_stats_root,&s,2,popup)&&native_ddl_set_string(&s,"summary",stats)){
  reports[next_report++%32]=match;
  report.match=match;report.xp=xp;report.complete=1;++n_report;
  {const char*heads[2]={REPORT,"headShots"};native_set_player_stat(0,2,heads,stats,same(aar_headshots_match,match)?aar_headshots:0);}       /* F146: the report's own figure; a set without the field is left */
 }else ++n_refused;
}
/* F130: as LiveStats_AddUNCMPWin on Windows, a win is counted only for a party game type: the game types table's isParty
   (column 9 of the game types table reads "party"). A row is three words; the third holds hardcoreAllowed 0x80000000,
   isValid 0x40000000, isParty 0x20000000, then the table row (LiveStats_GetGameTypeName 0x026c0c10 reads the same word). */
extern const U32 native_gametype_rows[];
static int party_game(int award){U32 w=native_gametype_rows[(U32)award*3+2];return (w&0x40000000u)&&(w&0x20000000u);}
unsigned long long unc_aar_self(int controller,int local,int place,U32 hi,U32 lo){
 unsigned long long id=((unsigned long long)hi<<32)|lo;
 int self=(session_modes&ZOMBIES)?zm_self:(report.complete?aar_client:-1);
 if(self>=0&&(U32)local<2){
  const volatile U8*board=native_match_scoreboard+(U32)local*SB_LOCAL;
  U32 n=*(const volatile U32*)(board+SB_COUNT);
  if(n&&n<=SB_ROWS&&(U32)place<n){
   U32 row=(U32)native_sb_row_by_score(local,place,SB_ALL_TEAMS);
   if(row<n)return *(const volatile int*)(board+row*SB_ROW+SB_ROW_CLIENT)==self?id:~id;
  }
 }
 return native_live_xuid(controller);
}
static void add_win(U8*stats,int start,int award){
 for(U32 i=0;i<16;++i)if(wins[i].valid&&wins[i].connection==connection&&wins[i].start==start){++n_dup;return;}
 if(award==COMBAT_TRAINING){const char*p[1]={"combatTrainingWins"};add_path(stats,1,p,1);}
 else{
  const char*mode=award>=0&&award<32&&party_game(award)?native_gametype_name(award):0;
  if(!mode||!*mode){++n_refused;return;}
  const char*p[4]={BY_MODE,mode,"wins",VALUE};add_path(stats,4,p,1);
 }
 wins[next_win%16].connection=connection;wins[next_win%16].start=start;wins[next_win%16].valid=1;++next_win;++n_win;
}
/* F122: the Windows build's eleven Zombies stats, in the order of their numbers on the wire (unc_zombie_stats.h) */
static const char*const ZM_STATS[11]={"time_played_total","weighted_downs","weighted_rounds_played","kills","rounds","downs","deaths","headshots","revives","wins","losses"};

/* All eleven fields use the existing T unczm order. Sources are exclusive:
   never combine stock with earned, or pass either read-only view to an award. */
extern const U8*zr_earned(void),*zr_stock(void);
static int zr_row(const U8*set,char*text){
 char*p=text;int any=0;
 if(!set)return 0;
 for(int i=0;i<11;++i){
  U32 n=get_stat(set,ZM_STATS[i]);
  if(n>0x7fffffffu)return 0;
  any|=n!=0;
  if(i)*p++=',';
  p=dec(p,n);
 }
 return any;
}
static void zr_frontend(int local){
 static int last_owner=-1,last_slot=-1,source;
 static char last[128];
 static U32 check;
 static int rescan;
 int owner=(session_modes&(ZOMBIES|ONLINE))==ZOMBIES?unc_profile_owner():-1;
 int slot=owner>=0?unc_profile_slot():-1;
 if((U32)owner>=4||slot<0){
  if(last_owner>=0){
   Dvar_SetFromStringByName("ub_unc_zm_source","");
   Dvar_SetFromStringByName("ub_unc_zm_career","");
   Dvar_SetFromStringByName("ub_unc_zm_owner","");
   source=0;last[0]=0;last_owner=last_slot=-1;
  }
  return;
 }
 if(primed(local)||is_server_running()||(active&&stage!=3)||migrating){rescan=1;return;}
 U32 now=Sys_Milliseconds();
 int changed=rescan||last_owner!=owner||last_slot!=slot;
 if(!changed&&(int)(now-check)<0)return;
 check=now+1000;rescan=0;
 char text[128],who[12];int next;
 /* On a cold sandbox entry the first read can touch the card. Never poll
    that file. A profile switch or return from gameplay invalidates the view. */
 if(!changed&&slot==1&&source==1)return;
 if((changed||slot==0)&&zr_row(zr_earned(),text))next=1;
 else if(zr_row(zr_stock(),text))next=2;
 else{next=0;text[0]=0;}
 if(last_owner!=owner||source!=next||!is(text,last)){
  if(source)Dvar_SetFromStringByName("ub_unc_zm_source","");
  dec(who,(U32)owner);Dvar_SetFromStringByName("ub_unc_zm_owner",who);
  Dvar_SetFromStringByName("ub_unc_zm_career",text);
  Dvar_SetFromStringByName("ub_unc_zm_source",next==1?"earned":next==2?"stock":"");
  source=next;put(last,text);
 }
 last_owner=owner;last_slot=slot;
}

static void add_zm(U8*stats,U32 stat,int delta){
 if(stat>=11||delta<-1000||delta>1000||!delta){++n_refused;return;}
 const char*p[3]={LIST,ZM_STATS[stat],VALUE};
 if(delta>0)add_path(stats,3,p,(U32)delta);
 else{U32 old=(U32)native_get_player_stat(3,p,stats),less=(U32)-delta;native_set_player_stat(0,3,p,stats,old>less?old-less:0);}
 ++n_zm;
}
/* F125: the Windows build's local triggers (LiveStats_CheckAchievements and the rank test of LiveStats_AddUNCRankXP),
   looked at after every command taken for the earned profile: level 10, ten Combat Training wins, ten party wins. */
static void check_achievements(int local,const U8*stats){
 const char*xp[3]={LIST,"RANKXP",VALUE},*ct[1]={"combatTrainingWins"};
 static const char*const modes[4]={"gun","oic","shrp","sas"};
 U32 wins=0;
 if(native_rank_for_xp(native_get_player_stat(3,xp,stats))>=9)unc_achievement("MP_MISC_1",local);
 if((U32)native_get_player_stat(1,ct,stats)>=10)unc_achievement("MP_MISC_4",local);
 for(int i=0;i<4;++i){const char*p[4]={BY_MODE,modes[i],"wins",VALUE};wins+=(U32)native_get_player_stat(4,p,stats);}
 if(wins>=10)unc_achievement("MP_MISC_5",local);
}
/* Native ItemStats.<item>.xp, shared with the attachment checks. DDL field writes can
   truncate without reporting failure, so verify the value before counting an award. */
static int gun_cap(int item){return item>0&&item<256&&native_item_valid(item)?unc_gun_cap(item):0;}
int unc_item_xp(const U8*stats,int item){
 State s;
 if(!stats||item<=0||item>=256||!native_item_valid(item)||!native_xp_path(&s,item))return 0;
 U32 xp=native_ddl_get_uint(&s,stats);
 return xp<=0x7fffffffu?(int)xp:0;
}
static void add_gun(U8*stats,int item,U32 amount){
 State s;
 int cap=gun_cap(item);
 if(!amount||amount>100000||cap<=0||!native_xp_path(&s,item)){++n_refused;return;}
 U32 old=native_ddl_get_uint(&s,stats);
 if(old>=(U32)cap)return;
 U32 now=amount>(U32)cap-old?(U32)cap:old+amount;
 if(!native_ddl_set_uint(&s,now,stats)||native_ddl_get_uint(&s,stats)!=now){
  native_ddl_set_uint(&s,old,stats);++n_refused;return;
 }
 ++n_gun;
}

/* Display-only match stats. Keep separate saturating totals for each name; a negative
   delta against one name must never consume another counter from the same block. */
enum{ZM_NAMES=24,ZM_NAME_LEN=40};
typedef struct{char name[ZM_NAME_LEN];int value,block;}ZmEntry;
enum{ZM_BLOCKS=12,ZM_GROUPS=6};
typedef struct{int count;ZmEntry entry[ZM_NAMES];int board[ZM_BLOCKS],credit[ZM_BLOCKS];}ZmRow;
static ZmRow zm_rows[SLOTS];
static int zm_started;
static void reset_rows(void){
 for(int i=0;i<SLOTS;++i){
  zm_rows[i].count=0;
  for(int j=0;j<ZM_BLOCKS;++j)zm_rows[i].board[j]=zm_rows[i].credit[j]=0;
 }
 zm_self=-1;
}
static int safe_stat(const char*name){
 if(!name||!*name)return 0;
 for(int i=0;name[i];++i){
  int ch=lower(name[i]);
  if(i>=ZM_NAME_LEN-1||!((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='_'))return 0;
 }
 return 1;
}
static int zm_block(const char*name){
 static const struct{const char*key;int block;}map[]={
  {"headshot",6},{"grenade",5},{"revive",4},{"down",3},{"gib",8},{"perk",9},{"door",10},
  {"distance",12},{"mile",12},{"travel",12},{"shot",2},{"bullet",2},{"hit",11},{"death",7},{"kill",1}};
 for(U32 i=0;i<sizeof map/sizeof map[0];++i){
  for(const char*p=name;*p;++p){
   const char*k=map[i].key,*s=p;
   while(*k&&lower(*s)==*k){++s;++k;}
   if(!*k)return map[i].block;
  }
 }
 return 0;
}
static int saturated(int old,int delta){
 if(delta<=-old)return 0;
 return delta>0x7fffffff-old?0x7fffffff:old+delta;
}
static void zm_delta(int slot,const char*name,int delta){
 if(same_name(name,"weighted_downs"))return;
 ZmEntry*entries=zm_rows[slot].entry;
 int n=zm_rows[slot].count;
 for(int i=0;i<n;++i)if(is(entries[i].name,name)){
  entries[i].value=saturated(entries[i].value,delta);return;
 }
 if(n>=ZM_NAMES)return;
 int block=zm_block(name);
 if(!block)return;
 put(entries[n].name,name);entries[n].block=block;entries[n].value=saturated(0,delta);
 ++zm_rows[slot].count;
}
int unc_zm_match_stat(int client,int block){
 if((U32)client>=SLOTS||block<1||block>12)return 0;
 int sum=0;
 for(int i=0;i<zm_rows[client].count;++i){
  ZmEntry*e=&zm_rows[client].entry[i];
  if(e->block==block)sum=saturated(sum,e->value);
 }
 if(zm_rows[client].credit[block-1]>sum)sum=zm_rows[client].credit[block-1];
 int scoreboard=zm_rows[client].board[block-1];
 return scoreboard>sum?scoreboard:sum;
}
int unc_zm_match_self(void){return zm_self;}
static void remember_self(int local){
 int client=native_cg_client_num(local);
 if((U32)client>=SLOTS)return;
 if(zm_self>=0&&client!=zm_self){
  /* A follower may be renumbered. Discard the previous occupant of the new
     slot before accepting the first delta for the local user there. */
  zm_rows[client]=zm_rows[zm_self];
  zm_rows[zm_self].count=0;
  for(int i=0;i<ZM_BLOCKS;++i)zm_rows[zm_self].board[i]=zm_rows[zm_self].credit[i]=0;
 }
 zm_self=client;
}


/* F122 hosts may supply only the numbered local event. It is another
   observation of a counter, never a second contribution to a named event.
   Weighted downs and rounds are distinct career fields. */
static void zr_credit(int local,U32 stat,int delta){
 static const U8 blocks[11]={0,0,0,1,0,3,7,6,4,0,0};
 if(stat>=11||!blocks[stat]||delta<-1000||delta>1000||!delta)return;
 remember_self(local);
 if((U32)zm_self>=8)return;
 int *p=zm_rows[zm_self].credit+blocks[stat]-1;
 *p=saturated(*p,delta);
}

/* Local bests. The PC menu stores per-player maxima grouped by map, mode and
   number of players. Our user-specific note API accepts 64 bytes. Each key
   therefore has two alternating 64-byte banks with readback and a checksum.
   All reads/writes run on the main thread outside a match. The current match's
   visible rows are independent of the eligible local user's persisted totals.

   ub_unc_zm_filter = 0 or 10 * mode + player count (1 survival, 2 classic,
   3 grief). ub_unc_zm_loaded matches the filter only after all six map rows
   have been refreshed. ub_unc_zm_best_1 through _6 are empty or 12 comma-
   separated decimal maxima, raw hits and raw distance in the final two slots. */
enum{BEST_BYTES=64,BEST_TAG=0x555a4231,BEST_FILTERS=25};
typedef struct{U32 value[ZM_BLOCKS];}Best;
static struct{int live,owner,group,mode,players,blocked;U32 sampled;}run;
static struct{int dirty;Best best;}pending[ZM_GROUPS][BEST_FILTERS];
static int waiting,best_owner=-1,selected_filter=-1,next_group;
static U32 retry_at;
static const char*string_dvar(const char*key){
 void*d=Dvar_FindVar(key);
 const char*s=d?Dvar_GetString(d):0;
 return s?s:"";
}
static int map_group(const char*name){
 static const char*const groups[]={"zm_transit","zm_nuked","zm_highrise","zm_prison","zm_buried","zm_tomb"};
 for(int i=0;i<ZM_GROUPS;++i)if(same_name(name,groups[i]))return i+1;
 if(same_name(name,"zm_busdepot")||same_name(name,"zm_town")||same_name(name,"zm_farm")||same_name(name,"zm_diner"))return 1;
 return 0;
}
static int record_mode(const char*name){
 static const char*const modes[]={"zstandard","zclassic","zgrief"};
 for(int i=0;i<3;++i){
  const char*p=name,*s=modes[i];
  while(*s&&lower(*p)==*s){++p;++s;}
  if(!*s)return i+1;
 }
 return 0;
}
static U32 checksum(const U8*data){
 U32 h=2166136261u;
 for(int i=0;i<60;++i)h=(h^data[i])*16777619u;
 return h;
}
static void encode(U8*b,U32 value){
 for(int i=3;i>=0;--i){b[i]=(U8)value;value>>=8;}
}
static U32 decode(const U8*b){
 return ((U32)b[0]<<24)|((U32)b[1]<<16)|((U32)b[2]<<8)|b[3];
}
static void bank_name(char*name,int group,int filter,int bank){
 char*p=dec(put(name,"zm-best-v1-"),(U32)group);
 *p++='-';p=dec(p,(U32)filter);put(p,bank?"-b":"-a");
}
static int read_best(int group,int filter,Best*out,const Best*update){
 U32 generation=0,key=((U32)group<<16)|(U32)filter;
 int newest=-1,damaged=0;
 U8 b[BEST_BYTES+1];char name[32];
 for(int i=0;i<ZM_BLOCKS;++i)out->value[i]=0;
 for(int bank=0;bank<2;++bank){
  bank_name(name,group,filter,bank);
  int n=unc_profile_note_read(name,(char*)b,sizeof b);
  if(n<0)return 0;
  if(!n)continue;
  if(n!=BEST_BYTES||decode(b)!=BEST_TAG||decode(b+4)!=key||decode(b+60)!=checksum(b)){damaged=1;continue;}
  U32 serial=decode(b+8);
  int valid=serial!=0;
  for(int i=0;i<ZM_BLOCKS;++i)if(decode(b+12+4*i)>0x7fffffffu)valid=0;
  if(!valid){damaged=1;continue;}
  if(newest>=0&&(int)(serial-generation)<=0)continue;
  generation=serial;newest=bank;
  for(int i=0;i<ZM_BLOCKS;++i)out->value[i]=decode(b+12+4*i);
 }
 if(!update)return 1;
 if(damaged&&newest<0)return 0;
 int changed=0;
 for(int i=0;i<ZM_BLOCKS;++i)if(update->value[i]>out->value[i]){
  out->value[i]=update->value[i];changed=1;
 }
 if(!changed)return 1;
 bank_name(name,group,filter,newest==0);
 encode(b,BEST_TAG);encode(b+4,key);encode(b+8,generation==~0u?1:generation+1);
 for(int i=0;i<ZM_BLOCKS;++i)encode(b+12+4*i,out->value[i]);
 encode(b+60,checksum(b));
 if(unc_profile_note_write(name,(const char*)b,BEST_BYTES))return 0;
 char verify[BEST_BYTES+1];
 if(unc_profile_note_read(name,verify,sizeof verify)!=BEST_BYTES)return 0;
 for(int i=0;i<BEST_BYTES;++i)if((U8)verify[i]!=b[i])return 0;
 return 1;
}
static void queue_best(int group,int index,const Best*best){
 if(!pending[group][index].dirty)++waiting;
 pending[group][index].dirty=1;
 for(int i=0;i<ZM_BLOCKS;++i)if(best->value[i]>pending[group][index].best.value[i])
  pending[group][index].best.value[i]=best->value[i];
}
static void finish_zm(void){
 if(!run.live)return;
 run.live=0;
 if(run.blocked||!run.group||!run.mode||!run.players||zm_self<0||run.owner<0||run.owner!=best_owner)return;
 Best best;U32 any=0;
 for(int i=0;i<ZM_BLOCKS;++i){best.value[i]=(U32)unc_zm_match_stat(zm_self,i+1);any|=best.value[i];}
 if(!any)return;
 queue_best(run.group-1,0,&best);
 queue_best(run.group-1,(run.mode-1)*8+run.players,&best);
}
static int best_filter(void){
 U32 v;
 extern const char*mm_dvar_text(const void*);
 void*d=Dvar_FindVar("ub_unc_zm_filter");
 if(!d||!word(mm_dvar_text(d),&v)||v<11||v>38||v%10<1||v%10>8)return 0;
 return (int)v;
}
static void best_row(int group,const Best*best){
 char key[24],line[144],*p=line;U32 any=0;
 dec(put(key,"ub_unc_zm_best_"),(U32)group);
 for(int i=0;i<ZM_BLOCKS;++i){if(i)*p++=',';p=dec(p,best->value[i]);any|=best->value[i];}
 Dvar_SetFromStringByName(key,any?line:"");
}
static void change_owner(int owner){
 if(owner<0||owner==best_owner)return;
 if(best_owner>=0){
  Best zero={{0}};
  for(int group=0;group<ZM_GROUPS;++group){
   best_row(group+1,&zero);
   for(int index=0;index<BEST_FILTERS;++index){
    pending[group][index].dirty=0;pending[group][index].best=zero;
   }
  }
  waiting=0;Dvar_SetFromStringByName("ub_unc_zm_loaded","");
 }
 best_owner=owner;selected_filter=-1;retry_at=0;
}
static void best_frontend(void){
 if(is_server_running()||(active&&stage!=3)||migrating)return;
 int owner=unc_profile_owner();
 if(owner>=0)change_owner(owner);
 if(best_owner<0)return;
 U32 now=Sys_Milliseconds();
 if(waiting&&(!retry_at||(int)(now-retry_at)>=0)){
  /* One key per frame. Keep its old bank if writing/reading the new bank fails. */
  for(int group=0;group<ZM_GROUPS;++group)for(int index=0;index<BEST_FILTERS;++index){
   if(!pending[group][index].dirty)continue;
   int filter=index?10*(1+(index-1)/8)+1+(index-1)%8:0;
   Best saved;
   if(!read_best(group+1,filter,&saved,&pending[group][index].best)){retry_at=now+15000;return;}
   pending[group][index].dirty=0;--waiting;
   if(filter==selected_filter)best_row(group+1,&saved);
   return;
  }
 }
 if(!(session_modes&ZOMBIES)||(session_modes&ONLINE)||owner<0)return;
 int filter=best_filter();
 if(filter!=selected_filter){
  selected_filter=filter;next_group=1;
  Dvar_SetFromStringByName("ub_unc_zm_loaded","");
 }
 static U32 read_retry;static int read_filter=-1,read_owner=-1;
 if(read_filter!=filter||read_owner!=owner){read_filter=filter;read_owner=owner;read_retry=0;}
 if(next_group<=ZM_GROUPS){
  if(read_retry&&(int)(now-read_retry)<0)return;
  Best row;
  if(!read_best(next_group,filter,&row,0)){read_retry=now+15000;return;}
  read_retry=0;
  best_row(next_group++,&row);
  if(next_group>ZM_GROUPS){
   char key[12];dec(key,(U32)filter);Dvar_SetFromStringByName("ub_unc_zm_loaded",key);
  }
 }
}
static void sample_zm(int local){
 if((U32)local>=2||zm_self<0||zm_self>=8)return;
 U32 now=Sys_Milliseconds();
 if(run.live&&now-run.sampled<250)return;
 if(!run.live){
  run.live=1;run.owner=unc_profile_owner();change_owner(run.owner);
  run.group=run.mode=run.players=run.blocked=0;
 }
 run.sampled=now;
 if(!earning(local,1)||run.owner!=unc_profile_owner())run.blocked=1;
 if(!run.group||!run.mode){
  const char*map=string_dvar(guest()?"ui_mapname":"mapname");run.group=map_group(map);
  run.mode=record_mode(string_dvar(guest()?"ui_gametype":"g_gametype"));
 }
 const volatile U8*board=native_match_scoreboard+(U32)local*SB_LOCAL;
 U32 count=*(const volatile U32*)(board+SB_COUNT);
 if(!count||count>8)return;
 int found=0;
 for(U32 row=0;row<count;++row)if(*(const volatile int*)(board+row*SB_ROW+SB_ROW_CLIENT)==zm_self)found=1;
 if(!found)return;
 /* A verified roster can precede the optional native score row. */
 run.players=(int)count;
 const U8*score=native_score_row(local,zm_self);
 if(!score)return;
 /* CG_GetColumnValue uses offset 0x20 + 4 * column for these five types.
    A reliable stat and a scoreboard column are two views of the same total. */
 for(int i=0;i<5;++i){
  U32 t=*(const volatile U32*)(board+0xab0+4*i);
  int block=t==3?1:t==4?7:t==18?6:t==19?3:t==20?4:0;
  int value=*(const int*)(score+0x20+4*i);
  if(block&&value>0)zm_rows[zm_self].board[block-1]=value;
 }
}
static void connected(int local){
 if(local!=primary_client())return;
 int on=primed(local);
 if(!on){was_connected=0;fallback.valid=0;return;}
 if(!was_connected){
  ++connection;aar_client=-1;cursor.valid=0;was_connected=1;
 }
}
void unc_award_join(int blocked){
 unc_badge_reset();
 finish_zm();
 remote_armed=blocked>=0;join_denied=blocked!=0;
 match_denied=migrating=authority_seen=guest_playing=0;
 denied_match.lo=denied_match.hi=0;
 was_connected=fallback.valid=0;
 if(remote_armed)reset_rows(); /* leave the last scoreboard available after disconnect */
}
void unc_award_migrating(void){
 unc_badge_reset();
 if(!remote_armed)return;
 if(modded())match_denied=1;
 if(match_denied)run.blocked=1;
 migrating=1;fallback.valid=0;
}
static void command(int local,int count,const char*const*w){
 const char*name=w[1]+3;U32 v[9];
 if(!armed(local)){++n_refused;return;}
 if(is(name,"mod")){
  /* A malformed stop must never reopen earning. A fresh lobby or match explicitly
     re-arms the policy. Migration, a new authority and score resets do not. */
  if(guest())match_denied=1;
  if(run.live)run.blocked=1;
  if(count!=4||!word(w[2],v)||!word(w[3],v+1)||!(v[0]|v[1]))++n_refused;
  else if(guest()){denied_match.lo=v[0];denied_match.hi=v[1];}
  return;
 }
 if(is(name,"zmstats")||is(name,"zmstat")){
  if(!(session_modes&ZOMBIES)||!reliable(local)){++n_refused;return;}
  if(is(name,"zmstats")){
   if(count!=2&&(count!=3||!is(w[2],"0"))){++n_refused;return;}
   reset_rows();
  }else{
   int slot,delta;
   if(count!=5||!number(w[2],&slot)||(U32)slot>=SLOTS||!safe_stat(w[3])||!number(w[4],&delta)){++n_refused;return;}
   remember_self(local);
   zm_delta(slot,w[3],delta);
   return;
  }
  remember_self(local);return;
 }
 U8*stats=earning(local,is(name,"zm"));
 if(!stats){++n_refused;return;}
 if(is(name,"xp")){
  if(count<8)return;
  for(int i=0;i<6;++i)if(!word(w[i+2],v+i)){++n_refused;return;}
  if(!v[5]||v[5]>0x7fffffffu){++n_refused;return;}
  Stamp a={{v[0],v[1]},{v[2],v[3]},v[4]};
  if(!none(a.match)&&!none(a.authority)&&a.sequence)authority_seen=1;
  add_xp(stats,&a,v[5]);
 }else if(is(name,"gunxp")){
  if(count!=4||!word(w[2],v)||!word(w[3],v+1)||v[0]>=256||!reliable(local)){++n_refused;return;}
  add_gun(stats,(int)v[0],v[1]);return;
 }else if(is(name,"career")){
  if(count!=11){++n_refused;return;}
  for(int i=0;i<9;++i)if(!word(w[i+2],v+i)){++n_refused;return;}
  Id m={v[0],v[1]};add_career(stats,m,v+2);
 }else if(is(name,"aar")){
  if(count!=4||!word(w[2],v)||!word(w[3],v+1)){++n_refused;return;}
  Id m={v[0],v[1]};U32 before=n_report;complete_report(stats,m);
  if(n_report!=before)aar_client=native_cg_client_num(local);
 }else if(is(name,"win")){
  int start,award;
  if(count<4||!number(w[2],&start)||!number(w[3],&award)||start<0){++n_refused;return;}
  add_win(stats,start,award);
 }else if(is(name,"zm")){
  int stat,delta;
  if(count!=4||!number(w[2],&stat)||!number(w[3],&delta)||stat<0||!reliable(local)){++n_refused;return;}
  add_zm(stats,(U32)stat,delta);
  zr_credit(local,(U32)stat,delta);
 }else ++n_other;
 if(!(session_modes&ZOMBIES))check_achievements(local,stats);
}
void unc_cg_deploy(int local){
 const U8*args=native_sys_value(4);
 U32 nesting=*(const U32*)args;
 int count=*(const int*)(args+ARGS_COUNT+4*nesting);
 const char*const*w=*(const char*const*const*)(args+ARGS_VALUES+4*nesting);
 /* a connection is one stay at primed or beyond; a win is counted once in each */
 connected(local);
 /* F125: the stock achievement command; recorded for the primary local player, then the game's own (empty) handling */
 if(count>=2&&w&&w[0]&&w[0][0]=='#'&&!w[0][1]&&w[1]&&earning(local,!!(session_modes&ZOMBIES)))unc_achievement(w[1],local);
 /* F131: a chat line of the match's server ("+" say, "j" say_team): shown by unc_chat.c; the game's handler has no case for it */
 if(!migrating&&unc_badge_command(local,count,w))return;
 if(unc_chat_command(local,count,w))return;
 /* F127: T uncmig... is the host-migration follower's (unc_migrate_game.c); every other T unc... is an award */
 if(count>=2&&w&&w[0]&&w[0][0]=='T'&&!w[0][1]&&w[1]&&w[1][0]=='u'&&w[1][1]=='n'&&w[1][2]=='c'){if(!unc_migrate_command(local,count,w))command(local,count,w);return;}
 saved_cg_deploy(local);
}

/* ---- the host's side ---- */
static Id match_id,authority;static U32 sequence[SLOTS];static int ended=1;
static Id fresh_id(void){
 Id id={0,0};static U32 generation;
 native_random8((U8*)&id,sizeof(id));
 if(none(id)){id.lo=Sys_Milliseconds()*2654435761u+1;id.hi=++generation;}
 return id;
}
static Id the_match(void){
 if(none(match_id)){authority=fresh_id();match_id=authority;}
 return match_id;
}
static int slot_count(void){
 static void*limit;
 if(!limit)limit=Dvar_FindVar("sv_maxclients");
 int n=limit?Dvar_GetInt(limit):0;
 if(n<1||n>SLOTS)return 0;
 return (session_modes&ZOMBIES)&&n>8?8:n;
}
static int active_slot(int slot){
 if(!host_clients||(U32)slot>=(U32)slot_count())return 0;
 const U8*c=host_clients+(U32)slot*SV_CLIENT;
 return *(const int*)c==SV_ACTIVE&&!*(const U32*)(c+0x40288); /* SV_IsTestClient */
}
void unc_award_new_game(void){
 unc_badge_sv_new_game();
 if(!ended&&is_server_running())return;                    /* a round restart: the same match */
 __atomic_store_n(&host_denied,0,__ATOMIC_RELEASE);
 notice_sent=0;zm_started=0;
 match_id.lo=match_id.hi=authority.lo=authority.hi=0;
 for(int i=0;i<SLOTS;++i)sequence[i]=0;
 ended=0;
}
/* The game server owns both the slot array and the reliable queue. Never send its
   policy on a UI callback. Clear a departed player's bit so a replacement is told. */
void unc_award_host_frame(void){
 if(hosting()&&is_server_running())unc_badge_sv_tick(slot_count());
 if(!hosting()||!is_server_running()||ended||!unc_award_host_blocked())return;
 int count=slot_count();
 U32 humans=0;
 for(int i=0;i<count;++i)if(active_slot(i)){
  U32 bit=1u<<i;humans|=bit;
  if(!(notice_sent&bit)){
   Id m=the_match();
   native_sv_send_command(i,RELIABLE,native_va("T uncmod %u %u",m.lo,m.hi));++n_sent;
  }
 }
 notice_sent=humans;
}
/* Score changes are local fallback awards only for a host without the current
   progression version. A missing row, slot change or score rewind is a baseline.
   An authoritative stamp disables this path until the next match. */
static void score_fallback(int local){
 U8*stats=earning(local,0);
 if(!stats||authority_seen||!native_rank_table[RANK_TABLE_VALID]||!unc_legacy_host()){
  fallback.valid=0;return;
 }
 int client=native_cg_client_num(local);
 const U8*row=(U32)client<SLOTS?native_score_row(local,client):0;
 if(!row){fallback.valid=0;return;}
 int score=*(const int*)(row+12);
 if(score<0){fallback.valid=0;return;}
 if(!fallback.valid||client!=fallback.client||score<fallback.score){
  fallback.award.match=fresh_id();fallback.award.authority=fallback.award.match;
  fallback.award.sequence=0;
  fallback.valid=1;fallback.client=client;fallback.score=score;
  return;
 }
 if(score==fallback.score||fallback.award.sequence==~0u)return;
 U32 delta=(U32)(score-fallback.score),before=n_xp;
 fallback.score=score;++fallback.award.sequence;
 add_xp(stats,&fallback.award,delta);
 if(before!=n_xp){++n_local;check_achievements(local,stats);}
}
void unc_award_frame(void){
 static int reconciled;
 int local=primary_client();
 zr_frontend(local);
 connected(local);
 if((session_modes&(ONLINE|ZOMBIES))||unc_profile_slot()!=0||!native_rank_table[RANK_TABLE_VALID])reconciled=0;
 else if(!reconciled&&(!(active||hosting())||!unc_award_blocked())){
  U8*stats=unc_profile_stats(0);
  if(stats)reconciled=reconcile_rank(stats,native_max_xp());
 }
 if(!primed(local)&&migrating)migrating=0;
 if(remote_armed&&active&&stage==3&&guest_playing&&!migrating){
  /* Back in the same party. Keep its PIN/listing restriction for the next match. */
  guest_playing=match_denied=authority_seen=fallback.valid=0;
  denied_match.lo=denied_match.hi=0;
 }
 if(!armed(local)){
  fallback.valid=0;
  if(!migrating&&(!active||stage==3)&&!is_server_running())finish_zm();
  if(!primed(local)&&((session_modes&ZOMBIES)||waiting))best_frontend();
  return;
 }
 if(guest())guest_playing=1;
 if(session_modes&ZOMBIES){
  if(*(volatile U32*)(client_ui+(U32)local*UI_STRIDE+UI_STATE)>PRIMED){
   remember_self(local);sample_zm(local);
  }
  fallback.valid=0;return;
 }
 if(guest())score_fallback(local);
}
int unc_should_award(void){return unc_link_session()?progression():native_should_set_stats();}
void unc_add_rank_xp(void*entity,int client,const int*value){
 if(!unc_link_session()){saved_add_rank_xp(entity,client,value);return;}
 if(!progression())return;
 void*d=native_disable_setdstat;
 if(d&&Dvar_GetBool(d))return;
 int amount=value[0];
 if(amount<=0||!active_slot(client))return;
 Id m=the_match();
 if(none(authority))authority=fresh_id();
 if(sequence[client]==~0u)return;
 native_sv_send_command(client,RELIABLE,native_va("T uncxp %u %u %u %u %u %d",m.lo,m.hi,authority.lo,authority.hi,++sequence[client],amount));
 ++n_sent;
}
/* for unc_award_site (unc_award.S): the award, and whether GScr_AddRankXP ends here */
int unc_award_from_script(void*entity,int client,const int*value){
 unc_add_rank_xp(entity,client,value);
 return unc_link_session();
}
/* GScr_AddRankXP has already computed rank XP. Its separate gun event starts from
   the original statValue_t at sp+24, before rank scaling. The native scaler accepts
   an aligned copy and returns the integer in r3, the upper word of the EABI pair. */
int unc_award_event(void*entity,int client,const int*rank,const U32*info,int argc,int item,int base){
 if(!unc_award_from_script(entity,client,rank))return 0;
 if(!info||!(info[2]&0x10000000u)||argc<=1||base<=0||!progression()||!active_slot(client))return 1;
 void*d=native_disable_setdstat;
 if((d&&Dvar_GetBool(d))||gun_cap(item)<=0)return 1;
 int input[2] __attribute__((aligned(8)))={base,0};
 int delta=(int)(native_gun_scaled(client,input)>>32);
 if(delta>0&&delta<=100000){
  native_sv_send_command(client,RELIABLE,native_va("T uncgunxp %d %d",item,delta));++n_sent;
 }
 return 1;
}
/* F122: a console hosting a UNC Zombies matchmaking game. unc_zm_gate_a and unc_zm_gate_b (unc_award.S) stand at the "may
   online stats be set?" test of GScr_AddPlayerStat and GScr_AddPlayerStatWithGameType and hand over the player's entity
   (and, for the second, whether the global stat is being set). For such a game, a call of the shape (stat name, whole
   number) naming one of the eleven stats is sent to that player as T unczm and the game's routine goes no further, as
   on Windows; anything else gets the game's own answer. */
int unc_zm_stat_gate(const U8*entity,int global){
 if(global&&entity&&hosting()&&(session_modes&ZOMBIES)){
  if(Scr_GetNumParam(0)==2&&native_scr_type(0,0)==SCRIPT_STRING&&native_scr_type(0,1)==SCRIPT_INTEGER){
   const char*name=Scr_GetString(0,0);
   int delta=native_scr_int(0,1),client=*(const int*)entity;
   if(!active_slot(client))return 0;
   int display=safe_stat(name)&&zm_block(name);
   if(delta&&display){
    if(!zm_started){native_sv_send_command(-1,RELIABLE,"T unczmstats 0");zm_started=1;}
    native_sv_send_command(-1,RELIABLE,native_va("T unczmstat %d %s %d",client,name,delta));
   }
   for(U32 stat=0;name&&stat<11;++stat)if(same_name(name,ZM_STATS[stat])){
    if(delta>=-1000&&delta<=1000&&delta&&!unc_award_host_blocked()){native_sv_send_command(client,RELIABLE,native_va("T unczm %u %d",stat,delta));++n_sent;}
    return 0;
   }
   if(display)return 0;
  }
 }
 return unc_link_session()&&unc_award_blocked()?0:native_should_set_stats();
}
/* ---- F125: the win message's sender, and achievements on a host ----
   As the Windows build's SV_ForwardUNCMPWin and its two script intercepts. A UNC Multiplayer matchmaking match on this
   console: where the scripts record a party game's win (addplayerstatwithgametype("wins", 1)) or a Combat Training win
   (setdstat("combatTrainingWins", n > 0)), the player is sent T uncwin <per-match number> <game type's number, or 32>,
   once for a slot in a match, and the game's routine goes no further. Party games by their script names (gun, oic,
   shrp, sas: the rows the game type table marks as party). Combat Training: not a party game, bot_enemies above 0 and
   sv_botsoak off, the Windows build's whole test. The first number only tells one match from another for the
   receiver; Windows sends its level's start time, this sends the low 31 bits of the match id. */
static int party(const char*t){return t&&(is(t,"gun")||is(t,"oic")||is(t,"shrp")||is(t,"sas"));}
static struct{Id match;int sent;}win_sent[SLOTS];
static int forward_win(const U8*entity,int combat){
 static void*game_type,*enemies,*soak;
 if(!entity||!progression())return 0;
 if(!game_type)game_type=Dvar_FindVar("g_gametype");
 const char*type=game_type?Dvar_GetString(game_type):0;
 int mode=type?native_gametype_index(type):-1,client=*(const int*)entity;
 if(mode<0||mode>=32)return 0;
 if(combat){
  if(!enemies)enemies=Dvar_FindVar("bot_enemies");
  if(!soak)soak=Dvar_FindVar("sv_botsoak");
  if(party(type)||!enemies||Dvar_GetInt(enemies)<=0||(soak&&Dvar_GetBool(soak)))return 0;
 }else if(!party(type))return 0;
 if(!active_slot(client))return 0;
 Id m=the_match();
 if(win_sent[client].sent&&win_sent[client].match.lo==m.lo&&win_sent[client].match.hi==m.hi)return 1;
 native_sv_send_command(client,RELIABLE,native_va("T uncwin %u %u",m.lo&0x7fffffffu,combat?(U32)COMBAT_TRAINING:(U32)mode));
 win_sent[client].match=m;win_sent[client].sent=1;++n_sent;++n_win_sent;
 return 1;
}
static int two_params(void){return Scr_GetNumParam(0)==2&&native_scr_type(0,0)==SCRIPT_STRING&&native_scr_type(0,1)==SCRIPT_INTEGER;}
/* GScr_AddPlayerStatWithGameType's "may stats be set?" (0x0230dd00, through unc_zm_gate_b): the entity, and whether the global stat is set too */
int unc_stat_gate_b(const U8*entity,int global){
 if(global&&progression()&&two_params()&&same_name(Scr_GetString(0,0),"wins")&&native_scr_int(0,1)==1&&forward_win(entity,0))return 0;
 return unc_zm_stat_gate(entity,global);
}
/* GScr_SetDStat's "may stats be set?" (0x02308e0c, through unc_dstat_shim): the entity */
int unc_dstat_gate(const U8*entity){
 if(progression()&&two_params()&&same_name(Scr_GetString(0,0),"combatTrainingWins")&&native_scr_int(0,1)>0&&forward_win(entity,1))return 0;
 return unc_link_session()&&unc_award_blocked()?0:native_should_set_stats();
}
/* GScr_GiveAchievement(entity reference): the script call giveachievement(<id>). The console's routine is empty (one
   "blr"); every other platform's sends the player the reliable command "# <id>", which this does, outside an online
   session. The reference is two 16-bit words, entity number then class, as the game's other script calls read it. */
void unc_give_achievement(const unsigned short*reference){
 if(reference&&!reference[1]&&hosting()&&!unc_award_host_blocked()&&Scr_GetNumParam(0)>=1&&native_scr_type(0,0)==SCRIPT_STRING){
  const U8*entity=native_g_entities+(U32)reference[0]*G_ENTITY;
  const char*id=Scr_GetString(0,0);int client=*(const int*)entity,ok=id&&*id&&*(const U32*)(entity+G_ENTITY_CLIENT)&&active_slot(client);
  for(U32 n=0;ok&&id[n];++n)if(n>=40||id[n]<=32||id[n]=='"'||id[n]==';'||id[n]>126)ok=0;
  if(ok){native_sv_send_command(client,RELIABLE,native_va("%c %s",'#',id));++n_ach_sent;}
 }
}
/* F142: what a script is given for the method "giveachievement" (script_dvars.c, unc_gscr_builtin_method, hands it out
   where the game's own lookup finds the name). F125 to F141 branched here from the entry of the game's routine instead;
   that changed the one routine a console's achievement plugin knows the game by (it wants one "blr" there, and puts its
   own handler in the table's entry), so the plugin took the build for unknown. Now the routine and the table are the
   game's own, untouched: UNC's part first, then whatever handler the table's entry holds at this moment, the game's empty
   routine or the one a plugin put in its place. */
typedef void(*UncGive)(const unsigned short*);
extern UncGive volatile native_give_achievement_slot[];        /* 0x10134ff0: the handler word of the method table's "giveachievement" entry */
void unc_give_achievement_method(const unsigned short*reference){
 unc_give_achievement(reference);
 UncGive theirs=native_give_achievement_slot[0];
 if(theirs&&theirs!=unc_give_achievement_method)theirs(reference);
}
void unc_sv_match_end(void){
 static void*game_ended,*no_tracking,*game_type;
 if(!game_ended)game_ended=Dvar_FindVar("g_gameEnded");
 if(progression()&&game_ended&&Dvar_GetInt(game_ended)==1){
  Id m=the_match();
  if(!no_tracking)no_tracking=Dvar_FindVar("scr_disableStatTracking");
  if(!game_type)game_type=Dvar_FindVar("g_gametype");
  const char*type=game_type?Dvar_GetString(game_type):0;
  int mode=type?native_gametype_index(type):-1;
  const U8*clients=native_level_clients;
  if(clients&&mode>=0&&mode<32&&!(no_tracking&&Dvar_GetBool(no_tracking))){
   for(int slot=0;slot<SLOTS;++slot){
    if(!active_slot(slot))continue;
    const U8*c=clients+(U32)slot*G_CLIENT;
    int team=*(const int*)(c+G_TEAM),raw=*(const int*)(c+G_SCORE);
    if(team==TEAM_SPECTATOR)continue;
    U32 score=raw>0?(U32)raw:0,kills=*(const U32*)(c+G_KILLS),deaths=*(const U32*)(c+G_DEATHS),assists=*(const U32*)(c+G_ASSISTS),headshots=*(const U32*)(c+G_HEADSHOTS),outcome=0;
    /* an outcome only where the two-team rule is plain: Team Deathmatch with a score on the board */
    if(is(type,"tdm")&&(team==TEAM_ALLIES||team==TEAM_AXIS)&&(native_team_scores[TEAM_ALLIES]||native_team_scores[TEAM_AXIS])){
     int mine=native_team_scores[team],theirs=native_team_scores[team==TEAM_ALLIES?TEAM_AXIS:TEAM_ALLIES];
     outcome=mine==theirs?3:mine>theirs?1:2;
    }
    if(kills>65535||deaths>65535||assists>65535||headshots>65535||!(outcome|kills|deaths|score|assists|headshots))continue;
    native_sv_send_command(slot,RELIABLE,native_va("T unccareer %u %u %u %u %u %u %u %u %u",m.lo,m.hi,(U32)mode,score,kills,deaths,assists,headshots,outcome));
    ++n_sent;
   }
  }
  native_sv_send_command(-1,RELIABLE,native_va("T uncaar %u %u",m.lo,m.hi));
  ++n_sent;
 }
 ended=1;
 native_sv_match_end();
}
