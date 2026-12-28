/* UNC T6IX1 indexer client. No engine command strings from network data. */
#include "port_target.h"
#include "endpoint.h"
#include "perf_c.h"
#include "mm_catalog.h"
extern void *Dvar_FindVar(const char*);
extern const char*Dvar_GetString(const void*);
extern int Dvar_GetInt(const void*),Dvar_GetBool(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern U32 Sys_Milliseconds(void);
extern volatile U32 active,stage;
extern volatile U32 session_modes;
extern int pc_socket_open(void),pc_index_send(U32,unsigned short,const char*,int);
extern void pc_index_poll(void);
extern int dc_index_resolve(const char*),dc_connect_address(const char*),dc_connect_lobby(const char*,U32);
extern void previous_usb_frame(void);
extern int dc_join_ui_state(void);extern void dc_join_ui_cancel(void);
static U32 last_cancel;
#define CAP 256
typedef struct {char id[7],name[64],map[33],mode[17],state[7],phase[8],plat[16],mod[33],mm[16],mmrev[17],zmloc[25],zmgroup[25];U32 players,max,lock,ip,probe_at,route_at,ping_stage,ping_route;unsigned short port;int ping;U32 netfieldchk,modded;} Row;
static Row rows[CAP];static U32 count,epoch,revision,mask,pages,total,rejected,queue_drops;
static char page_data[32][1401],cookie[17],config[272],selected[7],status_text[192];
static U32 ix_ip,operation,started,last_send,tries,last_request,last_join,last_stop,last_page=~0u,last_refresh,join_ticket;
static unsigned short ix_port;
static int enabled,opened,resolving,relay,connecting;
/* A requested fallback is not a route. Use the validated joinok reply and
   commit it only after both playlist resolution and direct setup succeed. */
static int route_relay,pending_relay,pending_block;
int unc_join_relayed(void){return route_relay;}
void unc_clear_route(void){route_relay=0;}
extern void unc_award_join(int),unc_policy_leave(void);
static U32 refresh_pending;
static U32 net_sent,net_failed,net_received,net_cookies,diag_at;
extern void pc_log_write(void);
static U32 published_revision,pin_ask,join_row,join_epoch;static char join_pin[5];
static int valid_pin(const char*s){if(!s)return 0;for(int i=0;i<4;++i)if(s[i]<'0'||s[i]>'9')return 0;return !s[4];}
typedef struct {U32 ip;unsigned short port,n;char data[1601];} Packet;
static Packet queue[32];static U32 head,tail;
static int eq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
static U32 len(const char*s){U32 n=0;while(s[n])++n;return n;}
static void copy(char*d,const char*s,U32 cap){U32 i=0;for(;s[i]&&i+1<cap;++i)d[i]=s[i];d[i]=0;}
static U32 type(const void*d){return ((const U32*)d)[4];}
static const char*get(const char*k){void*d=Dvar_FindVar(k);const char*s=d&&(type(d)==8||type(d)==7)?Dvar_GetString(d):0;return s?s:"";}
static int num(const char*s,U32*out){U32 n=0;if(!*s)return 0;for(;*s;++s){if(*s<'0'||*s>'9'||n>10000000)return 0;n=n*10+*s-'0';}*out=n;return 1;}
static U32 value(const char*k){void*d=Dvar_FindVar(k);if(!d)return 0;switch(type(d)){case 1:return Dvar_GetBool(d)!=0;case 6:case 7:{int v=Dvar_GetInt(d);return v<0?0:(U32)v;}case 8:{U32 n=0;num(Dvar_GetString(d),&n);return n;}default:return 0;}}
static char*text(char*d,const char*s){while(*s)*d++=*s++;*d=0;return d;}
static char*decimal(char*d,U32 n){char b[12];int i=0;do{b[i++]='0'+n%10;n/=10;}while(n);while(i)*d++=b[--i];*d=0;return d;}
static void setnum(const char*k,U32 n){char b[16];decimal(b,n);Dvar_SetFromStringByName(k,b);}
static void set_text_changed(const char*k,const char*s){if(!eq(get(k),s))Dvar_SetFromStringByName(k,s);}
static void status(const char*s){copy(status_text,s,sizeof(status_text));Dvar_SetFromStringByName("ub_pb_status",status_text);Dvar_SetFromStringByName("ub_unc_status",status_text);++revision;}
static const char*mode(void){return session_modes&16?"zm":"mp";}
/* F143: how list requests ended, for the support log: whole lists, lists shown from some of their pages, lists of which no
   page came; the pages of the last one; what the system answered when the socket asked for its receive buffer. */
extern int pc_socket_room(void);
static U32 list_full,list_part,list_none;
static void list_note(void){
 char b[96];char*p=text(b,"full=");p=decimal(p,list_full);p=text(p," part=");p=decimal(p,list_part);p=text(p," none=");p=decimal(p,list_none);
 U32 got=0;for(U32 i=0;i<32;++i)got+=(mask>>i)&1;p=text(p," last=");p=decimal(p,got);p=text(p,"/");p=decimal(p,pages);
 int r=pc_socket_room();p=text(p," buf=");if(r<0){p=text(p,"-");r=-r;}decimal(p,(U32)r);
 Dvar_SetFromStringByName("ub_unc_list",b);
}
static int id_ok(const char*s){if(len(s)!=6)return 0;for(int i=0;i<6;++i)if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='2'&&s[i]<='9')))return 0;return 1;}
static int hex_ok(const char*s){if(len(s)!=16)return 0;for(int i=0;i<16;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')||(s[i]>='A'&&s[i]<='F')))return 0;return 1;}
static int words(char*s,char**w,int cap){int n=0;while(*s){while(*s==' ')++s;if(!*s)break;if(n==cap)return -1;w[n++]=s;while(*s&&*s!=' ')++s;if(*s)*s++=0;}return n;}
static int info(const char*s,const char*key,char*out,U32 cap){
 out[0]=0;while(*s){if(*s++!='\\')return 0;const char*k=s;while(*s&&*s!='\\')++s;U32 kn=(U32)(s-k);if(!*s)return 0;++s;const char*v=s;while(*s&&*s!='\\')++s;U32 vn=(U32)(s-v);
  if(kn==len(key)){U32 i=0;while(i<kn&&k[i]==key[i])++i;if(i==kn){if(vn>=cap)return 0;for(i=0;i<vn;++i){char c=v[i];out[i]=(c>=32&&c<127&&c!='|'&&c!='^')?c:' ';}out[vn]=0;return 1;}}
 }return 0;
}
#include "quick.inc"
static void ping_reset(void),ping_begin(void),ping_tick(void);
static void publish(void){
 quick_publish();
 setnum("ub_unc_list_total",total);setnum("ub_unc_list_rejected",rejected);setnum("ub_unc_queue_drops",queue_drops);
 setnum("ub_pb_epoch",epoch);setnum("ub_pb_count",count);setnum("ub_pb_busy",operation!=0||resolving);
 setnum("ub_pb_scan_total",pages?pages:1);U32 got=0;for(U32 i=0;i<32;++i)got+=(mask>>i)&1;setnum("ub_pb_scan_done",got);
 Dvar_SetFromStringByName("ub_pb_build","STABLE_BROWSER_QOL");Dvar_SetFromStringByName("ub_pb_source","UNC");Dvar_SetFromStringByName("ub_pb_status",status_text);
 U32 page=value("ub_pb_page");if(page>=CAP/8)page=0;last_page=page;
 for(U32 k=0;k<8;++k){char key[32],rec[128];U32 i=page*8+k;char*p=text(key,"ub_pb_record");decimal(p,k);
  rec[0]=0;if(i<count){Row*r=&rows[i];p=decimal(rec,i);p=text(p,"|0|");p=decimal(p,r->players);p=text(p,"|");p=decimal(p,r->max);p=text(p,"|2091|0|");p=decimal(p,r->max);p=text(p,"|");p=decimal(p,r->players);p=text(p,"|2|");if(r->ping<0)text(p,"-1");else decimal(p,(U32)r->ping);}
  Dvar_SetFromStringByName(key,rec);p=text(key,"ub_pb_name");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].name:"");p=text(key,"ub_pb_id");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].id:"");p=text(key,"ub_pb_map");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].map:"");p=text(key,"ub_pb_mode");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].mode:"");p=text(key,"ub_pb_lock");decimal(p,k);setnum(key,i<count?rows[i].lock:0);
  p=text(key,"ub_pb_state");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].state:"");
  p=text(key,"ub_pb_phase");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].phase:"");
  p=text(key,"ub_pb_plat");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].plat:"");
  p=text(key,"ub_pb_mod");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].mod:"");
  p=text(key,"ub_pb_mm");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].mm:"");
  p=text(key,"ub_pb_mmrev");decimal(p,k);Dvar_SetFromStringByName(key,i<count?rows[i].mmrev:"");
 }setnum("ub_pb_revision",++revision);
}
static void send_request(void){
 if(!operation||!ix_ip)return;char b[160];char*p=text(b,operation==1?"T6IX1 list ":"T6IX1 join ");p=text(p,*cookie?cookie:"-");p=text(p," ");
 if(operation==1){p=text(p,"2091 * ");p=text(p,mode());text(p," - " UNC_DIRECTORY_ID);}
 else{p=text(p,selected);p=text(p,relay?" relay -":" direct -");if(*join_pin){p=text(p," ");text(p,join_pin);}}
 if(pc_index_send(ix_ip,ix_port,b,(int)len(b)))++net_sent;else ++net_failed;last_send=Sys_Milliseconds();++tries;
}
static int heat_uint(const char*,U32*);
static void collect(void){
 count=0;rejected=0;
 for(U32 p=0;p<pages;++p)if(mask&(1u<<p)){
  const char*s=page_data[p];while(*s&&count<CAP){char line[1401];U32 n=0;while(*s&&*s!='\n')line[n++]=*s++;if(*s)++s;line[n]=0;
   char*id=line;char*addr=line;while(*addr&&*addr!=' ')++addr;if(!*addr)continue;*addr++=0;char*inf=addr;while(*inf&&*inf!=' ')++inf;if(!*inf)continue;*inf++=0;
   if(!id_ok(id))continue;int duplicate=0;for(U32 j=0;j<count;++j)if(eq(rows[j].id,id))duplicate=1;if(duplicate)continue;
   char v[32];U32 protocol,players,max;Row r={0};r.ping=-1;Endpoint ep;U8 octets[4];if(endpoint_parse(addr,&ep)&&endpoint_ipv4(ep.host,octets)){r.ip=(U32)octets[0]<<24|(U32)octets[1]<<16|(U32)octets[2]<<8|octets[3];r.port=ep.port;}
   if(!info(inf,"protocol",v,sizeof(v))||!num(v,&protocol)||protocol!=2091){++rejected;continue;}
   if(!info(inf,"mode",v,sizeof(v))||!eq(v,mode())){++rejected;continue;}
   if(!info(inf,"players",v,sizeof(v))||!num(v,&players)||!info(inf,"max",v,sizeof(v))||!num(v,&max)||max>64||!max||players>max){++rejected;continue;}
   if(!info(inf,"state",r.state,sizeof(r.state))||(!eq(r.state,"match")&&!eq(r.state,"lobby")))continue;
   r.lock=info(inf,"lock",v,sizeof(v))&&eq(v,"1");r.modded=info(inf,"modded",v,sizeof(v))&&eq(v,"1");
   if(info(inf,"netfieldchk",v,sizeof(v)))heat_uint(v,&r.netfieldchk);
   copy(r.id,id,sizeof(r.id));info(inf,"hostname",r.name,49);if(!*r.name)copy(r.name,"Unnamed server",sizeof(r.name));
   text(r.name+len(r.name),eq(r.state,"lobby")?" [lobby]":" [match]");info(inf,"mapname",r.map,sizeof(r.map));info(inf,"gametype",r.mode,sizeof(r.mode));info(inf,"phase",r.phase,sizeof(r.phase));info(inf,"plat",r.plat,sizeof(r.plat));info(inf,"mod",r.mod,sizeof(r.mod));r.players=players;r.max=max;
   info(inf,"zmloc",r.zmloc,sizeof(r.zmloc));info(inf,"zmgroup",r.zmgroup,sizeof(r.zmgroup));info(inf,"mm",r.mm,sizeof(r.mm));info(inf,"mmrev",r.mmrev,sizeof(r.mmrev));
   if((*r.mm&&!eq(r.mm,"zm")&&!mm_id(r.mm))||(*r.mmrev&&!mm_revision(r.mmrev))||(!*r.mm&&*r.mmrev)||(*r.mm&&!eq(r.mm,"zm")&&!*r.mmrev&&!mm_legacy(r.mm))){r.mm[0]=r.mmrev[0]=0;}
   rows[count++]=r;
  }
 }
}
#include "heat.inc"
#include "ping.inc"
#include "online.inc"
#include "globe.inc"
/* Only an accepted index match can seed a post-match lobby rendezvous. The lobby join it makes
   keeps the follow alive: the host may not take joins yet just after its match, so a join that
   ends without reaching its party asks again with a fresh rendezvous, on the other route every
   second try (from the second on since F123, as the Windows build's relay fallback; it was from the third). ub_unc_follow records each step since the last join, in tenths of a
   second; the support log keeps 192 characters, so a full record drops its oldest later steps. */
