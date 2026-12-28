/* Host test of unc_award.c (F120). The game's routines are stand-ins: the stats are a table of named numbers (one for
   the normal set, one for the stable set), the rank table is 1000 XP a rank up to rank 9 with one unlock token a rank,
   a sent command is kept as text, and a received command is handed to the hook as the game's command words. The linked
   PowerPC is run by verify_award.py, not here. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "unc_award.c"

/* ---- the stats: path text -> value, in two sets ---- */
typedef struct{char path[96];U32 value;char text[16];}Cell;
static Cell cells[2][64];
static U8 normal_set[8],stable_set[8];
static int mounted=1,stable_copies,fail_path_count;
static const char*fail_path;
static Cell*cell(const U8*set,const char*path,int make){
 Cell*t=cells[set==stable_set];assert(set==normal_set||set==stable_set);
 for(int i=0;i<64;++i)if(!strcmp(t[i].path,path))return t+i;
 if(!make)return 0;
 for(int i=0;i<64;++i)if(!t[i].path[0]){strcpy(t[i].path,path);return t+i;}
 assert(0);return 0;
}
static const char*join(int n,const char**p){static char b[96];b[0]=0;for(int i=0;i<n;++i){if(i)strcat(b,".");strcat(b,p[i]);}return b;}
static U32 limit_of(const char*path){return strstr(path,"headshots")?100:0xffffffffu;}      /* one narrow field, to see a sum that does not fit */
int native_set_player_stat(int controller,int n,const char**p,U8*set,U32 v){
 assert(controller==0&&n>=1&&n<=8);const char*path=join(n,p);
 if(fail_path&&!strcmp(fail_path,path)){++fail_path_count;return 0;}
 cell(set,path,1)->value=v>limit_of(path)?v&0x3f:v;return 1;       /* a 6-bit field keeps the low bits, as a narrow field does */
}
int native_get_player_stat(int n,const char**p,const U8*set){Cell*c=cell(set,join(n,p),0);return c?(int)c->value:0;}
U8 native_stats_root[4],native_rank_table[0xc08];
/* a state is the number of a remembered path (the game's is 24 bytes; ours has room for 32) */
static char state_paths[16][96];static int next_state;
static void remember(void*state,const char*path){int i=next_state++%16;strcpy(state_paths[i],path);memcpy(state,&i,sizeof i);}
static const char*recall(const void*state){int i;memcpy(&i,state,sizeof i);assert(i>=0&&i<16);return state_paths[i];}
int native_ddl_move_to_path(const void*root,void*state,int n,const char**p){assert(root==native_stats_root);remember(state,join(n,p));return 1;}
int native_ddl_set_string(void*state,const char*text,U8*set){strcpy(cell(set,recall(state),1)->text,text);return 1;}
int native_unlock_path(void*state,int slot){char b[32];sprintf(b,"unlocks.%d",slot);remember(state,b);return slot<20;}
static int ddl_ready=1;
int native_item_valid(int item){return item>0&&item<240;}
int unc_gun_cap(int item){return item==7?1500:item==8?2000:0;}
int native_xp_path(void*state,int item){
 if(!ddl_ready)return 0;
 char b[32];snprintf(b,sizeof b,"ItemStats.%d.xp",item);remember(state,b);return 1;
}
static int scaled_calls;
unsigned long long native_gun_scaled(int client,const int*v){
 assert(client==0&&v[1]==0);++scaled_calls;return ((unsigned long long)v[0]*2)<<32;
}
U32 native_ddl_get_uint(void*state,const U8*set){Cell*c=cell(set,recall(state),0);return c?c->value:0;}
int native_ddl_set_uint(void*state,U32 v,U8*set){cell(set,recall(state),1)->value=v;return 1;}
static U32 at(const char*path){Cell*c=cell(normal_set,path,0);return c?c->value:0;}
static U32 stable(const char*path){Cell*c=cell(stable_set,path,0);return c?c->value:0;}
U8*unc_profile_stats(int which){return !mounted?0:which==0?normal_set:which==2?stable_set:0;}
int unc_profile_owner(void){return 0;}
static int slot_now,rank_changes;
int unc_profile_slot(void){return mounted?slot_now:-1;}
void unc_rank_changed(void){++rank_changes;}
void unc_profile_make_stable(void){memcpy(cells[1],cells[0],sizeof cells[0]);++stable_copies;}
/* the rank table */
int native_rank_for_xp(int xp){return xp>=9000?9:xp/1000;}
int native_max_xp(void){return 9500;}
int native_min_xp_for_rank(int r){return r*1000;}
int native_max_xp_for_rank(int r){return r>=9?9500:r*1000+1000;}
static U8 tokens[20];
const U8*native_unlocks_for_rank(int r){static U8 none_here[20];if(r==5)return 0;memset(tokens,0,20);tokens[0]=1;if(r==3)tokens[7]=2;(void)none_here;return tokens;}
const char*native_gametype_name(int i){static const char*const n[4]={"tdm","dm","dom",""};return i>=0&&i<4?n[i]:0;}
/* F130: the game types table: 0 and 2 valid party games, 1 valid and not a party game, 3 a party game without a name, 4 not valid */
const U32 native_gametype_rows[32*3]={0,0,0x60000000u, 0,0,0x40000000u, 0,0,0xe0000000u, 0,0,0x60000000u, 0,0,0x20000000u};
static char achievements[4096];static int saved_gives;U8 native_g_entities[4*0x340];
/* F146: the console account's id, the client number of the local player in the match, and the saved match scoreboard */
static unsigned long long live_xuid=0x0001000080000007ull;static int client_now=5;
unsigned long long native_live_xuid(int controller){assert(controller==0);return live_xuid;}
int native_cg_client_num(int local){assert(local==0);return client_now;}
volatile U8 native_match_scoreboard[2*0xd38];
static int rows_by_score[18];
int native_sb_row_by_score(int local,int place,int team){assert(local==0&&team==10&&place>=0&&place<18);return rows_by_score[place];}
int unc_link_session(void){return !(session_modes&4)&&((session_modes&2)||(session_modes&15)==8);}   /* a direct join's session: Private alone */
static int migrate_commands;int unc_migrate_command(int local,int count,const char*const*w){(void)local;if(count>=2&&!strncmp(w[1],"uncmig",6)){++migrate_commands;return 1;}return 0;}   /* F127 */
static int chat_lines;int unc_chat_command(int local,int count,const char*const*w){(void)local;if(count>=2&&w&&w[0]&&(w[0][0]=='+'||w[0][0]=='j')&&!w[0][1]){++chat_lines;return 1;}return 0;}   /* F131 */
int unc_achievement(const char*id,int to){char b[64];snprintf(b,sizeof b,"%s@%d;",id,to);strcat(achievements,b);return 1;}
void saved_give_achievement(const unsigned short*r){(void)r;++saved_gives;}
int native_gametype_index(const char*s){return !strcmp(s,"tdm")?0:!strcmp(s,"dm")?1:!strcmp(s,"dom")?2:!strcmp(s,"gun")?3:-1;}
/* the rest of the game */
static int primary,server_running,native_should=0,disable_setdstat,game_ended=1,no_tracking,random_ok=1;
static char playlist[32]="tdm_playlist",game_type[16]="tdm",sent[4096];
static int game_deploys,game_awards,match_ends,sends;
/* F142: the table entry's handler word, and two things it can hold: the game's empty routine, a plugin's handler */
static int plugin_gives,plugin_saw_sends;static const unsigned short*plugin_reference;
static void stock_give(const unsigned short*r){(void)r;}
static void plugin_give(const unsigned short*r){++plugin_gives;plugin_reference=r;plugin_saw_sends=sends;}
UncGive volatile native_give_achievement_slot[1]={stock_give};
volatile U32 session_modes=2;volatile U8 client_ui[4*0x464];
volatile U32 active,stage=2;
static int hosting_now=1,modified,unlock,legacy,score_valid=1,score_row[16],max_clients=18;
static U32 clock_ms=123456;
static char map_now[40],filter_now[8],loaded_now[8],best_lines[6][144];
static struct{char name[36],data[64];}notes[16];
static int note_count,note_reads,note_writes,fail_note;
int unc_profile_note_read(const char*name,char*out,U32 cap){
 assert(!primed(0)&&!server_running&&cap>=65);
 ++note_reads;
 for(int i=0;i<note_count;++i)if(!strcmp(name,notes[i].name)){
  memcpy(out,notes[i].data,64);out[64]=0;return 64;
 }
 return 0;
}
int unc_profile_note_write(const char*name,const char*text,U32 n){
 assert(!primed(0)&&!server_running&&n==64&&strlen(name)<36);
 if(fail_note)return -1;
 ++note_writes;
 int index=0;
 while(index<note_count&&strcmp(name,notes[index].name))++index;
 if(index==note_count){assert(note_count<16);strcpy(notes[note_count++].name,name);}
 memcpy(notes[index].data,text,n);return 0;
}
static char zr_text[144],zr_who[8],zr_kind[10];
static int zr_reads,zr_updates,zr_retail;
const U8*zr_stock(void){return zr_retail?stable_set:0;}
const U8*zr_earned(void){++zr_reads;return normal_set;}
const char*mm_dvar_text(const void*d){return Dvar_GetString(d);}
void Dvar_SetFromStringByName(const char*key,const char*value){
 if(!strcmp(key,"ub_unc_zm_career")){assert(strlen(value)<sizeof zr_text);strcpy(zr_text,value);++zr_updates;return;}
 if(!strcmp(key,"ub_unc_zm_owner")){assert(strlen(value)<sizeof zr_who);strcpy(zr_who,value);return;}
 if(!strcmp(key,"ub_unc_zm_source")){assert(strlen(value)<sizeof zr_kind);strcpy(zr_kind,value);return;}
 if(!strcmp(key,"ub_unc_zm_loaded")){assert(strlen(value)<8);strcpy(loaded_now,value);return;}
 int group;
 assert(sscanf(key,"ub_unc_zm_best_%d",&group)==1&&group>=1&&group<=6&&strlen(value)<144);
 strcpy(best_lines[group-1],value);
}
static char pin[16];
int join_local;
int host_enabled(void){return hosting_now;}
int unc_match_modified(void){return modified;}
int unc_effective_unlock(void){return unlock;}
int unc_legacy_host(void){return legacy;}
const U8*native_score_row(int local,int client){
 assert(local==0&&client==client_now);
 return score_valid?(const U8*)score_row:0;
}
static U32 cgs[0x5968],connections[0x358a8];
U8*native_cgs=(U8*)cgs,*pc_client_connections=(U8*)connections;
static U8 sv_clients[18*0x4e100],g_clients[18*0x5880];
U8*host_clients=sv_clients;U8*volatile native_level_clients=g_clients;volatile int native_team_scores[16];
static int flag_dvar;void*volatile native_disable_setdstat=&flag_dvar;
int primary_client(void){return primary;}
int is_server_running(void){return server_running;}
U32 Sys_Milliseconds(void){return clock_ms;}
void*Dvar_FindVar(const char*n){return (void*)n;}
const char*Dvar_GetString(const void*d){
 if(!strcmp(d,"ub_unc_zm_filter"))return filter_now;
 if(!strcmp(d,"ui_mapname")||!strcmp(d,"mapname"))return map_now;
 if(!strcmp(d,"ui_gametype")||!strcmp(d,"g_gametype"))return game_type;
 return !strcmp(d,"ub_unc_host_pin")?pin:!strcmp(d,"net_matchmaking_playlist")?playlist:"";
}
static int bot_enemies,bot_soak;
int Dvar_GetInt(const void*d){if(!strcmp(d,"sv_maxclients"))return max_clients;if(!strcmp(d,"bot_enemies"))return bot_enemies;assert(!strcmp(d,"g_gameEnded"));return game_ended;}
int Dvar_GetBool(const void*d){if(d!=(const void*)&flag_dvar&&!strcmp(d,"sv_botsoak"))return bot_soak;return d==&flag_dvar?disable_setdstat:!strcmp(d,"scr_disableStatTracking")?no_tracking:0;}
U8*native_sys_value(int k){static U8 args[0x200];assert(k==4);return args;}
const char*native_va(const char*f,...){static char b[256];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);return b;}
void native_sv_send_command(int client,int type,const char*text){char b[300];assert(type==1);snprintf(b,sizeof b,"[%d %s]",client,text);strcat(sent,b);++sends;}
void native_sv_match_end(void){++match_ends;}
void native_random8(U8*out,U32 n){static U8 k=1;assert(n==8);memset(out,0,8);if(random_ok){out[0]=k++;out[5]=0x77;}}
int native_should_set_stats(void){return native_should;}
static int script_params=2,script_types[2]={2,7},script_delta=1;static const char*script_name="kills";
int Scr_GetNumParam(int inst){assert(!inst);return script_params;}
int native_scr_type(int inst,U32 i){assert(!inst&&i<2);return script_types[i];}
const char*Scr_GetString(int inst,U32 i){assert(!inst&&i==0);return script_name;}
int native_scr_int(int inst,U32 i){assert(!inst&&i==1);return script_delta;}
void saved_cg_deploy(int local){(void)local;++game_deploys;}
void saved_add_rank_xp(void*e,int c,const int*v){(void)e;(void)c;(void)v;++game_awards;}

