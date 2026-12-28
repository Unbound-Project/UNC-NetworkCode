#include "unc_badges.h"
/* Main-thread catalog and authoritative join gate. Included by unc.c.
 * The menu cache is independent of the frozen session snapshot. */
static MMCatalog mm_catalog;
static MMPlaylist mm_session;
static char mm_session_revision[17],mm_target[32],mm_kind[7],mm_join_id[16],mm_join_rev[17];
static U32 mm_request_seen,mm_last_page=~0u,mm_last_send,mm_started,mm_tries,mm_join_started;
static int mm_join_wait;
static U32 mm_session_generation;
static int mm_host_selected;
const MMPlaylist*unc_mm_pool(void){return &mm_session;}
U32 unc_mm_generation(void){return mm_session_generation;}
static void mm_connect_ready(void);
static void mm_set_session(const MMPlaylist*p,const char*rev){
 mm_host_selected=0;
 ++mm_session_generation;
 set_text_changed("ub_mm_host_plat","");
 if(p)mm_session=*p;else {MMPlaylist empty={0};mm_session=empty;}
 copy(mm_session_revision,rev,sizeof(mm_session_revision));
 Dvar_SetFromStringByName("net_matchmaking_playlist",mm_session.id);
 Dvar_SetFromStringByName("ub_mm_session_name",mm_session.name);
 Dvar_SetFromStringByName("ub_mm_session_revision",mm_session_revision);
}
/* Called only on explicit new/leave paths, never on catalog refresh/map return. */
void unc_mm_clear(void){mm_join_wait=0;mm_set_session(0,"");}
const char*unc_mm_id(void){return eq(get("net_matchmaking_playlist"),mm_session.id)?mm_session.id:"";}
const char*unc_mm_revision(void){return *unc_mm_id()?mm_session_revision:"";}
const char*unc_mm_name(void){return *unc_mm_id()?mm_session.name:"";}
int unc_public_mm_host(void){
 return mm_host_selected && *unc_mm_id() && !eq(mm_session.id,"zm");
}
static void mm_publish(void){
 U32 page=value("ub_mm_page");if(page>3)page=0;mm_last_page=page;
 for(U32 i=0;i<10;++i){U32 index=page*10+i;const MMPlaylist*r=index<(U32)mm_catalog.count?mm_catalog.rows+index:0;char key[32];
  const char*fields[]={"id","name","modes","maps","icon"};
  const char*values[]={r?r->id:"",r?r->name:"",r?r->modes:"",r?r->maps:"",r?r->icon:""};
  for(int k=0;k<5;++k){char*p=text(key,"ub_mm_");p=text(p,fields[k]);decimal(p,i);Dvar_SetFromStringByName(key,values[k]);}
 }
 setnum("ub_mm_count",mm_catalog.count);setnum("ub_mm_busy",mm_catalog.waiting);
 Dvar_SetFromStringByName("ub_mm_revision",mm_catalog.revision);
 setnum("ub_mm_generation",value("ub_mm_generation")+1);
}
static void mm_send(void){
 if(!mm_catalog.waiting||!ix_ip)return;char b[120];char*p=text(b,"T6IX1 playlists2 ");p=text(p,*cookie?cookie:"-");p=text(p," ");p=text(p,mm_catalog.nonce);
 if(*mm_catalog.wanted){p=text(p," ");text(p,mm_catalog.wanted);}
 pc_index_send(ix_ip,ix_port,b,(int)len(b));
 /* Legacy still travels over the network and must return the wanted revision. */
 if(mm_tries>=3){p=text(b,"T6IX1 playlists ");p=text(p,*cookie?cookie:"-");p=text(p," ");p=text(p,mm_catalog.nonce);if(*mm_catalog.wanted){p=text(p," ");text(p,mm_catalog.wanted);}pc_index_send(ix_ip,ix_port,b,(int)len(b));}
 mm_last_send=Sys_Milliseconds();++mm_tries;
}
static void mm_begin(const char*rev){
 mm_catalog_begin(&mm_catalog,rev,Sys_Milliseconds());mm_started=Sys_Milliseconds();mm_tries=0;
 Dvar_SetFromStringByName("ub_mm_status","Fetching playlists...");setnum("ub_mm_busy",1);mm_send();
}
static void mm_failed(const char*s){
 mm_join_wait=0;mm_catalog.waiting=0;setnum("ub_mm_busy",0);Dvar_SetFromStringByName("ub_mm_status",s);status(s);
}
static int mm_pin_join(void){
 if(!*mm_join_id){mm_set_session(0,"");return 1;}
 if(eq(mm_join_id,"zm")){MMPlaylist z={0};copy(z.id,"zm",sizeof(z.id));copy(z.name,"Zombies",sizeof(z.name));mm_set_session(&z,"");return 1;}
 const MMPlaylist*p=mm_catalog_find(&mm_catalog,mm_join_id,mm_join_rev);
 if(!p)return 0;mm_set_session(p,mm_join_rev);return 1;
}
/* Playlists come from the UNC server. Only a legacy host (no revision) whose playlist UNC does not give us gets PC's
   built-in roster, the one such a PC host runs; PC takes the same last resort (cl_party_frame.cpp:496-513). */
static int mm_pin_fallback(void){
 MMPlaylist f;if(*mm_join_rev||!mm_fallback(&f,mm_join_id))return 0;
 mm_join_wait=0;mm_catalog.waiting=0;setnum("ub_mm_busy",0);mm_set_session(&f,"");return 1;
}
/* PC Ix_JoinMatchmaking also validates the optional current mods
   bit. An old server may omit it. A present bit can only add restrictions. */