static char follow_id[7],follow_pin[5],follow_log[192];static int follow_relay,following,follow_waiting,follow_joining,follow_asked,follow_retry;
static U32 follow_start,follow_next,follow_tries,follow_base;
/* F98. The 60 s a client waits for the host's lobby used to run from the end of the match, also while the game
   could not ask for it: on the after-match screens, while the map unloads, or outside the UNC menus. The follow
   then ended unseen and the player was left at the menu. That time is no longer counted, so the follow is
   still alive when the player is back in a UNC menu. Five minutes after the match it ends whatever happened. */
#define FOLLOW_WAIT_MS 60000u
#define FOLLOW_HARD_MS 300000u
static U32 follow_origin,follow_seen;
/* F130: after a host migration the lobby to return to is the new host's, not the listing this console joined. The new host
   names its listing (T uncmigl, unc_follow_listing); until it does, the listing is looked for in the server list by the new
   host's address (follow_seek: a list request in place of the join request, until a row carries that address). */
static U32 moved_ip,seek_asks;static unsigned short moved_port;static char moved_id[7];static int follow_seek;
static int mm_join_wait;
extern int pc_party_enabled,dc_follow_ready(void),pc_party_follow_joined(void);
extern volatile U32 tx,rx;
enum {FOLLOW_TRIES=6,LOBBY_TRIES=4};
/* F145: the matchmaking search (mm_search.inc, further down) while it checks a pick, for the lobby retry below: its other
   route is asked for at once then, and the check is told so and starts that route's own time. */