static void state(int local,U32 s){*(volatile U32*)(client_ui+local*0x464+8)=s;}
/* hand a command to the hook as the game does: tokenized words */
static void receive_from(int local,const char*text){
 U32 seq=++cgs[(0x5968*local+0x24)/4];
 connections[(0x358a8*local+0x4344)/4]=connections[(0x358a8*local+0x4348)/4]=seq;
 static char copy[512];static const char*words[24];int n=0;
 strcpy(copy,text);for(char*p=strtok(copy," ");p&&n<24;p=strtok(0," "))words[n++]=p;
 U8*args=native_sys_value(4);memset(args,0,0x200);
 memcpy(args+0x84,&n,4);const char*const*w=words;memcpy(args+0xa4,&w,sizeof w);
 unc_cg_deploy(local);
}
static void receive(const char*text){receive_from(0,text);}
static void wipe(void){memset(cells,0,sizeof cells);stable_copies=0;}
static const char*take(void){static char out[4096];strcpy(out,sent);sent[0]=0;return out;}
static void slot(int n,int sv_state,int team,int score,U32 kills,U32 deaths,U32 assists,U32 headshots){
 memcpy(sv_clients+n*0x4e100,&sv_state,4);U8*c=g_clients+n*0x5880;
 memcpy(c+0x5544,&team,4);memcpy(c+0x5618,&score,4);memcpy(c+0x561c,&kills,4);memcpy(c+0x5620,&assists,4);memcpy(c+0x5624,&deaths,4);memcpy(c+0x5648,&headshots,4);
}

