/* Search shares the normal list and rendezvous; it never replaces the browser. */
extern int mm_map_available(const char*);
extern const U32 pc_schema_crc,pc_schema_cold_crc;
static U32 mm_search_seen,mm_cancel_seen,mm_clear_seen,mm_search_started;
static int mm_searching,mm_list_complete;
static MMPlaylist mm_search_pool;
static char mm_search_rev[17],mm_zmap[33],mm_zmode[17],mm_zloc[25],mm_zgroup[25];
/* F87: the index can be behind: a lobby can have filled since its last heartbeat, or its host gone. So a pick is only
   announced ("joining", which the menu shows as CONNECTING) once its host has taken us: its lobby's party accepted
   the join, or its match's getinfo showed a free slot. A full, refusing or silent host is skipped for the next
   fullest one; after MM_TRIES picks, MM_BUDGET_MS of checking, or with none left, the search hosts as before.
   Matchmaking is meant to be seamless: the menu keeps showing the same search text throughout and never names a
   lobby or a skip. ub_mm_checked (support log only) lists each pick and why it was skipped. */
#define MM_TRIES CAP
#define MM_CHECK_MS 16000u
#define MM_BUDGET_MS 30000u
extern int dc_join_accepted(void),dc_last_failure(void);
static char mm_tried[MM_TRIES][7],mm_checked[192];
static U32 mm_tried_n,mm_check_at,mm_first_pick_at;      /* mm_check_at, mm_checking and mm_relay_asked are also named in unc.c, above the lobby retry (F145) */
static int mm_checking;
static int mm_was_tried(const char*id){for(U32 i=0;i<mm_tried_n;++i)if(eq(mm_tried[i],id))return 1;return 0;}
static void mm_note_check(const char*id,const char*why){
 char*p=mm_checked;while(*p)++p;
 if((U32)(p-mm_checked)+len(id)+len(why)+3>=sizeof(mm_checked))return;
 if(p!=mm_checked)*p++=' ';p=text(p,id);p=text(p,"=");text(p,why);Dvar_SetFromStringByName("ub_mm_checked",mm_checked);
}
static int contains(const char*csv,const char*word){U32 n=len(word);while(*csv){const char*end=csv;while(*end&&*end!=',')++end;if((U32)(end-csv)==n){U32 i=0;while(i<n&&csv[i]==word[i])++i;if(i==n)return 1;}csv=*end?end+1:end;}return 0;}
static int mm_matches_search(const Row*r){
 if(r->lock||r->players>=r->max||!r->max||(!eq(r->state,"match")&&!eq(r->state,"lobby")))return 0;
 /* As PC: no modded sessions, and only a netfield checksum this game can play (a match join refuses any other). */
 if(*r->mod||r->modded||(r->netfieldchk!=pc_schema_crc&&r->netfieldchk!=pc_schema_cold_crc))return 0;
 if(eq(mm_search_pool.id,"zm"))return eq(r->mm,"zm")&&eq(r->map,mm_zmap)&&eq(r->mode,mm_zmode)&&eq(r->zmloc,mm_zloc)&&eq(r->zmgroup,mm_zgroup);
 /* PC excludes Zombies from MP even if a listing's outer mode is wrong. */
 if((r->map[0]=='z'&&r->map[1]=='m'&&r->map[2]=='_')||r->mode[0]=='z')return 0;
 return *r->mm&&(mm_legacy(r->mm)||mm_catalog_find(&mm_catalog,r->mm,""))&&contains(mm_search_pool.modes,r->mode);
}
/* This table lives only while we choose a result from one completed listing.
   At most CAP rows occupy the 2*CAP slots. Always compare the full map name. */
static int mm_search_map(const char *map, int row, unsigned short *slots){
 U32 hash = 2166136261u;
 for (const char *c = map; *c; ++c) hash = (hash ^ (U8)*c) * 16777619u;
 U32 pos = hash % (2 * CAP);
 while (slots[pos]){
  unsigned short entry = slots[pos];
  if (eq(map, rows[(entry & 0x7fff) - 1].map)) return (entry & 0x8000) != 0;
  pos = (pos + 1) % (2 * CAP);
 }
 int available = mm_map_available(map);
 if (row >= 0) slots[pos] = (unsigned short)(row + 1) | (available ? 0x8000 : 0);
 return available;
}
extern void pc_log_write(void);
/* Pending does not reach the UI until acceptance. The index can be
   republished during rendezvous, so snapshot by value alongside the ID. */