static int mm_checking,mm_relay_asked;static U32 mm_check_at;
void unc_follow_note(const char*what){
 char e[48];char*q=decimal(e,(Sys_Milliseconds()-follow_base)/100);*q++=' ';copy(q,what,(U32)(e+sizeof(e)-q));
 U32 n=len(follow_log),m=len(e);
 while(n+m+2>sizeof(follow_log)){
  U32 a=0;while(a<n&&follow_log[a]!=';')++a;
  if(a>=n){n=0;break;}
  U32 b=a+1;while(b<n&&follow_log[b]!=';')++b;
  for(U32 i=b;i<=n;++i)follow_log[a+i-b]=follow_log[i];n-=b-a;
 }
 if(n)follow_log[n++]=';';copy(follow_log+n,e,(U32)sizeof(follow_log)-n);
 Dvar_SetFromStringByName("ub_unc_follow",follow_log);pc_log_write();
}
static void follow_log_start(const char*what){follow_log[0]=0;follow_base=Sys_Milliseconds();unc_follow_note(what);}
static void forget_follow(void){
 if(follow_waiting&&operation==2)operation=0;
 following=follow_waiting=follow_joining=follow_asked=follow_retry=0;follow_tries=0;follow_id[0]=follow_pin[0]=0;
 moved_ip=0;moved_port=0;moved_id[0]=0;follow_seek=0;seek_asks=0;
}
/* F130 (unc_migrate_game.c): the match this console is in moved to another host. 1 when there is a lobby return to re-aim: the
   match was joined through the index while it ran, and is still the one selected. A player on a relay does not follow a
   migration, so the return to the new host starts on the direct route. */