static void play_zm(const char*map,const char*mode,int players,int kills,int blocked){
 int reads=note_reads,writes=note_writes;
 active=1;stage=2;client_now=1;clock_ms+=300;state(0,10);
 strcpy(map_now,map);strcpy(game_type,mode);
 unc_award_join(blocked);
 *(volatile U32*)(native_match_scoreboard+SB_COUNT)=(U32)players;
 *(volatile int*)(native_match_scoreboard+SB_ROW_CLIENT)=client_now;
 *(volatile U32*)(native_match_scoreboard+0xab0)=3;
 score_row[8]=kills;
 receive("T unczmstats 0");receive("T unczmstat 1 kills 3");receive("T unczmstat 1 bullets 32");
 receive("T unczmstat 1 hits 16");receive("T unczmstat 1 distance 175");receive("T unczmstat 2 hits 30000");
 unc_award_frame();unc_award_frame();
 /* A malformed roster must not contribute the native column. */
 assert(unc_zm_match_stat(1,1)==(players<=8&&kills>3?kills:3));
 assert(unc_zm_match_stat(1,11)==16);
 assert(note_reads==reads&&note_writes==writes);
 unc_award_join(-1);state(0,0);active=0;
 for(int i=0;i<10;++i)unc_award_frame();
}
static void board_cases(void){
 server_running=hosting_now=modified=unlock=0;session_modes=8|16;slot_now=0;
 play_zm("zm_town","zstandard",2,13,0);
 assert(note_writes==2&&!strcmp(loaded_now,"0")&&!strcmp(best_lines[0],"13,32,0,0,0,0,0,0,0,0,16,175"));
 assert(unc_zm_match_self()==1&&unc_zm_match_stat(1,1)==13);
 play_zm("zm_town","zstandard",2,9,0);assert(note_writes==2);
 play_zm("zm_farm","zstandard",2,99,1);
 play_zm("zm_diner","zcleansed",2,99,0);
 play_zm("zm_town","zgrief",9,99,0);
 play_zm("zm_unknown","zclassic",2,99,0);
 assert(note_writes==2);
 play_zm("zm_transit","zclassic",3,23,0);assert(note_writes==4);
 assert(!strncmp(best_lines[0],"23,",3));
 strcpy(filter_now,"12");for(int i=0;i<6;++i)unc_award_frame();
 assert(!strcmp(loaded_now,"12")&&!strncmp(best_lines[0],"13,",3));
 strcpy(filter_now,"23");for(int i=0;i<6;++i)unc_award_frame();
 assert(!strcmp(loaded_now,"23")&&!strncmp(best_lines[0],"23,",3));
 strcpy(filter_now,"31");for(int i=0;i<6;++i)unc_award_frame();
 assert(!strcmp(loaded_now,"31")&&!best_lines[0][0]);
 fail_note=1;play_zm("zm_tomb","zgrief",1,15,0);assert(note_writes==4&&waiting==2);
 fail_note=0;clock_ms+=16000;unc_award_frame();unc_award_frame();
 assert(!waiting&&note_writes==6&&!strncmp(best_lines[5],"15,",3));
 /* A damaged newer copy leaves the previous verified row readable. */
 int damaged=0;
 for(int i=0;i<note_count;++i)if(!strcmp(notes[i].name,"zm-best-v1-1-0-b")){notes[i].data[33]^=1;damaged=1;}
 strcpy(filter_now,"0");for(int i=0;i<6;++i)unc_award_frame();
 assert(damaged&&!strncmp(best_lines[0],"13,",3));
 puts("PASS F148 Zombies: verified profile notes, map and mode/player filters, display-only matches, failed writes and recovery");
}
static void parity_cases(void){
 /* Public UNC browser, no playlist. The first score is a baseline. */
 playlist[0]=0;active=1;hosting_now=0;stage=2;session_modes=8;state(0,10);
 client_now=1;legacy=1;unc_award_join(0);wipe();
 score_row[3]=250;unc_award_frame();assert(!at("PlayerStatsList.RANKXP.StatValue"));
 score_row[3]=350;unc_award_frame();unc_award_frame();assert(at("PlayerStatsList.RANKXP.StatValue")==100);
 client_now=4;score_row[3]=1000;unc_award_frame();
 score_valid=0;unc_award_frame();score_valid=1;score_row[3]=1200;unc_award_frame();
 score_row[3]=0;unc_award_frame();score_row[3]=20;unc_award_frame();
 assert(at("PlayerStatsList.RANKXP.StatValue")==120);
 state(0,8);unc_award_frame();score_row[3]=400;state(0,10);unc_award_frame();assert(at("PlayerStatsList.RANKXP.StatValue")==120);
 receive("T uncxp 112 0 133 0 1 15");score_row[3]=500;unc_award_frame();
 assert(at("PlayerStatsList.RANKXP.StatValue")==135);
 unc_award_migrating();receive("T uncgunxp 7 10");assert(!unc_item_xp(normal_set,7));
 state(0,5);unc_award_frame();state(0,10);client_now=6;unc_award_frame();score_row[3]=900;unc_award_frame();
 assert(at("PlayerStatsList.RANKXP.StatValue")==135);
 receive("T uncxp 112 0 133 0 1 15");assert(at("PlayerStatsList.RANKXP.StatValue")==135);
 receive("T uncxp 112 0 155 0 1 15");assert(at("PlayerStatsList.RANKXP.StatValue")==150);
 unc_award_join(0);legacy=0;unc_award_frame();score_row[3]+=90;unc_award_frame();
 assert(at("PlayerStatsList.RANKXP.StatValue")==150);

 /* Reliable UNCGunXP has no stamp on the wire. Re-dispatch of the same native
    command cannot count twice. A new sequential award of the same value can. */
 receive("T uncgunxp 7 100");unc_cg_deploy(0);assert(unc_item_xp(normal_set,7)==100);
 receive("T uncgunxp 7 100");assert(unc_item_xp(normal_set,7)==200);
 ++cgs[0x24/4];unc_cg_deploy(0);assert(unc_item_xp(normal_set,7)==200);
 connections[0x4348/4]=cgs[0x24/4];unc_cg_deploy(0);assert(unc_item_xp(normal_set,7)==200);
 receive("T uncgunxp 7 100001");receive("T uncgunxp 7 -1");receive("T uncgunxp 7 0");receive("T uncgunxp 7 20 tail");
 receive("T uncgunxp 7 2147483649");receive("T uncgunxp 7 4.2");receive("T uncgunxp 7");
 receive("T uncgunxp 9 10");receive("T uncgunxp 245 10");receive("T uncgunxp 256 10");
 ddl_ready=0;receive("T uncgunxp 7 10");assert(!unc_item_xp(normal_set,7));ddl_ready=1;
 slot_now=1;receive("T uncgunxp 7 10");slot_now=0;receive_from(1,"T uncgunxp 7 10");
 assert(unc_item_xp(normal_set,7)==200&&!unc_item_xp(normal_set,8)&&!at("ItemStats.9.xp"));
 receive("T uncgunxp 7 100000");receive("T uncgunxp 7 1");assert(unc_item_xp(normal_set,7)==1500);
 stage=3;receive("T uncgunxp 8 20");stage=2;unc_award_join(-1);receive("T uncgunxp 8 20");assert(!unc_item_xp(normal_set,8));

 /* Already-paid saved ranks survive a zero XP migration without paying twice. */
 unc_award_join(0);wipe();cell(normal_set,"PlayerStatsList.RANK.StatValue",1)->value=2;
 receive("T uncxp 121 0 33 0 1 800");assert(at("PlayerStatsList.RANK.StatValue")==2&&!at("unlocks.0"));
 assert(at("PlayerStatsList.RANKXP.StatValue")==2800&&stable("PlayerStatsList.RANKXP.StatValue")==2000);
 receive("T uncxp 121 0 33 0 2 300");assert(at("PlayerStatsList.RANK.StatValue")==3&&at("unlocks.0")==1);
 receive("T uncaar 121 0");receive("T uncaar 122 0");U32 before=n_report;receive("T uncaar 121 0");assert(n_report==before);

 /* A PIN, mod, loose-script or host policy applies to every award. The fresh
    connection on the other side of a handoff inherits the stop. */
 for(int why=0;why<4;++why){
  wipe();unc_award_join(why==0);modified=why==1;unlock=why==2;
  if(why==3)receive("T uncmod 201 7");
  assert(unc_award_blocked());modified=unlock=0;
  unc_award_migrating();state(0,4);unc_award_frame();state(0,10);unc_award_frame();
  assert(unc_award_blocked());
  achievements[0]=0;receive("# MP_MISC_1");assert(!achievements[0]);
  receive("T uncxp 201 7 23 9 1 50");receive("T uncgunxp 7 50");
  receive("T uncwin 10000 32");receive("T unccareer 201 7 0 50 1 0 0 0 1");receive("T uncaar 201 7");
  assert(!at("PlayerStatsList.RANKXP.StatValue")&&!unc_item_xp(normal_set,7)&&!at("combatTrainingWins")&&
         !at("PlayerStatsList.score.StatValue")&&!at("AfterActionReportStats.valid"));
 }
 unc_award_join(0);receive("T uncmod bogus");assert(unc_award_blocked());
 unc_award_join(0);assert(!unc_award_blocked());receive("T uncgunxp 8 50");assert(unc_item_xp(normal_set,8)==50);

 /* Display-only Zombies leaderboards are independent of persistent awards. */
 session_modes=2|16;unc_award_join(1);client_now=2;receive("T unczmstats 0");receive("T unczm 3 2");
 static const char*const keys[]={"kills","bullets","downs","revives","grenade_kills","headshots","deaths","gibs","perks","doors","hits","miles_traveled"};
 for(int i=1;i<=12;++i){
  char text[80];snprintf(text,sizeof text,"T unczmstat 2 %s %d",keys[i-1],i);receive(text);unc_cg_deploy(0);
  assert(unc_zm_match_stat(2,i)==i);
 }
 receive("T unczmstat 2 other_kill -10");receive("T unczmstat 2 bad;kill 50");receive("T unczmstat 18 kills 5");
 receive("T unczmstat 3 hits 2147483647");receive("T unczmstat 3 hits 1");assert(unc_zm_match_stat(3,11)==0x7fffffff);
 receive("T unczmstat 3 hits -2147483648");assert(!unc_zm_match_stat(3,11));
 assert(!at("PlayerStatsList.kills.StatValue")&&unc_zm_match_self()==2&&unc_zm_match_stat(2,1)==1);
 unc_award_migrating();state(0,4);unc_award_frame();state(0,10);client_now=4;unc_award_frame();
 assert(unc_zm_match_self()==4&&unc_zm_match_stat(4,6)==6&&!unc_zm_match_stat(2,6));
 receive("T unczmstats 0");assert(!unc_zm_match_stat(2,6));
 receive("T unczmstat 4 headshots 2");receive("T unczmstat 4 HEADSHOTS -3");
 unc_award_join(-1);assert(unc_zm_match_stat(4,6)==2&&unc_zm_match_self()==4);

 /* Wii U host: original score, separate native scaling, active humans only. */
 active=0;hosting_now=1;server_running=0;session_modes=2;unc_award_new_game();server_running=1;
 int xp[2]={75,0};U32 info[3]={0,0,0x10000000u};take();
 assert(unc_award_event(0,0,xp,info,2,7,25)==1&&scaled_calls==1);
 assert(strstr(sent,"[0 T uncxp ")&&strstr(sent," 75][0 T uncgunxp 7 50]"));take();
 info[2]=0;unc_award_event(0,0,xp,info,2,7,25);info[2]=0x10000000u;
 unc_award_event(0,0,xp,info,1,7,25);unc_award_event(0,0,xp,info,2,9,25);unc_award_event(0,0,xp,info,2,7,0);
 assert(scaled_calls==1&&!strstr(take(),"uncgunxp"));
 *(U32*)(sv_clients+0x40288)=1;unc_award_event(0,0,xp,info,2,7,25);*(U32*)(sv_clients+0x40288)=0;
 max_clients=1;unc_award_event(0,1,xp,info,2,7,25);max_clients=18;
 disable_setdstat=1;unc_award_event(0,0,xp,info,2,7,25);disable_setdstat=0;
 assert(!sent[0]&&scaled_calls==1);
 strcpy(pin,"1234");unc_award_host_frame();assert(strstr(take(),"[0 T uncmod "));
 unc_award_host_frame();assert(!sent[0]);pin[0]=0;
 assert(!unc_should_award());unc_award_event(0,0,xp,info,2,7,25);unc_sv_match_end();assert(!sent[0]);
 unc_award_new_game();assert(unc_should_award());unlock=1;assert(!unc_should_award());unlock=0;
 unc_award_new_game();assert(!unc_should_award());
 session_modes=2|16;server_running=0;unc_award_new_game();server_running=1;modified=1;
 int ent=0;script_name="kills";script_params=2;script_types[0]=2;script_types[1]=7;script_delta=1;
 assert(!unc_zm_stat_gate((U8*)&ent,1)&&!strcmp(take(),"[-1 T unczmstats 0][-1 T unczmstat 0 kills 1]"));
 puts("PASS F148: UNC public lobby, legacy baselines, eligibility, rank reconciliation, gun XP send/receive, migration fence and Zombies rows");
}