static char mm_pick_plat[16];
static void mm_badge_reset(void){
 mm_pick_plat[0]=0;
 set_text_changed("ub_mm_host_plat","");
}
static void mm_badge_pick(const char *plat){
 mm_badge_reset();
 if(eq(plat,"ps3")||eq(plat,"xbox")||eq(plat,"x360")||eq(plat,"wiiu")||eq(plat,"android")||
    eq(plat,"apk")||eq(plat,"ios")||eq(plat,"pc")||eq(plat,"mac")||eq(plat,"macos")||
    eq(plat,"linux")||eq(plat,"lin")||eq(plat,"vita")||eq(plat,"lhh")||eq(plat,"switch")||eq(plat,"nx2"))
  copy(mm_pick_plat,plat,sizeof(mm_pick_plat));
}
static void mm_search_error(const char*s){mm_badge_reset();mm_searching=0;operation=0;Dvar_SetFromStringByName("ub_mm_action","error");Dvar_SetFromStringByName("ub_mm_search_status",s);pc_log_write();}
/* PC orders by measured ping, then population, then original token.
   ping_begin clears the rows on the fresh search list, so reuse the
   browser's immediately preceding successful probes only when the ID
   and route still match. No added probes and no delay before selection. */
typedef struct {U32 ip;unsigned short port,ms;char id[7];} RecentPing;
static RecentPing mm_pings[CAP];
static U32 mm_pings_count;
static void mm_keep_pings(void){
 U32 now=Sys_Milliseconds();
 mm_pings_count=0;
 for(U32 i=0;i<count;++i){
  const Row *r=rows+i;
  if(r->ping_stage!=3||now-r->probe_at>15000||r->ping<0||r->ping>4000)continue;
  RecentPing *p=mm_pings+mm_pings_count++;
  copy(p->id,r->id,7);p->ip=r->ip;p->port=r->port;p->ms=(unsigned short)r->ping;
 }
}
static U32 mm_latency(const Row *r){
 if(r->ping>=0)return (U32)r->ping;
 for(U32 i=0;i<mm_pings_count;++i){
  const RecentPing *p=mm_pings+i;
  if(p->ip==r->ip&&p->port==r->port&&eq(p->id,r->id))return p->ms;
 }
 return ~0u;
}
static int mm_prefer(const Row *a,const Row *b){
 U32 p=mm_latency(a),q=mm_latency(b);
 return p!=q?p<q:a->players>b->players;
}
/* N parsed, B full/private/modded, C unsupported or missing schema, E
   playlist-compatible and untried, M missing-map probes, pick or fallback.
   Only counters, no IDs or network addresses. */
static void mm_summary(U32 eligible,U32 blocked,U32 schema,U32 unavailable,int pick){
 char b[96];char*p=text(b,pick?"pick N":"fallback N");
 p=decimal(p,count);p=decimal(text(p," B"),blocked);p=decimal(text(p," C"),schema);
 p=decimal(text(p," E"),eligible);decimal(text(p," M"),unavailable);
 Dvar_SetFromStringByName("ub_mm_diag",b);
}