static int mm_join_mods(const char*s){
 int state=0;
 if(*s!='\\')return 0;
 while(*s){
  const char *key=++s;
  while(*s&&*s!='\\')++s;
  if(!*s)return -1;
  int flag=s-key==4&&key[0]=='m'&&key[1]=='o'&&key[2]=='d'&&key[3]=='s';
  const char *v=++s;
  while(*s&&*s!='\\')++s;
  if(flag){
   if(state||s-v!=1||(*v!='0'&&*v!='1'))return -1;
   state=*v=='1'?2:1;
  }
 }
 return state;
}
static void mm_join_gate(const char*address,const char*kind,const char*body){
 char id[16],rev[17];int metadata=mm_join_metadata(body,id,rev);
 if(metadata<0){operation=0;status("UNC: invalid matchmaking metadata; join cancelled");return;}
 /* The list may have been refreshed since this server was picked: only use its row while it is still that server. */
 if(!metadata){int same=join_row<count&&eq(rows[join_row].id,selected);copy(id,same?rows[join_row].mm:"",sizeof(id));copy(rev,same?rows[join_row].mmrev:"",sizeof(rev));}
 int mods=mm_join_mods(body);
 if(mods==2)pending_block=1;
 if(mods<0 || (*id&&mods==2) || (mm_checking&&metadata&&!*id)){
  operation=0;status("UNC: current matchmaking rules changed or could not be verified");return;
 }
 copy(mm_target,address,sizeof(mm_target));copy(mm_kind,kind,sizeof(mm_kind));copy(mm_join_id,id,sizeof(mm_join_id));copy(mm_join_rev,rev,sizeof(mm_join_rev));
 operation=0;
 if(mm_pin_join()){mm_connect_ready();return;}
 mm_join_wait=1;mm_join_started=Sys_Milliseconds();mm_begin(mm_join_rev);status("UNC: verifying this lobby's playlist revision...");
}
extern void dc_zm_location_hint(const char*);
static void mm_connect_ready(void){
 mm_join_wait=0;
 dc_zm_location_hint(join_row<count&&eq(rows[join_row].id,selected)?rows[join_row].zmloc:"");
 Dvar_SetFromStringByName("ub_unc_join_kind",mm_kind);Dvar_SetFromStringByName("ub_unc_join_target",mm_target);
 if(join_row<count&&eq(rows[join_row].id,selected))Dvar_SetFromStringByName("ub_unc_join_name",rows[join_row].name);
 /* A stale or absent row is not a checksum hint. The ordinary
     getinfo check still selects and verifies the CRC for a running match. */
  U32 hint=join_epoch==epoch&&join_row<count&&eq(rows[join_row].id,selected)?rows[join_row].netfieldchk:0;
  if(eq(mm_kind,"lobby")?dc_connect_lobby(mm_target,hint):dc_connect_address(mm_target)){
  route_relay=relay=pending_relay;unc_policy_leave();unc_award_join(pending_block);
  if(eq(mm_kind,"lobby")&&join_epoch==epoch&&join_row<count&&eq(rows[join_row].id,selected))
   unc_badge_select(rows[join_row].plat);
  Dvar_SetFromStringByName("ub_unc_join_origin","1");if(join_row<count&&eq(rows[join_row].id,selected))remember(&rows[join_row]);
  if(!follow_joining)follow_log_start(eq(mm_kind,"lobby")?relay?"join lobby relay":"join lobby direct":relay?"join match relay":"join match direct");
  if(eq(mm_kind,"match")&&id_ok(selected)){
   copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,join_pin,sizeof(follow_pin));follow_relay=relay;
   moved_ip=0;moved_port=0;moved_id[0]=0;follow_seek=0;seek_asks=0;        /* F130: a new join: no migration has moved this match */
  }else if(!follow_joining){forget_follow();if(id_ok(selected))lobby_retry_arm();}
  connecting=1;setnum("ub_pb_join_ack",join_ticket);status("UNC: connecting to the selected PC host...");
 }else {const char*reason=get("ub_dc_status");status(*reason?reason:"UNC: direct connection request was refused");unc_mm_clear();}
}
static void mm_take(const char*b){
 int result=mm_catalog_take(&mm_catalog,b,len(b),1,Sys_Milliseconds());if(result!=2)return;
 Dvar_SetFromStringByName("ub_mm_status","Playlists ready");mm_publish();
 if(mm_join_wait){if(mm_pin_join()||mm_pin_fallback())mm_connect_ready();else mm_failed("UNC: this playlist is missing from the host's revision");}
}
static void mm_tick(void){
 U32 now=Sys_Milliseconds(),request=value("ub_mm_request");
 if(request!=mm_request_seen){mm_request_seen=request;if(!mm_join_wait&&!mm_catalog.waiting){
  if(mm_catalog.count&&now-mm_catalog.received<60000&&!mm_catalog.wanted[0])mm_publish();else mm_begin("");
 }}
 if(mm_join_wait&&now-mm_join_started>=15000){if(mm_pin_fallback()){mm_connect_ready();return;}mm_failed("UNC: host playlist revision unavailable; join cancelled");return;}
 if(mm_catalog.waiting){if(now-mm_started>=15000){mm_failed("UNC: playlist request timed out");return;}if(ix_ip&&(!mm_tries||now-mm_last_send>=1500))mm_send();}
 if(mm_last_page!=value("ub_mm_page"))mm_publish();
}