int main(void){
 native_rank_table[0xc04]=1;state(0,10);
 /* ---- the player's side: XP ---- */
 receive("X 1 2");receive("T");receive("Tx uncxp 1 1 1 1 1 5");receive("T other 1");
 assert(game_deploys==4&&!n_xp&&!n_refused);                       /* not ours: the game's routine */
 receive("T uncxp 7 0 9 0 1 150");
 assert(game_deploys==4&&n_xp==1&&at("PlayerStatsList.RANKXP.StatValue")==150&&stable_copies==1&&stable("PlayerStatsList.RANKXP.StatValue")==0);
 receive("T uncxp 7 0 9 0 1 150");receive("T uncxp 7 0 9 0 0 150");
 assert(n_xp==1&&n_dup==1&&n_refused==1&&at("PlayerStatsList.RANKXP.StatValue")==150);   /* the same award again; a zero sequence */
 receive("T uncxp 7 0 9 0 3 100");receive("T uncxp 7 0 9 0 2 100");
 assert(n_xp==2&&n_dup==2&&at("PlayerStatsList.RANKXP.StatValue")==250&&stable_copies==1);  /* a known stream only takes a higher sequence */
 receive("T uncxp 7 0 10 0 1 50");                                 /* a new authority in the same match (a new host): its own count */
 assert(n_xp==3&&at("PlayerStatsList.RANKXP.StatValue")==300&&stable_copies==1&&!at("PlayerStatsList.RANK.StatValue"));
 /* a rank-up through two ranks: RANK, MINXP, MAXXP of the new one, each passed rank's tokens */
 receive("T uncxp 7 0 10 0 2 2800 trailing words are not a fault");
 assert(at("PlayerStatsList.RANKXP.StatValue")==3100&&at("PlayerStatsList.RANK.StatValue")==3&&at("PlayerStatsList.MINXP.StatValue")==3000&&
        at("PlayerStatsList.MAXXP.StatValue")==4000&&at("unlocks.0")==3&&at("unlocks.7")==2);
 receive("T uncxp 7 0 10 0 3 2000");                                /* rank 5 has no token row */
 assert(at("PlayerStatsList.RANK.StatValue")==5&&at("unlocks.0")==4);
 receive("T uncxp 7 0 10 0 4 999999");                              /* held to the table's maximum */
 assert(at("PlayerStatsList.RANKXP.StatValue")==9500&&at("PlayerStatsList.RANK.StatValue")==9&&at("PlayerStatsList.MAXXP.StatValue")==9500&&n_gain==9500);
 {U32 before=n_refused;receive("T uncxp 7 0 10 0 5 10");assert(n_refused==before+1&&at("PlayerStatsList.RANKXP.StatValue")==9500);}   /* at the maximum: nothing */
 /* refused words */
 {static const char*const bad[]={"T uncxp 7 0 9 0 9 0","T uncxp 7 0 9 0 9 -5","T uncxp 7 0 9 0 9 4294967296","T uncxp 7 0 9 0 9 2147483648","T uncxp 0 0 9 0 9 5",
   "T uncxp 7 0 0 0 9 5","T uncxp 7 0 9 0 9 5x","T uncxp 7 0 9 0 9","T uncxp 7 0 9 0 +9 5","T uncxp 7 0 9 0  5"};
  wipe();U32 r=n_refused,x=n_xp;
  for(unsigned i=0;i<sizeof bad/sizeof*bad;++i)receive(bad[i]);
  assert(n_xp==x&&!at("PlayerStatsList.RANKXP.StatValue")&&n_refused>=r+8);}
 /* a failed write is not counted and not remembered: the same award is taken when it comes again */
 wipe();fail_path="PlayerStatsList.RANKXP.StatValue";receive("T uncxp 70 0 9 0 1 40");fail_path=0;
 {U32 x=n_xp;receive("T uncxp 70 0 9 0 1 40");assert(n_xp==x+1&&at("PlayerStatsList.RANKXP.StatValue")==40);}

 /* ---- when nothing is earned ---- */
 {U32 x=n_xp,r=n_refused;
  mounted=0;receive("T uncxp 8 0 9 0 1 10");mounted=1;                              /* no UNC profile mounted */
  session_modes=2|4;receive("T uncxp 8 0 9 0 1 10");session_modes=2|16;receive("T uncxp 8 0 9 0 1 10");session_modes=1;receive("T uncxp 8 0 9 0 1 10");session_modes=2;   /* online; Zombies; an offline session (F126: Private alone is a direct join and earns, see the end) */
  hosting_now=0;receive("T uncxp 8 0 9 0 1 10");hosting_now=1;     /* true System Link, even with a stale playlist */
  state(0,8);receive("T uncxp 8 0 9 0 1 10");state(0,10);                           /* still loading */
  state(1,10);receive_from(1,"T uncxp 8 0 9 0 1 10");                               /* the second local player */
  native_rank_table[0xc04]=0;receive("T uncxp 8 0 9 0 1 10");native_rank_table[0xc04]=1;   /* no rank table */
  assert(n_xp==x&&n_refused==r+8&&game_deploys==4);                                  /* refused, and still not handed to the game */
  receive("T uncxp 8 0 9 0 1 10");assert(n_xp==x+1);}

 {U32 x=n_xp;slot_now=1;receive("T uncxp 8 0 9 0 2 10");slot_now=0;assert(n_xp==x&&rank_changes==3);}   /* F121: the unlock-all profile earns nothing; three rank-ups so far */
 /* ---- career, once for a match ---- */
 wipe();
 receive("T unccareer 7 0 0 1200 9 4 3 2 1");
 assert(n_career==1&&at("PlayerStatsList.score.StatValue")==1200&&at("PlayerStatsList.CAREER_SCORE.StatValue")==1200&&at("PlayerStatsList.kills.StatValue")==9&&
        at("PlayerStatsList.deaths.StatValue")==4&&at("PlayerStatsList.assists.StatValue")==3&&at("PlayerStatsList.headshots.StatValue")==2&&
        at("PlayerStatsList.wins.StatValue")==1&&!at("PlayerStatsList.losses.StatValue")&&!at("PlayerStatsList.ties.StatValue"));
 assert(at("PlayerStatsByGameType.tdm.score.StatValue")==1200&&at("PlayerStatsByGameType.tdm.kills.StatValue")==9&&at("PlayerStatsByGameType.tdm.wins.StatValue")==1&&
        !cell(normal_set,"PlayerStatsByGameType.tdm.CAREER_SCORE.StatValue",0));
 receive("T unccareer 7 0 0 1200 9 4 3 2 1");assert(n_career==1&&at("PlayerStatsList.kills.StatValue")==9);            /* the same match again */
 receive("T unccareer 8 0 2 100 1 1 0 0 2");receive("T unccareer 9 0 1 0 0 2 0 0 3");
 assert(n_career==3&&at("PlayerStatsList.kills.StatValue")==10&&at("PlayerStatsList.losses.StatValue")==1&&at("PlayerStatsList.ties.StatValue")==1&&
        at("PlayerStatsByGameType.dom.losses.StatValue")==1&&at("PlayerStatsByGameType.dm.ties.StatValue")==1&&at("PlayerStatsList.CAREER_SCORE.StatValue")==1300);
 receive("T unccareer 10 0 0 5 0 0 0 99 0");receive("T unccareer 11 0 0 5 0 0 0 99 0");                                 /* a field that cannot hold the sum keeps its value */
 assert(at("PlayerStatsList.headshots.StatValue")==2&&at("PlayerStatsList.score.StatValue")==1310);
 {static const char*const bad[]={"T unccareer 12 0 32 1 1 1 1 1 1","T unccareer 12 0 0 2147483648 1 1 1 1 1","T unccareer 12 0 0 1 65536 1 1 1 1","T unccareer 12 0 0 1 1 1 1 1 4",
   "T unccareer 12 0 0 1 1 1 1 1","T unccareer 12 0 0 1 1 1 1 1 1 1","T unccareer 0 0 0 1 1 1 1 1 1","T unccareer 12 0 3 1 1 1 1 1 1","T unccareer 12 0 0 1 1 1 1 -1 1"};
  U32 c=n_career,k=at("PlayerStatsList.kills.StatValue");
  for(unsigned i=0;i<sizeof bad/sizeof*bad;++i)receive(bad[i]);
  assert(n_career==c&&at("PlayerStatsList.kills.StatValue")==k);}

 /* ---- the match report ---- */
 wipe();memset(&report,0,sizeof report);
 receive("T uncxp 21 0 9 0 1 700");receive("T uncxp 21 0 9 0 2 500");receive("T uncxp 21 0 55 0 1 30");
 assert(at("PlayerStatsList.RANKXP.StatValue")==1230&&stable("PlayerStatsList.RANKXP.StatValue")==0);
 receive("T uncaar 21 0");
 assert(n_report==1&&at("AfterActionReportStats.xpEarned")==1230&&at("AfterActionReportStats.valid")==1&&!at("AfterActionReportStats.matchBonus")&&!at("AfterActionReportStats.miscBonus")&&
        !strcmp(cell(normal_set,"AfterActionReportStats.lobbyPopup",0)->text,"summary")&&stable("PlayerStatsList.RANKXP.StatValue")==0&&stable("PlayerStatsList.RANK.StatValue")==0);
 {U32 d=n_dup;receive("T uncaar 21 0");assert(n_report==1&&n_dup==d+1);}
 /* the next match: its report is its own XP, and the baseline is the XP before it */
 receive("T uncxp 22 0 9 0 1 2000");
 assert(stable_copies==2&&stable("PlayerStatsList.RANKXP.StatValue")==1230);
 receive("T uncaar 22 0");
 assert(n_report==2&&at("AfterActionReportStats.xpEarned")==2000&&stable("PlayerStatsList.RANKXP.StatValue")==1230&&stable("PlayerStatsList.RANK.StatValue")==1&&at("PlayerStatsList.RANK.StatValue")==3);
 /* a match in which nothing was earned: a report of 0, baseline the current XP */
 receive("T uncaar 23 0");
 assert(n_report==3&&at("AfterActionReportStats.xpEarned")==0&&stable("PlayerStatsList.RANKXP.StatValue")==3230);
 {U32 r=n_refused;receive("T uncaar 0 0");receive("T uncaar 24 0 1");receive("T uncaar 24");receive("T uncaar x 0");assert(n_refused==r+4&&n_report==3);}
 /* F146: the stock report's own row. Three stored rows with client numbers 7, 5 and 2 and ids as a Windows host gives them (none is
    the console account's); by score they stand 2, 0, 1. The report for match 23 was just completed while this console was client 5. */
 {volatile U8*b=native_match_scoreboard;U32 n=3;memcpy((void*)(b+0xbb4),&n,4);
  int clients[3]={7,5,2};
  for(int i=0;i<3;++i){U32 hi=0x01100001u,lo=0x1000u+(U32)i;memcpy((void*)(b+i*0x98),&hi,4);memcpy((void*)(b+i*0x98+4),&lo,4);memcpy((void*)(b+i*0x98+0x18),&clients[i],4);}
  rows_by_score[0]=2;rows_by_score[1]=0;rows_by_score[2]=1;
  assert(aar_client==5&&report.complete);
  /* the row in third place is stored row 1, client 5: this player's. The answer is the row's own id, which is what the game compares it with. */
  assert(unc_aar_self(0,0,2,0x01100001u,0x1001u)==0x0110000100001001ull);
  assert(unc_aar_self(0,0,0,0x01100001u,0x1002u)==~0x0110000100001002ull&&unc_aar_self(0,0,1,0x01100001u,0x1000u)==~0x0110000100001000ull);
  /* a host that gives every player the id 0: still this player's row and no other */
  assert(unc_aar_self(0,0,2,0,0)==0&&unc_aar_self(0,0,0,0,0)==~0ull&&unc_aar_self(0,0,1,0,0)==~0ull);
  /* nothing to decide it by: the game's own test, the console account's id */
  assert(unc_aar_self(0,0,3,1,2)==live_xuid);                                                    /* a place past the rows */
  rows_by_score[2]=9;assert(unc_aar_self(0,0,2,1,2)==live_xuid);rows_by_score[2]=1;                /* a stored row the scoreboard does not have */
  n=0;memcpy((void*)(b+0xbb4),&n,4);assert(unc_aar_self(0,0,2,1,2)==live_xuid);
  n=19;memcpy((void*)(b+0xbb4),&n,4);assert(unc_aar_self(0,0,2,1,2)==live_xuid);n=3;memcpy((void*)(b+0xbb4),&n,4);
  assert(unc_aar_self(0,1,2,1,2)==live_xuid&&unc_aar_self(0,2,2,1,2)==live_xuid&&unc_aar_self(0,-1,2,1,2)==live_xuid);   /* another local client's (empty) scoreboard, and no local client */
  report.complete=0;assert(unc_aar_self(0,0,2,0x01100001u,0x1001u)==live_xuid);report.complete=1;
  /* a new connection: the client number is forgotten until that match's own report arrives */
  was_connected=0;receive("T uncnothing 1");assert(aar_client==-1&&unc_aar_self(0,0,2,0x01100001u,0x1001u)==live_xuid);
  /* the report's headshots are the host's career figure of the same match; a report without one says 0 */
  client_now=2;receive("T unccareer 30 0 0 100 5 4 3 2 1");receive("T uncaar 30 0");
  assert(aar_client==2&&at("AfterActionReportStats.headShots")==2&&unc_aar_self(0,0,0,7,7)==0x0000000700000007ull&&unc_aar_self(0,0,2,7,7)==~0x0000000700000007ull);
  receive("T uncaar 31 0");assert(at("AfterActionReportStats.headShots")==0);
  {U32 d=n_dup;client_now=7;receive("T uncaar 31 0");assert(n_dup==d+1&&aar_client==2);}          /* a repeated report changes nothing */
  client_now=5;}

 /* ---- wins ---- */
 wipe();
 receive("T uncwin 5000 0");receive("T uncwin 5000 0");receive("T uncwin 5000 32");
 assert(n_win==1&&at("PlayerStatsByGameType.tdm.wins.StatValue")==1&&!at("combatTrainingWins"));                 /* once in a connection for a start time */
 receive("T uncwin 6000 32");receive("T uncwin 7000 2");
 assert(n_win==3&&at("combatTrainingWins")==1&&at("PlayerStatsByGameType.dom.wins.StatValue")==1);
 state(0,3);receive("X");state(0,10);receive("T uncwin 5000 0");                                                  /* another connection: the same start time counts again */
 assert(n_win==4&&at("PlayerStatsByGameType.tdm.wins.StatValue")==2);
 {U32 r=n_refused;receive("T uncwin -1 0");receive("T uncwin 8000 33");receive("T uncwin 8000 3");receive("T uncwin 8000");receive("T uncwin 8000 1x");assert(n_refused==r+5&&n_win==4);}
 /* F130: a win for a game type that is not a party game, or not a valid one, is not counted */
 {U32 r=n_refused;receive("T uncwin 8100 1");receive("T uncwin 8200 4");receive("T uncwin 8300 31");assert(n_refused==r+3&&n_win==4);}
 {U32 o=n_other;receive("T uncnew 3 1");receive("T uncfuture 1 2 3");assert(n_other==o+2&&game_deploys==5);}       /* words this build does not know: taken, not handed on */

 /* ---- the host's side ---- */
 int value[2]={75,0};
 for(int i=0;i<18;++i)slot(i,0,0,0,0,0,0,0);
 slot(0,5,1,900,7,2,1,3);slot(1,5,2,400,2,7,0,0);slot(2,5,9,0,0,0,0,0);slot(3,3,1,50,1,1,0,0);slot(4,5,1,0,0,0,0,0);
 /* not a UNC matchmaking match: everything is the game's */
 playlist[0]=0;native_should=0;session_modes=4;
 assert(unc_should_award()==0&&unc_award_from_script(0,0,value)==0&&game_awards==1&&!sends);
 native_should=1;assert(unc_should_award()==1);native_should=0;
 unc_add_rank_xp(0,0,value);unc_sv_match_end();
 assert(game_awards==2&&!sends&&match_ends==1);
 strcpy(playlist,"tdm_playlist");session_modes=2|16;assert(!unc_should_award());session_modes=2|4;assert(!unc_should_award());session_modes=2;
 /* a UNC matchmaking match */
 server_running=0;unc_award_new_game();server_running=1;
 assert(unc_should_award()==1&&unc_award_from_script(0,0,value)==1&&game_awards==2);
 assert(!strcmp(take(),"[0 T uncxp 1 30464 1 30464 1 75]"));                                                        /* the id: 8 random bytes as two words; the first award's authority is the match id */
 unc_add_rank_xp(0,1,value);value[0]=20;unc_add_rank_xp(0,0,value);
 assert(!strcmp(take(),"[1 T uncxp 1 30464 1 30464 1 75][0 T uncxp 1 30464 1 30464 2 20]"));                          /* a sequence for each player */
 value[0]=0;unc_add_rank_xp(0,0,value);value[0]=-5;unc_add_rank_xp(0,0,value);value[0]=5;
 unc_add_rank_xp(0,3,value);unc_add_rank_xp(0,7,value);unc_add_rank_xp(0,18,value);unc_add_rank_xp(0,-1,value);    /* nothing to give; a slot that is not an active player */
 disable_setdstat=1;unc_add_rank_xp(0,0,value);disable_setdstat=0;
 assert(!sent[0]&&game_awards==2);
 /* a round restart keeps the match; the end of the match sends each player's totals and the report signal */
 unc_award_new_game();unc_add_rank_xp(0,0,value);
 assert(!strcmp(take(),"[0 T uncxp 1 30464 1 30464 3 5]"));
 native_team_scores[1]=75;native_team_scores[2]=60;
 unc_sv_match_end();
 /* slot 4 played and scored nothing, but its team won: an outcome alone is worth sending, as on Windows */
 assert(match_ends==2&&!strcmp(take(),"[0 T unccareer 1 30464 0 900 7 2 1 3 1][1 T unccareer 1 30464 0 400 2 7 0 0 2][4 T unccareer 1 30464 0 0 0 0 0 0 1][-1 T uncaar 1 30464]"));
 /* the next match has a new id and starts its sequences again */
 unc_award_new_game();unc_add_rank_xp(0,0,value);
 assert(!strcmp(take(),"[0 T uncxp 2 30464 2 30464 1 5]"));
 /* a server that stopped without ending its match: the next game is a new match too */
 server_running=0;unc_award_new_game();server_running=1;unc_add_rank_xp(0,0,value);
 assert(!strcmp(take(),"[0 T uncxp 3 30464 3 30464 1 5]"));
 /* a tie; a mode other than Team Deathmatch has no outcome; a match that did not end as a match sends nothing */
 native_team_scores[2]=75;unc_sv_match_end();
 assert(!strcmp(take(),"[0 T unccareer 3 30464 0 900 7 2 1 3 3][1 T unccareer 3 30464 0 400 2 7 0 0 3][4 T unccareer 3 30464 0 0 0 0 0 0 3][-1 T uncaar 3 30464]"));
 unc_award_new_game();strcpy(game_type,"dom");unc_sv_match_end();
 assert(!strcmp(take(),"[0 T unccareer 4 30464 2 900 7 2 1 3 0][1 T unccareer 4 30464 2 400 2 7 0 0 0][-1 T uncaar 4 30464]"));
 unc_award_new_game();game_ended=0;unc_sv_match_end();assert(!sent[0]);game_ended=1;
 unc_award_new_game();no_tracking=1;unc_sv_match_end();assert(!strcmp(take(),"[-1 T uncaar 5 30464]"));no_tracking=0;
 unc_award_new_game();strcpy(game_type,"unknown");unc_sv_match_end();assert(!strcmp(take(),"[-1 T uncaar 6 30464]"));strcpy(game_type,"tdm");
 /* no random bytes to be had: an id is still made, and is not zero */
 unc_award_new_game();random_ok=0;unc_add_rank_xp(0,0,value);
 {unsigned a,b,c,d,s;int amt;assert(sscanf(take(),"[0 T uncxp %u %u %u %u %u %d]",&a,&b,&c,&d,&s,&amt)==6&&(a|b)&&a==c&&b==d&&s==1&&amt==5);}
 /* what a player's side makes of the host's own words */
 wipe();memset(&report,0,sizeof report);memset(streams,0,sizeof streams);
 receive("T uncxp 1 30464 1 30464 1 75");receive("T unccareer 1 30464 0 900 7 2 1 3 1");receive("T uncaar 1 30464");
 assert(at("PlayerStatsList.RANKXP.StatValue")==75&&at("PlayerStatsList.kills.StatValue")==7&&at("AfterActionReportStats.xpEarned")==75);
 assert(strstr(unc_award_status(),"xp=")&&strstr(unc_award_status()," sent="));
 /* ---- F122: Zombies stats ---- */
 wipe();session_modes=2|16;strcpy(playlist,"zm");
 {U32 z=n_zm,r=n_refused;
  receive("T unczm 3 1");receive("T unczm 3 4");receive("T unczm 8 2");receive("T unczm 0 1000");
  assert(n_zm==z+4&&at("PlayerStatsList.kills.StatValue")==5&&at("PlayerStatsList.revives.StatValue")==2&&at("PlayerStatsList.time_played_total.StatValue")==1000);
  receive("T unczm 3 -2");receive("T unczm 8 -9");                                              /* a negative delta, never below 0 */
  assert(n_zm==z+6&&at("PlayerStatsList.kills.StatValue")==3&&at("PlayerStatsList.revives.StatValue")==0);
  receive("T unczm 11 1");receive("T unczm 3 0");receive("T unczm 3 1001");receive("T unczm 3 -1001");receive("T unczm -1 1");receive("T unczm 3");receive("T unczm x 1");receive("T unczm 3 1.5");
  assert(n_zm==z+6&&n_refused==r+8&&at("PlayerStatsList.kills.StatValue")==3);
  /* not in a Multiplayer session, not on the unlock-all profile, not while loading; and the Multiplayer commands give nothing in Zombies */
  session_modes=2;receive("T unczm 3 1");session_modes=2|16;slot_now=1;receive("T unczm 3 1");slot_now=0;state(0,8);receive("T unczm 3 1");state(0,10);
  receive("T uncxp 90 0 9 0 1 50");receive("T uncaar 90 0");
  assert(n_zm==z+6&&at("PlayerStatsList.kills.StatValue")==3&&!at("PlayerStatsList.RANKXP.StatValue")&&game_deploys==5);}
 /* the host: a script's (stat name, whole number) for one of the eleven stats is sent to that player and the game's routine stops there */
 take();slot(0,5,1,0,0,0,0,0);slot(3,3,1,0,0,0,0,0);
 {int ent0=0,ent3=3,ent20=20;native_should=1;
  assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!strcmp(take(),"[-1 T unczmstats 0][-1 T unczmstat 0 kills 1][0 T unczm 3 1]"));
  script_name="REVIVES";script_delta=2;assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!strcmp(take(),"[-1 T unczmstat 0 REVIVES 2][0 T unczm 8 2]"));
  script_delta=-3;script_name="downs";assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!strcmp(take(),"[-1 T unczmstat 0 downs -3][0 T unczm 5 -3]"));
  script_delta=0;assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!sent[0]);script_delta=5000;assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!strcmp(take(),"[-1 T unczmstat 0 downs 5000]"));script_delta=1;
  assert(unc_zm_stat_gate((U8*)&ent3,1)==0&&unc_zm_stat_gate((U8*)&ent20,1)==0&&!sent[0]);                                  /* not an active player */
  /* everything else is the game's own answer */
  script_name="perk_bought";assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!strcmp(take(),"[-1 T unczmstat 0 perk_bought 1]"));script_name="kills";
  assert(unc_zm_stat_gate((U8*)&ent0,0)==1&&unc_zm_stat_gate(0,1)==1);                                                      /* the per-mode stat alone; no entity */
  script_params=3;assert(unc_zm_stat_gate((U8*)&ent0,1)==1);script_params=2;script_types[1]=6;assert(unc_zm_stat_gate((U8*)&ent0,1)==1);script_types[1]=7;
  script_types[0]=7;assert(unc_zm_stat_gate((U8*)&ent0,1)==1);script_types[0]=2;
  strcpy(playlist,"tdm_playlist");assert(unc_zm_stat_gate((U8*)&ent0,1)==0);playlist[0]=0;assert(unc_zm_stat_gate((U8*)&ent0,1)==0);strcpy(playlist,"ZM");
  assert(unc_zm_stat_gate((U8*)&ent0,1)==0);take();
  session_modes=2;assert(unc_zm_stat_gate((U8*)&ent0,1)==1);session_modes=2|16|4;assert(unc_zm_stat_gate((U8*)&ent0,1)==1);session_modes=2|16;
  native_should=0;script_name="other";assert(unc_zm_stat_gate((U8*)&ent0,1)==0&&!sent[0]);native_should=0;script_name="kills";}
 session_modes=2;strcpy(playlist,"tdm_playlist");
 assert(strstr(unc_award_status()," zm=6"));
 /* ---- F125: the win message's sender, and achievements ---- */
 wipe();session_modes=2;strcpy(playlist,"tdm_playlist");take();slot(0,5,1,0,0,0,0,0);slot(3,3,1,0,0,0,0,0);
 {int ent0=0,ent3=3;U32 w=n_win_sent;native_should=1;server_running=0;unc_award_new_game();server_running=1;
  script_params=2;script_types[0]=2;script_types[1]=7;script_name="wins";script_delta=1;
  strcpy(game_type,"tdm");assert(unc_stat_gate_b((U8*)&ent0,1)==1&&!sent[0]);                                  /* not a party game: the game's own answer */
  strcpy(game_type,"gun");assert(unc_stat_gate_b((U8*)&ent0,1)==0&&!strncmp(take(),"[0 T uncwin ",12)&&n_win_sent==w+1);
  assert(unc_stat_gate_b((U8*)&ent0,1)==0&&!sent[0]&&n_win_sent==w+1);                                         /* once for a slot in a match; the game's routine still stops */
  assert(unc_stat_gate_b((U8*)&ent3,1)==1&&!sent[0]);                                                          /* not an active player */
  script_delta=2;assert(unc_stat_gate_b((U8*)&ent0,1)==1);script_delta=1;script_name="kills";assert(unc_stat_gate_b((U8*)&ent0,1)==1);script_name="wins";
  assert(unc_stat_gate_b((U8*)&ent0,0)==1);                                                                    /* the per-mode stat alone */
  server_running=0;unc_award_new_game();server_running=1;assert(unc_stat_gate_b((U8*)&ent0,1)==0&&strstr(take()," 3]")&&n_win_sent==w+2);        /* a new match counts again; 3 is this test's number for gun */
  /* Combat Training: not a party game, with bot enemies, not a bot soak */
  server_running=0;unc_award_new_game();server_running=1;script_name="combatTrainingWins";script_delta=4;
  assert(unc_dstat_gate((U8*)&ent0)==1&&!sent[0]);                                                             /* a party game is never Combat Training */
  strcpy(game_type,"tdm");assert(unc_dstat_gate((U8*)&ent0)==1&&!sent[0]);bot_enemies=6;                       /* no bot enemies */
  assert(unc_dstat_gate((U8*)&ent0)==0&&strstr(take()," 32]")&&n_win_sent==w+3);
  assert(unc_dstat_gate((U8*)&ent0)==0&&!sent[0]);
  server_running=0;unc_award_new_game();server_running=1;bot_soak=1;assert(unc_dstat_gate((U8*)&ent0)==1);bot_soak=0;script_delta=0;assert(unc_dstat_gate((U8*)&ent0)==1);script_delta=4;
  playlist[0]=0;hosting_now=0;assert(!unc_dstat_gate((U8*)&ent0)&&!unc_stat_gate_b((U8*)&ent0,1)&&!sent[0]);hosting_now=1;strcpy(playlist,"tdm_playlist");
  bot_enemies=0;native_should=0;
  /* the host's side of an achievement: the script's id goes to that player as the stock command; not in an online session, not for a class, not for a bot's entity */
  {unsigned short reference[2]={0,0},other[2]={0,1},far[2]={3,0};script_params=1;script_types[0]=2;script_name="ZM_DONT_FIRE";U32 a=n_ach_sent;
   *(U32*)(native_g_entities+0x15c)=1;*(int*)native_g_entities=0;*(U32*)(native_g_entities+3*0x340+0x15c)=1;*(int*)(native_g_entities+3*0x340)=3;
   unc_give_achievement(reference);assert(!strcmp(take(),"[0 # ZM_DONT_FIRE]")&&n_ach_sent==a+1);
   unc_give_achievement(other);unc_give_achievement(far);session_modes=2|4;unc_give_achievement(reference);session_modes=2;
   script_name="bad id";unc_give_achievement(reference);script_name="";unc_give_achievement(reference);script_types[0]=7;unc_give_achievement(reference);
   assert(!sent[0]&&n_ach_sent==a+1);script_types[0]=2;script_params=2;}
  /* F142: the method a script is given: UNC's part, then the handler the table's entry holds now. The game's own (empty): nothing more.
     One a plugin put there: called once, with the same reference, after UNC's command; and in a session UNC does not act in, it alone. */
  {unsigned short reference[2]={0,0};script_params=1;script_types[0]=2;script_name="ZM_DONT_FIRE";U32 a=n_ach_sent;int s0;
   native_give_achievement_slot[0]=stock_give;unc_give_achievement_method(reference);assert(!strcmp(take(),"[0 # ZM_DONT_FIRE]")&&n_ach_sent==a+1&&!plugin_gives);
   s0=sends;native_give_achievement_slot[0]=plugin_give;unc_give_achievement_method(reference);assert(!strcmp(take(),"[0 # ZM_DONT_FIRE]")&&n_ach_sent==a+2&&plugin_gives==1&&plugin_reference==reference&&plugin_saw_sends==s0+1);
   session_modes=2|4;unc_give_achievement_method(reference);assert(!sent[0]&&n_ach_sent==a+2&&plugin_gives==2);session_modes=2;
   native_give_achievement_slot[0]=0;unc_give_achievement_method(reference);assert(!strcmp(take(),"[0 # ZM_DONT_FIRE]")&&plugin_gives==2);
   native_give_achievement_slot[0]=unc_give_achievement_method;unc_give_achievement_method(reference);assert(!strcmp(take(),"[0 # ZM_DONT_FIRE]")&&plugin_gives==2);   /* never itself */
   native_give_achievement_slot[0]=stock_give;script_params=2;}
  /* the player's side: "# <id>" for the primary local player goes to the marker routine and on to the game's own (empty) one */
  {int d=game_deploys;achievements[0]=0;receive("# ZM_DONT_FIRE");assert(!strcmp(achievements,"ZM_DONT_FIRE@0;")&&game_deploys==d+1);}
  /* the local triggers, after a command taken for the earned profile */
  achievements[0]=0;cell(normal_set,"combatTrainingWins",1)->value=10;cell(normal_set,"PlayerStatsByGameType.gun.wins.StatValue",1)->value=6;cell(normal_set,"PlayerStatsByGameType.sas.wins.StatValue",1)->value=4;
  receive("T uncwin 9100 32");assert(strstr(achievements,"MP_MISC_4@0;")&&strstr(achievements,"MP_MISC_5@0;"));
  assert(strstr(unc_award_status()," wins_sent=")&&strstr(unc_award_status()," ach_sent="));}
 /* F127: a migration command goes to the follower and no further: it is neither an award nor a refused one */
 {U32 r=n_refused;receive("T uncmigfc 7 3");assert(migrate_commands==1&&n_refused==r);receive("T uncwin 9250 32");assert(migrate_commands==1);}
 /* F131: a chat line goes to the chat receiver and not to the game's handler; any other command still does */
 {int g=game_deploys;receive("+ hello");receive("j hello");assert(chat_lines==2&&game_deploys==g);receive("f hello");assert(chat_lines==2&&game_deploys==g+1);}
 /* F126: a UNC match joined directly runs as Private alone (8); it earns as a System Link one does, and an online session still does not */
 {U32 w=n_win,r=n_refused;session_modes=8;active=1;hosting_now=0;unc_award_join(0);receive("T uncwin 9300 32");assert(n_win==w+1&&n_refused==r);session_modes=8|4;receive("T uncwin 9400 32");assert(n_win==w+1&&n_refused==r+1);session_modes=2;}
 puts("PASS: the win message's sender and achievements (F125): a party win and a Combat Training win sent once for a slot in a match; giveachievement sent as the stock command; the command and the local triggers reach the marker routine");
 puts("PASS: earning into UNC's profile (F120): uncxp once for each stamp with rank-ups and tokens, unccareer and uncaar once for a match, uncwin once for a connection; the host's sends for a UNC matchmaking match and the game's own routines otherwise");
 parity_cases();
 board_cases();
 /* Numbered-only host, dual events, no native score row, denied award,
    current profile vs existing retail, no stale counters after exit. */
 {
  wipe();session_modes=8|16;slot_now=0;mounted=1;modified=hosting_now=server_running=0;
  client_now=1;score_valid=0;stage=2;active=1;state(0,10);
  *(volatile U32*)(native_match_scoreboard+SB_COUNT)=2;
  *(volatile int*)(native_match_scoreboard+SB_ROW_CLIENT)=1;
  strcpy(map_now,"zm_nuked");strcpy(game_type,"zstandard");strcpy(filter_now,"12");
  unc_award_join(0);
  int oldreads=zr_reads;
  receive("T unczm 3 5");receive("T unczm 3 4");receive("T unczm 8 2");
  receive("T unczm 1 7");receive("T unczmstat 1 weighted_downs 7");
  receive("T unczmstat 1 kills 9");receive("T unczm 7 4");receive("T unczm 7 -1");
  clock_ms+=300;unc_award_frame();
  assert(unc_zm_match_stat(1,1)==9&&unc_zm_match_stat(1,3)==0&&unc_zm_match_stat(1,4)==2&&unc_zm_match_stat(1,6)==3);
  assert(zr_reads==oldreads);
  unc_award_join(-1);state(0,0);active=0;
  for(int n=0;n<12;++n)unc_award_frame();
  assert(!strcmp(zr_text,"0,7,0,9,0,0,0,3,2,0,0")&&!strcmp(zr_who,"0")&&!strcmp(zr_kind,"earned"));
  assert(!strcmp(best_lines[1],"9,0,0,2,0,3,0,0,0,0,0,0"));
  int saved=note_writes,updates=zr_updates;
  for(int n=0;n<360;++n){clock_ms+=16;unc_award_frame();}
  assert(zr_updates==updates);
  cell(stable_set,"PlayerStatsList.kills.StatValue",1)->value=51;zr_retail=1;
  clock_ms+=1001;unc_award_frame();assert(!strcmp(zr_kind,"earned"));
  slot_now=1;unc_award_frame();assert(!strcmp(zr_kind,"earned"));
  memset(cells[0],0,sizeof cells[0]);slot_now=0;unc_award_frame();
  assert(!strcmp(zr_kind,"stock")&&!strcmp(zr_text,"0,0,0,51,0,0,0,0,0,0,0"));
  assert(!cell(normal_set,"PlayerStatsList.kills.StatValue",0));
  active=1;state(0,10);unc_award_join(1);receive("T unczm 3 5");clock_ms+=300;unc_award_frame();
  assert(!unc_zm_match_stat(1,1));unc_award_join(-1);active=0;state(0,0);unc_award_frame();
  assert(note_writes==saved&&!strcmp(zr_kind,"stock"));
  zr_retail=0;clock_ms+=1001;unc_award_frame();assert(!*zr_kind&&!*zr_text);
  session_modes=2;unc_award_frame();assert(!*zr_who);
  puts("PASS: UI2 Zombies career, no-source clearing, legacy numbered-only events, no double count, eligible filtered best, PIN gate");
 }

 return 0;
}