int unc_follow_moved(U32 ip,U32 port){
 if(!*follow_id||!eq(follow_id,selected)||!ip||!port||port>65535)return 0;
 moved_ip=ip;moved_port=(unsigned short)port;moved_id[0]=0;follow_relay=0;unc_follow_note("host moved");return 1;
}
/* T uncmigl <listing id>: the new host names the index listing of its lobby. Taken only after a move, and only a well-formed id. */
int unc_follow_listing(const char*id){
 if(!moved_ip||!id||!id_ok(id))return 0;
 copy(moved_id,id,sizeof(moved_id));unc_follow_note("listing named");return 1;
}
/* An announcement can precede the successor's next heartbeat. Never use the departing
   host's row for playlist hints, the Zombies location, recent servers or the lobby name. */
static void follow_bind_moved(const char*id,U32 row){
 copy(follow_id,id,sizeof(follow_id));copy(selected,id,sizeof(selected));
 join_row=row;join_epoch=epoch;follow_seek=0;
 Dvar_SetFromStringByName("ub_unc_join_name",row<count?rows[row].name:"");
}
/* Whole lists only. A stale match row can precede the reopened lobby. If two distinct
   lobbies claim this exact endpoint, wait for the next list instead of guessing. */
static void follow_seek_list(void){
 if(!following||!follow_seek)return;
 U32 hit=~0u;
 for(U32 i=0;i<count;++i)if(rows[i].ip==moved_ip&&rows[i].port==moved_port&&eq(rows[i].state,"lobby")){
  if(hit!=~0u)return;
  hit=i;
 }
 if(hit==~0u)return;
 follow_bind_moved(rows[hit].id,hit);follow_next=Sys_Milliseconds();unc_follow_note("found listing");
}
/* A lobby join started from the browser retries the same way. The native party join gives up after
   about 4 s and 10 unanswered packets, where a PC client keeps trying and then goes through the relay:
   up to LOBBY_TRIES joins in 30 s, each a fresh rendezvous, switching route every try. A host that has
   started its match by then is joined in the match. */