static void mm_search_begin(void){
 mm_badge_reset();
 /* A list refresh still running (the browser starts one) is taken over: the search sends its own fresh request. */
 if(active||connecting||resolving||(operation&&operation!=1)||mm_join_wait){mm_search_error("Wait for the current request or leave the current session.");return;}
 const char*id=get("ub_mm_selected"),*rev=get("ub_mm_selected_revision");
 if(eq(id,"zm")&&(session_modes&16)){
  MMPlaylist z={0};copy(z.id,"zm",16);copy(z.name,"Zombies",64);mm_search_pool=z;mm_search_rev[0]=0;
  copy(mm_zmap,get("ui_mapname"),33);copy(mm_zmode,get("ui_gametype"),17);copy(mm_zloc,get("ui_zm_mapstartlocation"),25);copy(mm_zgroup,get("ui_zm_gamemodegroup"),25);
  if(!*mm_zmap||!*mm_zmode||!*mm_zloc||!*mm_zgroup){mm_search_error("Choose a Zombies map, location and game mode first.");return;}
 }else {
  const MMPlaylist*p=mm_catalog_find(&mm_catalog,id,rev);if(!p||!*rev||!mm_revision(rev)){mm_search_error("Playlist changed; reopen Find Game and select it again.");return;}
  mm_search_pool=*p;copy(mm_search_rev,rev,17);
 }
 if(!ix_ip||!pc_socket_open()){mm_search_error("UNC is not ready; wait for the server list and retry.");return;}
 mm_keep_pings();
 Dvar_SetFromStringByName("ub_mm_diag","request");
 mm_searching=1;mm_list_complete=0;mm_search_started=Sys_Milliseconds();mm_tried_n=0;mm_checking=0;mm_relay_asked=0;mm_checked[0]=0;Dvar_SetFromStringByName("ub_mm_checked","");
 mask=pages=total=0;operation=1;started=mm_search_started;tries=0;setnum("ub_pb_scan_errors",0);send_request();
 Dvar_SetFromStringByName("ub_mm_action","searching");Dvar_SetFromStringByName("ub_mm_search_status","Searching for an available matchmaking lobby or match...");
}
static void mm_search_tick(void){
 U32 clear=value("ub_mm_clear");if(clear!=mm_clear_seen){mm_clear_seen=clear;mm_badge_reset();unc_mm_clear();}
 U32 cancel=value("ub_mm_cancel");if(cancel!=mm_cancel_seen){mm_cancel_seen=cancel;mm_badge_reset();if(mm_searching){mm_searching=0;operation=0;}
  if(mm_checking){mm_checking=0;operation=0;connecting=0;dc_join_ui_cancel();forget_follow();}mm_join_wait=0;       /* F145: and the lobby retry it armed */Dvar_SetFromStringByName("ub_mm_action","cancelled");}
 U32 request=value("ub_mm_search");if(request!=mm_search_seen){mm_search_seen=request;mm_search_begin();}
 if(mm_checking){
  U32 now=Sys_Milliseconds();const char*id=mm_tried[mm_tried_n-1];
  int ui=dc_join_ui_state();   /* F131: asked first. Asking is what notices that the lobby's party took us (direct.c: it runs the party's tick), and from then on it reads "nothing pending". Asked after dc_join_accepted, as it was, the frame a lobby join completed in read "not accepted" and "not pending": the lobby was written off as no_answer and the search went on to another host, or hosted its own lobby and left the one it had just joined. A join to a running match was not affected. */
  if(dc_join_accepted()){mm_checking=0;
   set_text_changed("ub_mm_host_plat",eq(id,selected)?mm_pick_plat:"");mm_pick_plat[0]=0;
   mm_note_check(id,"joined");Dvar_SetFromStringByName("ub_mm_action","joining");pc_log_write();return;}
  /* Still on its way: the rendezvous, the playlist check, the address lookup, getinfo or the party handshake. */
  int pending=operation==2||mm_join_wait||ui!=0;
  if(pending&&now-mm_check_at<MM_CHECK_MS)return;
  /* F145: a lobby join arms the lobby retry (matchmaking.inc: a fresh rendezvous on the other route, the Windows client's relay
     fallback). A direct join that died unanswered is therefore not the pick's end: the retry's first join is waited for (asked for at
     once, follow_tick, with its own MM_CHECK_MS). F87 to F144 wrote the pick off here, hosted, and the retry then joined the lobby
     behind the menu (the owner, 2026-12-06: the join sound and the match, no lobby). A full or refusing host is skipped at once. */
  if(!pending&&!mm_relay_asked&&following&&follow_retry&&eq(follow_id,id)&&dc_last_failure()!=1&&dc_last_failure()!=3&&now-mm_check_at<MM_CHECK_MS)return;
  if(pending){operation=0;mm_join_wait=0;connecting=0;dc_join_ui_cancel();}
  mm_checking=0;mm_badge_reset();int why=pending?2:dc_last_failure();
  forget_follow();                                    /* F145: written off: nothing of this pick is left to join later */
  mm_note_check(id,why==1?"full":why==3?"refused":"no_answer");
  /* Speed first: past the budget, host instead of trying another. Otherwise pick again from the same completed
     listing, without the hosts already tried. */
  if(now-mm_first_pick_at>=MM_BUDGET_MS)mm_tried_n=MM_TRIES;
  mm_searching=1;mm_list_complete=1;mm_search_started=now;setnum("ub_pb_scan_errors",0);return;
 }
 if(!mm_searching)return;
 if(Sys_Milliseconds()-mm_search_started>20000){mm_search_error("Search timed out. Go back and retry.");return;}
 if(operation)return;
 if(!mm_list_complete||value("ub_pb_scan_errors")){mm_search_error("Search did not complete. No lobby was created.");return;}
 unsigned short checked_maps[2*CAP]={0};
 int best=-1;
 U32 eligible=0,blocked=0,schema=0,unavailable=0;
 for(U32 i=0;i<count;++i){
  const Row *row=rows+i;
  if(row->lock||row->players>=row->max||*row->mod||row->modded){++blocked;continue;}
  if(row->netfieldchk!=pc_schema_crc&&row->netfieldchk!=pc_schema_cold_crc){++schema;continue;}
  if(!mm_matches_search(row)||mm_was_tried(row->id)||mm_tried_n>=MM_TRIES)continue;
  ++eligible;
  if(best>=0&&!mm_prefer(row,rows+best))continue;
  if(!eq(mm_search_pool.id,"zm")&&!eq(row->state,"lobby")&&!mm_search_map(row->map,(int)i,checked_maps)){++unavailable;continue;}
  best=(int)i;
 }
 mm_summary(eligible,blocked,schema,unavailable,best>=0);
 mm_searching=0;
 if(best>=0){
  mm_badge_pick(rows[best].plat);
  copy(selected,rows[best].id,sizeof(selected));join_row=best;join_epoch=epoch;join_pin[0]=0;relay=0;operation=2;started=Sys_Milliseconds();tries=0;
  join_ticket=value("ub_pb_join_request")+1;setnum("ub_pb_join_request",join_ticket);last_join=join_ticket;send_request();
  mm_check_at=Sys_Milliseconds();if(!mm_tried_n)mm_first_pick_at=mm_check_at;
  copy(mm_tried[mm_tried_n++],rows[best].id,7);mm_checking=1;mm_relay_asked=0;status("UNC: arranging matchmaking connection...");return;
 }
 if(!eq(mm_search_pool.id,"zm")){
  char map[64]={0},mode[64];const char*s=mm_search_pool.maps;
  while(*s){int n=0;while(*s&&*s!=','&&n<63)map[n++]=*s++;map[n]=0;if(*s)++s;if(mm_search_map(map,-1,checked_maps))break;map[0]=0;}
  if(!map[0]){mm_search_error("Cannot host: no installed maps in this playlist.");return;}
  U32 i=0;while(mm_search_pool.modes[i]&&mm_search_pool.modes[i]!=','&&i<63){mode[i]=mm_search_pool.modes[i];++i;}mode[i]=0;
  Dvar_SetFromStringByName("ui_mapname",map);Dvar_SetFromStringByName("ui_gametype",mode);
 }
 mm_badge_reset();mm_set_session(&mm_search_pool,mm_search_rev);
 if(!eq(mm_search_pool.id,"zm")){
  extern void unc_profile_follow_policy(void);
  extern int unc_profile_slot(void);
  mm_host_selected=1;
  unc_profile_follow_policy();
  if(unc_profile_slot()==1){
   unc_mm_clear();mm_search_error("Could not switch to the earned profile. Reopen Find Game and retry.");return;
  }
 }
 Dvar_SetFromStringByName("ub_unc_host_pin","");Dvar_SetFromStringByName("ub_mm_action","host");
}
