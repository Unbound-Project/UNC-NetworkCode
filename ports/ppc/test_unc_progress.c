/* Host test of unc_progress.c (F121). The game's routines are stand-ins: the earned stats are a few named numbers, the
   rank table is 1000 XP a rank with a top of 9500 and three Prestiges, and the profile is whatever the test says is
   mounted. The linked PowerPC is run by verify_progress.py, not here. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "unc_progress.c"

static U8 normal_set[8],stable_set[8],someone_else[8];
static int slot=-1,owner=0,main_thread=1,hosting,game_unlocked=1,game_free=1,game_asks;
static U32 xp,plevel,rank_stat=7,minxp=7,maxxp=7,clock_ms=1000,tokens[20];
static int purchased_resets,challenge_resets,warning_resets,items_valid=40;
static char level_dvar[16]="?",prestige_dvar[16]="?",xp_dvar[16]="?",ok_dvar[16]="?",request_dvar[8],config[512];
static int config_index,config_sets;
volatile U32 active,session_modes=2;U32 unc_native_userinfo_modified;volatile U8 client_ui[4*0x464];
static U8 sv_clients[18*0x4e100];U8*host_clients=sv_clients;
U8 native_rank_table[0xc08];
U8*unc_profile_stats(int which){return slot<0?0:which==0?normal_set:which==2?stable_set:0;}
static int local_slot=6,gun_xp,feature_level=3,locked_resets;
static char cac_dvar[8];
const U8*unc_profile_earned(void){return (session_modes&(ONLINE|ZOMBIES))||slot<0?0:normal_set;}
int unc_effective_unlock(void){return slot==UNLOCK_ALL;}
int unc_item_xp(const U8*stats,int item){assert(stats==normal_set&&item==13);return gun_xp;}
void unc_reset_locked_classes(void){++locked_resets;}
int saved_attachment_locked(int c,int item,int attachment){assert(c>=0&&item==13&&attachment==2);return 7;}
int saved_attachment_buffer(const U8*stats,int item,int attachment,int prestige,int rank){
 assert(stats&&item==13&&attachment==2&&prestige==1&&rank==8);return 8;
}
int native_attachment_count(int item){assert(item==13);return 4;}
int native_attachment_xp(int item,int n){assert(item==13&&n>0&&n<4);return n==1?0:n*25;}
int native_local_slot(int c){return c==local_slot;}
int native_item_from_ref(const char*s){assert(!strcmp(s,"feature_cac"));return 3;}
int native_item_unlock_level(int item){assert(item==3);return feature_level;}
const U8*native_gun_row(int item,int xp_limit){
 static const U8 row[]={0xab,0xcd,0,0,0,0,13,0};
 assert(xp_limit==0x7fffffff&&(item==13||item==14||item==15));
 return item==14?0:row;
}
int unc_profile_owner(void){return slot<0?-1:owner;}
int unc_profile_slot(void){return slot;}
const char*unc_profile_slot_status(void){return "profile=earned pref=0 switches=0 resets=0";}
int unc_link_session(void){return !(session_modes&4)&&((session_modes&2)||((session_modes&15)==8&&active));}
static int penthouse;int unc_achievement(const char*id,int to){assert(!strcmp(id,"MP_MISC_2")&&to==-1);++penthouse;return 1;}
int Sys_IsMainThread(void){return main_thread;}
int host_enabled(void){return hosting;}
U32 Sys_Milliseconds(void){return clock_ms;}
static char playlist_dvar[32];
void*Dvar_FindVar(const char*n){if(!strcmp(n,"net_matchmaking_playlist"))return playlist_dvar;assert(!strcmp(n,"ub_unc_prestige_do"));return request_dvar;}
const char*mm_dvar_text(const void*d){return (const char*)d;}
static char ranks_dvar[200]="?",lock_dvar[8]="?",owner_dvar[8]="?";
void Dvar_SetFromStringByName(const char*n,const char*v){
 char*t=!strcmp(n,"ub_unc_cac_lock")?cac_dvar:!strcmp(n,"ub_unc_level")?level_dvar:!strcmp(n,"ub_unc_prestige")?prestige_dvar:!strcmp(n,"ub_unc_xp")?xp_dvar:!strcmp(n,"ub_unc_prestige_ok")?ok_dvar:!strcmp(n,"ub_unc_prestige_do")?request_dvar:!strcmp(n,"ub_unc_ranks")?ranks_dvar:!strcmp(n,"ub_unc_owner")?owner_dvar:!strcmp(n,"ub_unc_mm_lock")?lock_dvar:0;
 assert(t);strcpy(t,v);
}
int native_all_unlocked(void){++game_asks;return game_unlocked;}
int native_all_free(void){++game_asks;return game_free;}
static U32*field(const char*name){return !strcmp(name,"RANKXP")?&xp:!strcmp(name,"PLEVEL")?&plevel:!strcmp(name,"RANK")?&rank_stat:!strcmp(name,"MINXP")?&minxp:!strcmp(name,"MAXXP")?&maxxp:0;}
int native_get_player_stat(int n,const char**p,const U8*s){assert(n==3&&s==normal_set&&!strcmp(p[0],"PlayerStatsList")&&!strcmp(p[2],"StatValue"));return (int)*field(p[1]);}
int native_set_player_stat(int c,int n,const char**p,U8*s,U32 v){assert(c==owner&&n==3&&s==normal_set);*field(p[1])=v;return 1;}
int native_rank_for_xp(int x){return x>=9000?9:x/1000;}
int native_max_xp(void){return 9500;}
int native_max_prestige(void){return 4;}                              /* Prestige 0..3: the last one is 3 */
int native_max_xp_for_rank(int r){return r*1000+1000;}
int native_item_valid(int item){return item<items_valid&&item!=7;}
int native_set_item_purchased(int c,int item,int on){assert(c==owner&&!on&&item!=7&&item<items_valid);++purchased_resets;return 1;}
int native_unlock_path(void*state,int s){*(int*)state=s;return s!=5;}
int native_ddl_set_uint(void*state,U32 v,U8*set){assert(set==normal_set);tokens[*(int*)state]=v;return 1;}
void native_prestige_reset_challenges(int c){assert(c==owner);++challenge_resets;}
void native_clear_class_warning(int c){assert(c==owner);++warning_resets;}
void native_sv_set(int index,const char*text){config_index=index;strcpy(config,text);++config_sets;}
const char*native_va(const char*f,...){static char b[512];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);return b;}
const char*native_info_value(const char*info,const char*key){
 static char out[64];char pat[32];snprintf(pat,sizeof pat,"\\%s\\",key);const char*at=strstr(info,pat);out[0]=0;
 if(at){at+=strlen(pat);size_t n=strcspn(at,"\\");if(n<sizeof out){memcpy(out,at,n);out[n]=0;}}
 return out;
}
static char cl_strings[0x200][96],big_info[0x400];
const char*native_cl_config_string(int i){assert(i>=0&&i<0x200);return cl_strings[i];}
char*native_info_big(int bits){assert(bits==8);strcpy(big_info,"\\sv_cheats\\0");return big_info;}
void native_info_set_big(char*s,const char*k,const char*v){assert(s==big_info);strcat(s,"\\");strcat(s,k);strcat(s,"\\");strcat(s,v);}
volatile U32 native_sv_cmd_args[0x60];static const char*sv_words[4];static int responses;
void native_sv_argv(int i,char*out,int n){assert(n==0x400&&i>=0&&i<4);strcpy(out,sv_words[i]?sv_words[i]:"");}
void native_sv_get_configstring(int i,char*out,int n){assert(n==0x400);strcpy(out,i==0x80a+5?"team_marinesopfor":i==0x80a+6?"changeclass":"");}
void saved_menu_response(void*e){assert(e==(void*)sv_clients);++responses;}
static int kicks,kicked;void saved_kick_player(void*party,int member,const char*reason){assert(party==(void*)sv_clients&&!strcmp(reason,"EXE_PLAYERKICKED"));kicked=member;++kicks;}   /* F133 */
static void tick(void){clock_ms+=1000;unc_progress_frame();}
static void match(int on){*(volatile U32*)(client_ui+8)=on?10:0;}
static void userinfo(int client,const char*text){strcpy((char*)sv_clients+client*0x4e100+0x730,text);}