static void lobby_retry_arm(void){
 copy(follow_id,selected,sizeof(follow_id));copy(follow_pin,join_pin,sizeof(follow_pin));follow_relay=relay;
 following=follow_joining=follow_retry=follow_asked=1;follow_waiting=0;follow_tries=0;follow_start=follow_next=Sys_Milliseconds();
 follow_origin=follow_seen=follow_start;
}
extern void saved_disconnect_reason(const char*);
void unc_disconnect_reason(const char*reason){
 int match_end=reason&&eq(reason,"EXE_MATCHENDED")&&active;
 int same=*follow_id&&eq(follow_id,selected),origin=value("ub_unc_join_origin")!=0;
 if(match_end&&stage==2&&!pc_party_enabled&&origin&&same){
  following=1;follow_waiting=follow_joining=follow_asked=follow_retry=0;follow_tries=0;follow_start=Sys_Milliseconds();follow_next=follow_start+2000;
  follow_origin=follow_seen=follow_start;
  unc_follow_note(follow_relay?"end follow relay":"end follow direct");
  if(moved_ip){
   /* F130: the match ended on another host than the one joined: its listing, named by it or to be found in the list */
   if(*moved_id){
    U32 row=~0u;
    for(U32 i=0;i<count;++i)if(eq(rows[i].id,moved_id)){row=i;break;}
    follow_bind_moved(moved_id,row);unc_follow_note("moved listing");
   }
   else{follow_seek=1;seek_asks=0;unc_follow_note("moved seek");}
  }
 }else{
  if(match_end){char b[40];char*p=text(b,pc_party_enabled?"end party s":"end no follow s");p=decimal(p,stage);text(p,origin?same?" o1 id1":" o1 id0":same?" o0 id1":" o0 id0");unc_follow_note(b);}
  /* A failed follow join can report its own reason; the follow decides whether to try again. */
  if(!follow_joining)forget_follow();
 }
 saved_disconnect_reason(reason);
}
static void follow_tick(int front){
 if(!following)return;
 U32 now=Sys_Milliseconds();
 U32 idle=now-follow_seen;follow_seen=now;
 if(follow_joining){
  if(active||connecting||mm_join_wait){if(active&&pc_party_follow_joined()){unc_follow_note("joined");forget_follow();}return;}
  char b[40];char*p=text(b,"failed tx");p=decimal(p,tx);p=text(p," rx");decimal(p,rx);unc_follow_note(b);
  follow_joining=follow_asked=0;follow_next=now+(mm_checking?0:3000);        /* F145: a matchmaking pick does not wait the browser's three seconds */
  if(++follow_tries>=(follow_retry?LOBBY_TRIES:FOLLOW_TRIES)){
   status(follow_retry?"UNC: the host did not answer the lobby join.":"Could not rejoin the host's UNC lobby.");forget_follow();return;
  }
 }
 if(!follow_retry){
  if(!follow_joining&&(!front||!dc_follow_ready()))follow_start+=idle;
  if(now-follow_origin>=FOLLOW_HARD_MS){unc_follow_note("timed out late");status("The host did not reopen its UNC lobby.");forget_follow();return;}
 }
 if(now-follow_start>=(follow_retry?30000u:FOLLOW_WAIT_MS)){
  unc_follow_note("timed out");status(follow_retry?"UNC: the host did not answer the lobby join.":"The host did not reopen its UNC lobby.");forget_follow();return;
 }
 if(!front||active||resolving||operation||mm_join_wait||connecting||!dc_follow_ready()||(int)(now-follow_next)<0)return;
 if(follow_seek){
  /* F130: no listing known for the new host yet: the server list is asked for; take() looks for its address when it is whole */
  follow_next=now+2000;if(!pc_socket_open())return;
  mask=pages=total=0;operation=1;tries=0;started=now;send_request();if(!seek_asks++)unc_follow_note("ask list");
  status("Match finished. Looking for the new host's UNC lobby...");return;
 }
 if(!eq(selected,follow_id)){forget_follow();return;}
 copy(join_pin,follow_pin,sizeof(join_pin));
 relay=follow_relay^(int)(follow_tries&1);
 operation=2;tries=0;started=now;follow_waiting=1;follow_next=now+2000;
 if(mm_checking){mm_relay_asked=1;mm_check_at=now;}                              /* F145 */
 send_request();if(!follow_asked){follow_asked=1;unc_follow_note(relay?"ask relay":"ask direct");}
 status(follow_retry?"UNC: no answer from the host; trying the lobby again...":follow_tries?"Rejoining the host's UNC lobby...":"Match finished. Waiting for the host's UNC lobby...");
}
#include "matchmaking.inc"
#include "mm_search.inc"
static void take(char*b){
 ++net_received;
 if(len(b)>15&&b[6]=='p'&&b[7]=='l'&&b[8]=='a'&&b[9]=='y'){mm_take(b);return;}
 if(len(b)>10&&b[6]=='e'&&b[7]=='r'&&b[8]=='r'&&b[9]==' '){
  char*code=b+10;char*p=code;while(*p&&*p!=' ')++p;if(*p)*p++=0;
  /* An advertised successor can relist between uncmigl and EXE_MATCHENDED. Only
     noserver invalidates its id. All refusals (PIN included) keep their old handling.
     Preserve the original deadlines, route retry budget and exact successor address. */
  if(operation==2&&following&&follow_waiting&&!follow_retry&&moved_ip&&!follow_seek&&
     eq(selected,follow_id)&&eq(code,"noserver")){
   operation=0;follow_waiting=follow_asked=0;moved_id[0]=0;follow_seek=1;seek_asks=0;
   follow_next=Sys_Milliseconds()+2000;unc_follow_note("moved relisted");
   status("Match finished. Looking for the new host's UNC lobby...");return;
  }
  int joining=operation==2;if(operation){operation=0;connecting=0;status(*p?p:"UNC request refused");setnum("ub_pb_scan_errors",1);}
  if(joining&&follow_waiting){char note[40];copy(text(note,"refused "),code,24);unc_follow_note(note);forget_follow();return;}
  if(joining){Dvar_SetFromStringByName("ub_pb_pin_error",code);join_pin[0]=0;Dvar_SetFromStringByName("ub_pb_join_pin","");
   if((eq(code,"locked")||eq(code,"badpin"))&&join_epoch==epoch&&join_row<count&&eq(rows[join_row].id,selected)){
    setnum("ub_pb_pin_token",join_row);setnum("ub_pb_pin_epoch",join_epoch);setnum("ub_pb_pin_ask",++pin_ask);
   }
  }return;
 }

 char*body=b;while(*body&&*body!='\n')++body;if(*body)*body++=0;char*w[9];int n=words(b,w,9);if(n<2||!eq(w[0],"T6IX1"))return;
 if(eq(w[1],"cookie")){if(n==3&&(operation||heat_waiting||online_waiting||mm_catalog.waiting)&&hex_ok(w[2])){++net_cookies;copy(cookie,w[2],sizeof(cookie));if(operation&&tries<6)send_request();if(heat_waiting&&heat_tries<3)heat_send();if(online_waiting&&online_tries<3)online_send();if(mm_catalog.waiting&&mm_tries<12)mm_send();}return;}
 if(eq(w[1],"err")){if(operation){operation=0;status(n>3?w[3]:"UNC request refused");setnum("ub_pb_scan_errors",1);}return;}
 if(eq(w[1],"probeready")||eq(w[1],"routepong")){ping_take(ix_ip,ix_port,w,n);return;}
 if(eq(w[1],"heatmap")){heat_take(w,n,body);return;}
 if(eq(w[1],"count")){online_take(w,n);return;}
 if(eq(w[1],"servers")){
  U32 pg,ps,t;if(operation!=1||n!=5||!num(w[2],&pg)||!num(w[3],&ps)||!num(w[4],&t)||!ps||ps>32||!pg||pg>ps||t>10000)return;
  if(pages&&(pages!=ps||total!=t)){mask=0;}pages=ps;total=t;if(mask&(1u<<(pg-1)))return;copy(page_data[pg-1],body,1401);mask|=1u<<(pg-1);
  if(mask==(pages==32?~0u:(1u<<pages)-1)){collect();++epoch;operation=0;mm_list_complete=1;++list_full;list_note();ping_begin();status(count?"UNC: select a server to connect":"UNC: no servers for this MP/ZM mode");follow_seek_list();}else status("UNC: receiving server list...");return;
 }
 if(eq(w[1],"joinok")){
  U32 port;U8 ip[4];if(operation!=2||n!=7||!eq(w[2],selected)||!num(w[4],&port)||!port||port>65535||(!eq(w[6],"direct")&&!eq(w[6],"relay")))return;
  if(!eq(w[5],"match")&&!eq(w[5],"lobby"))return;
  U32 target=ix_ip;if(!eq(w[3],"0")){if(!endpoint_ipv4(w[3],ip))return;target=(U32)ip[0]<<24|(U32)ip[1]<<16|(U32)ip[2]<<8|ip[3];}
  char address[32];char*p=address;for(int i=0;i<4;++i){p=decimal(p,(target>>(24-8*i))&255);if(i<3)p=text(p,".");}p=text(p,":");decimal(p,port);
  if(following&&follow_waiting){
   operation=0;follow_waiting=0;
   if(eq(w[5],"match")){
    if(!follow_retry){follow_next=Sys_Milliseconds()+2000;return;}
    /* The host started its match while the lobby join was retried: join the match. */
    unc_follow_note("host in match");forget_follow();
   }else{follow_joining=1;unc_follow_note(eq(w[6],"relay")?"lobby relay":"lobby direct");}
  }
  pending_relay=eq(w[6],"relay");
  pending_block=!!*join_pin;
  for(U32 i=0;i<count;++i)if(eq(rows[i].id,selected)){
   pending_block|=rows[i].lock||rows[i].modded||*rows[i].mod;
   break;
  }
  mm_join_gate(address,w[5],body);
 }
}
/* One network producer, main-thread consumer. Never run UI or connect from receive. */
int unc_receive(U32 ip,unsigned short port,const U8*b,U32 n){
 if(n<6||b[0]!='T'||b[1]!='6'||b[2]!='I'||b[3]!='X'||b[4]!='1'||b[5]!=' ')return 0;
 if(!enabled||n>1600)return 1;
 if((ip!=ix_ip||port!=ix_port)&&(n<11||n>64||b[6]!='p'||b[7]!='o'||b[8]!='n'||b[9]!='g'||b[10]!=' '))return 1;
 for(U32 i=0;i<n;++i)if(!b[i]||b[i]<10||b[i]==127||(b[i]>10&&b[i]<32))return 1;
 U32 h=__atomic_load_n(&head,__ATOMIC_RELAXED),t=__atomic_load_n(&tail,__ATOMIC_ACQUIRE);if(h-t>=32){++queue_drops;return 1;}
 Packet*q=&queue[h%32];q->ip=ip;q->port=port;q->n=(unsigned short)n;for(U32 i=0;i<n;++i)q->data[i]=(char)b[i];q->data[n]=0;__atomic_store_n(&head,h+1,__ATOMIC_RELEASE);return 1;
}
int unc_socket_keep(void){return enabled;}
int unc_is_index(U32 ip){return ix_ip&&ip==ix_ip;}                  /* F123: for transport.c's record of datagrams not taken */
void unc_resolved(const Endpoint*e,const U8*ip,const char*error){
 if(!resolving)return;resolving=0;if(error){operation=0;status(error);return;}
 ix_ip=(U32)ip[0]<<24|(U32)ip[1]<<16|(U32)ip[2]<<8|ip[3];ix_port=e->port;started=Sys_Milliseconds();tries=0;send_request();if(mm_catalog.waiting)mm_send();
}
int unc_retry(void){
 if(!enabled||!connecting||relay)return 0;relay=1;connecting=0;operation=2;started=Sys_Milliseconds();tries=0;send_request();status("UNC: direct host unreachable; requesting relay...");return 1;
}
/* The browser and the host have different sockets. Poll active requests at
   frame rate. Retain a 1 Hz late-reply drain on a quiet browser socket. A heatmap or
   count reply can remain pending indefinitely after its menu has been dismissed.
   Queue dispatch, timeout processing, matchmaking and follow always run below. */
static int need_index_poll(int browser,U32 now){
 static U32 last;
 static int seen;
 if(active)return 0; /* pc_get owns the active session, including lobby and migration */
 int busy=browser||operation||resolving||connecting||ping_running||
          following||follow_waiting||follow_joining||mm_join_wait||
          mm_catalog.waiting||mm_searching||mm_checking||
          (heat_waiting&&now-heat_sent<6000u)||(online_waiting&&now-online_sent<6000u);
 if(!busy&&seen&&now-last<1000u)return 0;
 seen=1;last=now;return 1;
}
void unc_frame(void){
 /* UNC-only browser. The linker chains the original USB frame directly;
    the Protarium browser frame and its five auxiliary hooks are disconnected. */
 PERF_BEGIN(native);previous_usb_frame();PERF_END(native,PS_FC_NATIVE);
 {extern void remote_pointer_frame(void);remote_pointer_frame();}
 {extern void atlas_frame(void);atlas_frame();}
 globe_frame();
 const char*c=get("ub_unc");if(!*c||eq(c,"0")||eq(c,"10.0.0.161:20800")||eq(c,"connect.unc-bo2.fun:20801")){Dvar_SetFromStringByName("ub_unc","129.80.133.88:20800");c=get("ub_unc");}
 U32 browser=value("ub_pb_active")||value("ub_unc_front_active")||value("ub_mm_active");enabled=1;
 if(!eq(c,config)){mm_badge_reset();forget_follow();if(active||resolving){status("Leave the PC session before changing UNC address");return;}copy(config,c,sizeof(config));ping_reset();heat_reset();online_reset();mm_catalog.count=0;mm_catalog.waiting=0;mm_catalog.revision[0]=0;mm_join_wait=0;ix_ip=0;cookie[0]=0;count=0;mask=0;pages=0;++epoch;opened=0;}
 if(!browser&&(operation==1||(operation==2&&!relay)))operation=0;
 U32 cancel_request=value("ub_pb_join_cancel");
 if(cancel_request!=last_cancel){mm_badge_reset();forget_follow();last_cancel=cancel_request;last_join=value("ub_pb_join_request");mm_join_wait=0;mm_catalog.waiting=0;operation=0;connecting=0;join_pin[0]=0;Dvar_SetFromStringByName("ub_pb_join_pin","");dc_join_ui_cancel();status("UNC: join cancelled");}
 if(need_index_poll(browser,Sys_Milliseconds()))pc_index_poll();
 U32 h=__atomic_load_n(&head,__ATOMIC_ACQUIRE),t=__atomic_load_n(&tail,__ATOMIC_RELAXED);
 while(t!=h){Packet*q=&queue[t%32];if(q->ip==ix_ip&&q->port==ix_port)take(q->data);else {char*w[5];int n=words(q->data,w,5);ping_take(q->ip,q->port,w,n);}++t;__atomic_store_n(&tail,t,__ATOMIC_RELEASE);}
 mm_tick();mm_search_tick();
 if(value("ub_unc_front_active")){heat_tick();online_tick();}
 U32 now=Sys_Milliseconds();if(stage==2&&active)connecting=0;
 if(operation&&!resolving){if(now-started>(operation==1?7000u:4500u)){int listing=operation==1;operation=0;setnum("ub_pb_scan_errors",1);
   /* F143: a list that timed out with some of its pages shows those lobbies, as the Windows client does (net_direct_index.cpp, "some pages
      lost: show what came"); it kept the old list, an empty one on a first visit. A matchmaking search still acts on a whole list only. */
   if(listing){if(mask)++list_part;else ++list_none;list_note();}
   if(listing&&mask&&!mm_searching){collect();++epoch;ping_begin();status(count?"UNC: part of the server list arrived; refresh for the rest":"UNC: refresh timeout; refresh to try again");}
   else status(listing?"UNC: refresh timeout; keeping previous server list":"UNC: join request timed out");}else if(now-last_send>=1500&&tries<(operation==1?4u:4u))send_request();}
 /* Diagnostic counters are observed by the text log. Sample them independently
    of network polling, with an immediate update when a new operation starts. */
 static U32 sampled_at,sampled_operation=~0u;static int sampled_resolving=-1;
 int entering=browser&&!opened;
 if(entering||sampled_operation!=operation||sampled_resolving!=resolving||now-sampled_at>=1000){
  sampled_at=now;sampled_operation=operation;sampled_resolving=resolving;
  setnum("ub_unc_net_resolving",resolving);setnum("ub_unc_net_ip",ix_ip);setnum("ub_unc_net_port",ix_port);
  setnum("ub_unc_net_operation",operation);setnum("ub_unc_net_sent",net_sent);setnum("ub_unc_net_failed",net_failed);setnum("ub_unc_net_received",net_received);setnum("ub_unc_net_cookies",net_cookies);setnum("ub_unc_net_age",operation?now-started:0);
  set_text_changed("ub_pb_source","UNC");set_text_changed("ub_pb_build","STABLE_BROWSER_QOL");
 }
 if(browser&&now-diag_at>=15000){diag_at=now;pc_log_write();}
 if(following&&value("ub_pb_join_request")!=last_join)forget_follow();
 follow_tick(browser);
 {static int busy_shown=-1;int busy=following&&!follow_retry;             /* F123: the after-match return is running; the menu holds the match report for it */
  if(busy!=busy_shown){busy_shown=busy;Dvar_SetFromStringByName("ub_unc_follow_busy",busy?"1":"0");}}
 int ui_state=dc_join_ui_state();
 /* The direct client owns the handoff through DNS, handshake and relay.
    Once it has gone idle, a failed join must release the browser's scan gate. */
 if(connecting&&!active&&!ui_state){
  connecting=0;
  refresh_pending=1;
 }
 int busy=operation==2||mm_join_wait||ui_state==1,loading=ui_state==2;
 static int last_busy=-1,last_loading=-1;
 if(entering||busy!=last_busy){setnum("ub_pb_connect_busy",busy);last_busy=busy;}
 if(entering||loading!=last_loading){setnum("ub_pb_connect_loading",loading);last_loading=loading;}
 /* Lua also writes this label while submitting a join. Compare its live value. */
 set_text_changed("ub_pb_connect_status",ui_state||connecting?get("ub_dc_status"):status_text);
 if(!browser){if(opened||ping_running)ping_reset();opened=0;return;}
 ping_tick();
 setnum("ub_pb_clock",now);U32 req=value("ub_pb_request"),jr=value("ub_pb_join_request"),stop=value("ub_pb_stop");
 if(!opened||req!=last_request||refresh_pending){
  int initial=!opened;opened=1;last_request=req;refresh_pending=1;
  if(initial){last_join=jr;last_stop=stop;}
  if(jr==last_join&&stop==last_stop&&!operation&&!active&&!connecting&&!resolving&&!mm_join_wait&&!mm_searching&&!mm_checking&&(initial||!last_refresh||now-last_refresh>=1000)){
   refresh_pending=0;ping_reset();last_refresh=now;mask=pages=total=0;join_pin[0]=0;Dvar_SetFromStringByName("ub_pb_join_pin","");operation=1;started=now;tries=0;setnum("ub_pb_scan_errors",0);status("UNC: requesting server list...");
   if(!pc_socket_open()){operation=0;status("UNC: could not open UDP socket");}
   else if(ix_ip)send_request();else{char address[288];copy(address,config,sizeof(address));int colon=0;for(U32 i=0;address[i];++i)if(address[i]==':')colon=1;if(!colon)text(address+len(address),":20800");Endpoint ep;U8 ip[4];if(endpoint_parse(address,&ep)&&endpoint_ipv4(ep.host,ip)){resolving=1;unc_resolved(&ep,ip,0);}else{resolving=dc_index_resolve(address);if(!resolving){operation=0;status("UNC: address resolver unavailable");}}}
  }else if(!operation&&!active&&!eq(status_text,"UNC: refresh queued..."))status("UNC: refresh queued...");
 }
 if(stop!=last_stop){last_stop=stop;refresh_pending=0;ping_reset();operation=0;status("UNC: scan stopped");}
 if(jr!=last_join){last_join=jr;refresh_pending=0;U32 i=value("ub_pb_selected");
  if(value("ub_pb_join_epoch")!=epoch||i>=count)status("UNC: selection expired; refresh and select again");
  else if(!active&&!resolving&&!mm_join_wait){ping_reset();copy(selected,rows[i].id,sizeof(selected));join_row=i;join_epoch=epoch;const char*pin=get("ub_pb_join_pin");copy(join_pin,valid_pin(pin)?pin:"",sizeof(join_pin));Dvar_SetFromStringByName("ub_pb_join_pin","");Dvar_SetFromStringByName("ub_pb_pin_error","");join_ticket=jr;operation=2;relay=0;tries=0;started=now;send_request();status("UNC: arranging connection with host...");}
  else status("UNC: another connection is active or resolving; wait or leave it before joining");
 }
 if(entering||revision!=published_revision||last_page!=value("ub_pb_page")||value("ub_pb_count")!=count){publish();published_revision=revision;}
}
/* F86: the UNC lobby this console last joined, for friends presence while a direct session is active. */
const char*unc_join_id(void){return selected;}