int main(void){
 native_rank_table[0xc04]=1;
 /* ---- item locks: whose stats are being judged ---- */
 assert(unc_unlocked_for_buffer(normal_set)==1&&unc_free_for_buffer(normal_set)==1&&unc_free_for_controller(0)==1&&unc_local_all_unlocked()==1&&unc_local_all_free()==1&&game_asks==5);
 game_asks=0;slot=0;                                                   /* the earned profile is mounted: the game's rules for its own stats */
 assert(unc_unlocked_for_buffer(normal_set)==0&&unc_unlocked_for_buffer(stable_set)==0&&unc_free_for_buffer(normal_set)==0&&unc_free_for_controller(0)==0&&
        unc_local_all_unlocked()==0&&unc_local_all_free()==0&&!game_asks);
 /* anyone else's stats, another controller, no buffer: the game's answer, as before */
 assert(unc_unlocked_for_buffer(someone_else)==1&&unc_free_for_buffer(someone_else)==1&&unc_free_for_controller(1)==1&&unc_unlocked_for_buffer(0)==1&&game_asks==4);
 game_unlocked=game_free=0;assert(unc_unlocked_for_buffer(someone_else)==0&&unc_free_for_controller(2)==0);game_unlocked=game_free=1;
 slot=1;game_asks=0;                                                   /* the unlock-all profile: everything open, without asking the game */
 assert(unc_unlocked_for_buffer(normal_set)==1&&unc_free_for_buffer(normal_set)==1&&unc_free_for_controller(0)==1&&unc_local_all_unlocked()==1&&unc_local_all_free()==1&&!game_asks);
 game_unlocked=game_free=0;assert(unc_local_all_unlocked()==1&&unc_unlocked_for_buffer(someone_else)==0);game_unlocked=game_free=1;
 slot=0;session_modes=2|16;game_asks=0;                                /* Zombies: the game's answer */
 assert(unc_unlocked_for_buffer(normal_set)==1&&unc_local_all_free()==1&&game_asks==2);
 session_modes=2;

 /* F148 both attachment paths use the normal local XP, even while validating the stable set. */
 assert(unc_gun_cap(13)==0xabcd&&!unc_gun_cap(14)&&!unc_gun_cap(15));
 assert(!unc_gun_cap(-2)&&!unc_gun_cap(256)&&!unc_gun_cap(7));
 gun_xp=49;assert(unc_attachment_locked(0,13,2)&&unc_attachment_buffer(stable_set,13,2,1,8));
 assert(!unc_attachment_locked(0,13,0)&&!unc_attachment_locked(0,13,1));
 assert(unc_attachment_locked(0,13,4)&&unc_attachment_locked(0,-1,2)&&unc_attachment_locked(0,13,-1));
 gun_xp=50;assert(!unc_attachment_locked(0,13,2)&&!unc_attachment_buffer(stable_set,13,2,1,8));
 gun_xp=0;slot=1;assert(!unc_attachment_locked(0,13,2)&&!unc_attachment_buffer(stable_set,13,2,1,8));
 assert(unc_attachment_locked(1,13,2)==7&&unc_attachment_buffer(someone_else,13,2,1,8)==8);
 slot=0;session_modes=2|16;assert(unc_attachment_locked(0,13,2)==7);
 session_modes=2|4;assert(unc_attachment_buffer(normal_set,13,2,1,8)==8);session_modes=2;
 puts("PASS: F148 validates weapon caps, attachment XP boundaries, host sandbox and foreign ownership");
 /* ---- the numbers for the menu ---- */
 slot=-1;tick();
 assert(!level_dvar[0]&&!prestige_dvar[0]&&!xp_dvar[0]&&!ok_dvar[0]);  /* no earned profile: empty */
 slot=0;xp=0;rank_stat=54;plevel=1;tick();
 assert(!strcmp(level_dvar,"55")&&!strcmp(unc_rank_token(),"ur1.55.1"));
 rank_stat=55;tick();assert(!strcmp(level_dvar,"1"));
 rank_stat=7;xp=3150;tick();assert(!strcmp(cac_dvar,"5"));
 feature_level=9;assert(unc_class_editor_lock()==10);feature_level=3;
 assert(!strcmp(level_dvar,"4")&&!strcmp(prestige_dvar,"1")&&!strcmp(xp_dvar,"3150")&&!strcmp(ok_dvar,"0"));
 strcpy(level_dvar,"kept");tick();assert(!strcmp(level_dvar,"kept"));   /* set only when a number changes */
 xp=4000;match(1);tick();assert(!strcmp(xp_dvar,"4000")&&!strcmp(level_dvar,"5"));match(0);tick();assert(!strcmp(xp_dvar,"4000")&&!strcmp(level_dvar,"5"));   /* F123: during a match too (the scoreboard's own row) */
 slot=1;tick();assert(!strcmp(level_dvar,"5")&&!strcmp(xp_dvar,"4000")&&!strcmp(cac_dvar,"0"));
 slot=0;main_thread=0;xp=5000;tick();assert(!strcmp(xp_dvar,"4000"));main_thread=1;tick();assert(!strcmp(xp_dvar,"5000"));
 native_rank_table[0xc04]=0;tick();assert(!strcmp(level_dvar,"0"));native_rank_table[0xc04]=1;tick();assert(!strcmp(level_dvar,"6"));

 /* ---- Prestige ---- */
 strcpy(request_dvar,"1");tick();
 assert(!strcmp(request_dvar,"0")&&plevel==1&&xp==5000&&!prestiges);                              /* not at the top XP: refused, and the request is cleared */
 xp=9500;tick();assert(!strcmp(ok_dvar,"1"));
 strcpy(request_dvar,"1");active=1;tick();assert(plevel==1&&!strcmp(request_dvar,"0"));active=0;   /* not while a join is in progress */
 strcpy(request_dvar,"1");hosting=1;tick();assert(plevel==1);hosting=0;
 strcpy(request_dvar,"1");match(1);tick();assert(plevel==1&&!strcmp(request_dvar,"0"));match(0);
 tick();assert(plevel==1);strcpy(request_dvar,"1");owner=2;
 for(int i=0;i<20;++i)tokens[i]=9;unc_native_userinfo_modified=0;
 tick();
 assert(!penthouse&&locked_resets==1);owner=0;                                              /* this Prestige was the second: no achievement */
 assert(plevel==2&&xp==0&&rank_stat==0&&minxp==0&&maxxp==1000&&prestiges==1&&purchased_resets==39&&challenge_resets==1&&warning_resets==1&&(unc_native_userinfo_modified&2));
 for(int i=0;i<20;++i)assert(tokens[i]==(i==5?9u:0u));
 assert(!strcmp(request_dvar,"0")&&!strcmp(level_dvar,"1")&&!strcmp(prestige_dvar,"2")&&!strcmp(xp_dvar,"0")&&!strcmp(ok_dvar,"0"));
 xp=9500;plevel=3;tick();strcpy(request_dvar,"1");tick();assert(plevel==3&&!strcmp(ok_dvar,"0")&&prestiges==1);   /* the last Prestige: no more */
 plevel=1;slot=1;strcpy(request_dvar,"1");tick();assert(plevel==1&&!strcmp(request_dvar,"0")&&!strcmp(ok_dvar,"0"));slot=0;
 tick();assert(plevel==1);plevel=0;strcpy(request_dvar,"1");tick();assert(plevel==1&&penthouse==1&&locked_resets==2);

 /* ---- the rank others see ---- */
 xp=3150;plevel=2;
 assert(!strcmp(unc_rank_token(),"ur1.4.2"));
 xp=9500;plevel=11;assert(!strcmp(unc_rank_token(),"ur1.10.11"));
 plevel=12;assert(!unc_rank_token());plevel=0;
 slot=1;assert(!strcmp(unc_rank_token(),"ur1.10.0"));slot=-1;assert(!unc_rank_token());slot=0;
 session_modes=2|16;assert(!unc_rank_token());session_modes=2|4;assert(!unc_rank_token());session_modes=8;assert(!unc_rank_token());session_modes=2;
 native_rank_table[0xc04]=0;assert(!unc_rank_token());native_rank_table[0xc04]=1;
 unc_native_userinfo_modified=0;unc_rank_changed();assert(unc_native_userinfo_modified==2);
 /* a host: the token of a player's userinfo goes into the player's info config string as a sixth field */
 userinfo(3,"\\name\\Tester\\uncRank\\ur1.37.4\\rate\\25000");
 unc_sv_set_player_info(0x143+3,"1100001deadbeef 0a0b0c0d 1 2 0");
 assert(config_index==0x143+3&&!strcmp(config,"1100001deadbeef 0a0b0c0d 1 2 0 ur1.37.4"));
 {static const char*const bad[]={"\\name\\X","\\uncRank\\ur1.0.0","\\uncRank\\ur1.56.0","\\uncRank\\ur1.5.12","\\uncRank\\ur2.5.1","\\uncRank\\ur1.5","\\uncRank\\ur1.5.1x","\\uncRank\\ur1..1","\\uncRank\\ur1.5.","\\uncRank\\ur1.0005.1"};
  for(unsigned i=0;i<sizeof bad/sizeof*bad;++i){userinfo(4,bad[i]);unc_sv_set_player_info(0x143+4,"abc 1 2 3 0");assert(!strcmp(config,"abc 1 2 3 0"));}}
 userinfo(4,"\\uncRank\\ur1.55.11");unc_sv_set_player_info(0x143+4,"abc 1 2 3 0");assert(!strcmp(config,"abc 1 2 3 0 ur1.55.11"));
 /* A nonzero local listen-server slot uses earned stats even if its userinfo is stale. */
 hosting=1;slot=1;userinfo(local_slot,"\\uncRank\\ur1.5.1");
 unc_sv_set_player_info(0x143+local_slot,"abc 1 2 3 0");assert(!strcmp(config,"abc 1 2 3 0 ur1.10.0"));
 hosting=0;slot=0;
 /* not for another config string's index, not in Zombies or an online session */
 unc_sv_set_player_info(0x143+18,"x");assert(!strcmp(config,"x"));unc_sv_set_player_info(0x142,"y");assert(!strcmp(config,"y"));
 session_modes=2|16;unc_sv_set_player_info(0x143+4,"z 0");assert(!strcmp(config,"z 0"));session_modes=2|4;unc_sv_set_player_info(0x143+4,"w 0");assert(!strcmp(config,"w 0"));session_modes=2;
 assert(strstr(unc_progress_status(),"profile=earned pref=0 switches=0 resets=0 level=")&&strstr(unc_progress_status()," prestiges=2 ")&&strstr(unc_progress_status()," forwarded=3 locks=0/0"));
 puts("PASS: what UNC's profile means to the game (F121): item locks for the local player's own stats only, Prestige in the menus at the top XP, the menu's numbers, the rank token and its place in a host's player info");
 /* ---- F123: what a match shows ---- */
 slot=0;xp=3150;plevel=2;
 strcpy(cl_strings[0x143+0],"1100001deadbeef 0a0b0c0d 1 2 0 ur1.37.4");strcpy(cl_strings[0x143+2],"abc 1 2 3 0");strcpy(cl_strings[0x143+5],"abc  1 2 3 0   ur1.1.0");
 strcpy(cl_strings[0x143+6],"abc 1 2 3 0 ur1.56.0");strcpy(cl_strings[0x143+7],"abc 1 2 3 ur1.9.1");strcpy(cl_strings[0x143+8],"abc 1 2 3 0 ur1.9.1 x");strcpy(cl_strings[0x143+17],"f 1 2 3 0 ur1.55.11");
 strcpy(cl_strings[1],"\\g_gametype\\tdm\\uncMM\\1");
 tick();assert(!strcmp(ranks_dvar,"?")&&!strcmp(lock_dvar,"0"));                                   /* not in a match: nothing for the scoreboard, no lock */
 match(1);tick();assert(!strcmp(ranks_dvar,"?")&&!strcmp(lock_dvar,"0"));                           /* a match that is not a UNC one */
 active=1;tick();assert(!strcmp(ranks_dvar,"u;0=37.4;5=1.0;17=55.11;")&&!strcmp(lock_dvar,"1"));
 /* F126: a match joined directly (Private alone, the join active) is a UNC session too: the ranks stay and the token is sent; without the join it is not */
 session_modes=8;tick();assert(!strcmp(ranks_dvar,"u;0=37.4;5=1.0;17=55.11;")&&!strcmp(unc_rank_token(),"ur1.4.2"));active=0;assert(!unc_rank_token());active=1;
 session_modes=8|4;assert(!unc_rank_token());session_modes=2;tick();
    /* the valid sixth fields, by client; the host's lock */
 xp=4200;tick();assert(!strcmp(level_dvar,"5")&&!strcmp(owner_dvar,"0"));owner=2;tick();assert(!strcmp(owner_dvar,"2"));owner=0;slot=1;tick();assert(!strcmp(owner_dvar,"0"));slot=0;tick();                                                 /* a rank-up during the match reaches the menu's own number */
 strcpy(cl_strings[0x143+0],"1100001deadbeef 0a0b0c0d 1 2 0");strcpy(cl_strings[1],"\\g_gametype\\tdm\\uncMM\\0");
 tick();assert(!strcmp(ranks_dvar,"u;5=1.0;17=55.11;")&&!strcmp(lock_dvar,"0"));                    /* a player who left or has no token; a host that does not lock */
 strcpy(cl_strings[1],"\\g_gametype\\tdm");cl_strings[0x143+5][0]=0;cl_strings[0x143+17][0]=0;
 tick();assert(!strcmp(ranks_dvar,"u;")&&!strcmp(lock_dvar,"0"));                                   /* an older host: the scoreboard is still ours, with nobody known */
 strcpy(cl_strings[0x143+17],"f 1 2 3 0 ur1.55.11");strcpy(cl_strings[1],"\\uncMM\\1");
 active=0;hosting=1;tick();assert(!strcmp(ranks_dvar,"u;17=55.11;")&&!strcmp(lock_dvar,"1"));hosting=0;active=1;   /* hosting counts as a UNC match too */
 session_modes=2|16;tick();assert(!ranks_dvar[0]&&!strcmp(lock_dvar,"0"));session_modes=2|4;tick();assert(!ranks_dvar[0]);session_modes=2;   /* not Zombies, not an online session */
 tick();assert(!strcmp(ranks_dvar,"u;17=55.11;"));match(0);tick();assert(!ranks_dvar[0]&&!strcmp(lock_dvar,"0"));active=0;                    /* the match is over */
 /* a console that hosts a Multiplayer matchmaking match: the key in every game state's system info */
 strcpy(playlist_dvar,"tdm");
 assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0\\uncMM\\1"));
 session_modes=2|16;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0"));session_modes=2|4;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0"));session_modes=8;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0"));session_modes=2;
 playlist_dvar[0]=0;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0"));strcpy(playlist_dvar,"tdm");
 /* Only a UNC host adds version to both game modes and the sandbox marker to MP. */
 playlist_dvar[0]=0;hosting=1;slot=1;
 assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0\\uncVer\\1\\uncUnlock\\1"));
 session_modes=2|16;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0\\uncVer\\1"));
 session_modes=2|4;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0"));
 session_modes=2;slot=0;assert(!strcmp(unc_info_big(8),"\\sv_cheats\\0\\uncVer\\1"));
 hosting=0;strcpy(playlist_dvar,"tdm");
 /* ... and a player's team change goes no further; everything else is the game's */
 native_sv_cmd_args[0]=1;native_sv_cmd_args[0x21+1]=4;sv_words[0]="mr";sv_words[1]="7";
 sv_words[2]="5";sv_words[3]="allies";unc_menu_response(sv_clients);assert(!responses);             /* the team menu, by its precached number */
 sv_words[3]="spectator";unc_menu_response(sv_clients);sv_words[3]="autoassign";unc_menu_response(sv_clients);assert(!responses);
 sv_words[2]="6";sv_words[3]="ChangeTeam";unc_menu_response(sv_clients);assert(!responses);        /* the response "changeteam" from any menu, in any case */
 sv_words[3]="class_smg";unc_menu_response(sv_clients);assert(responses==1);                        /* class choice passes */
 sv_words[2]="40";sv_words[3]="allies";unc_menu_response(sv_clients);assert(responses==2);          /* not a precached number: the word itself is the menu */
 sv_words[2]="TEAM_MarinesOpfor";unc_menu_response(sv_clients);assert(responses==3);                /* a name reads as number 0, as in the game: menu 0x80a + 0 */
 sv_words[2]="-1";unc_menu_response(sv_clients);assert(responses==4);
 sv_words[2]="5";native_sv_cmd_args[0x21+1]=3;unc_menu_response(sv_clients);assert(responses==5);native_sv_cmd_args[0x21+1]=4;   /* a malformed command is the game's to refuse */
 playlist_dvar[0]=0;unc_menu_response(sv_clients);assert(responses==6);strcpy(playlist_dvar,"tdm");                             /* an ordinary match: the team menu works */
 session_modes=2|16;unc_menu_response(sv_clients);assert(responses==7);session_modes=2;
 unc_menu_response(sv_clients);assert(responses==7);
 /* F133: a host's kick. In a matchmaking session (Multiplayer or Zombies) it never reaches the game's routine; in an ordinary
    hosted lobby, an online session and a session that is not System Link it is the game's */
 {int k=kicks;strcpy(playlist_dvar,"tdm");session_modes=2;
  unc_kick_player(sv_clients,3,"EXE_PLAYERKICKED");assert(kicks==k);
  session_modes=2|16;unc_kick_player(sv_clients,3,"EXE_PLAYERKICKED");assert(kicks==k);
  session_modes=2|4;unc_kick_player(sv_clients,3,"EXE_PLAYERKICKED");assert(kicks==k+1&&kicked==3);
  session_modes=8;unc_kick_player(sv_clients,4,"EXE_PLAYERKICKED");assert(kicks==k+2&&kicked==4);
  session_modes=2;playlist_dvar[0]=0;unc_kick_player(sv_clients,5,"EXE_PLAYERKICKED");assert(kicks==k+3&&kicked==5);
  strcpy(playlist_dvar,"tdm");assert(strstr(unc_progress_status()," kicks=2"));}
 assert(strstr(unc_progress_status()," forwarded=3 locks=1/5 kicks=2"));
 puts("PASS: what a match shows (F123): the scoreboard's levels by client from the sixth field of each player's info, the host's team lock read from the system info, and on a host the key in every game state and a team change dropped");
 return 0;
}
