/* F133: UNC's message of the day, the console's side of the Windows lane's WIIU_MOTD_HANDOFF.md (the user, 2026-11-30:
   "also do this").

   The feed: one HTTPS GET of https://connect.unc-bo2.fun/api/mod/motd/current when the UNC ONLINE menu is entered. No
   player code, token or cookie is sent. 204: no announcement. 200: text, the first two line feeds splitting it into a
   decimal revision (1 to 16 digits, not zero), a headline (1 to 64 printable ASCII characters) and a body (1 to 480
   printable ASCII characters and line feeds). No NUL, no carriage return, no other control character, no caret. More
   than 600 bytes, a redirect, any other status, a failed or late request: nothing is shown and the menu is not held.

   How it is asked. A thread of this file's own does the request (as resolve.c does a Direct Connect lookup: the
   console's own curl and TLS, the certificate checked against the roots this build carries, no redirect followed, 12
   seconds at most). One request at a time, and none within 60 seconds of the last one's start: a second entry inside
   that minute gets the last answer. The menu's timer only asks this file whether its thread is done; nothing is sent
   again. Only the main thread reads the answer and talks to the menu.

   Acknowledging. The menu says which revision the player closed (Accept and Back both do). That revision is kept for
   the console user, shared by Multiplayer and Zombies: a small file beside the UNC profiles (unc_profile.c), and in
   memory, so a console that cannot write still shows a message once in a run. A revision is shown when it is not the
   one last acknowledged.

   The menu's requests come through the element method it already has (custom_maps.c hands them here):
     "motd"            the UNC ONLINE menu was entered: start a request if one is due; then as "motd_poll"
     "motd_poll"       where it stands: "motd\n<state>\n<revision>\n<headline>\n<body>"
                       state: pending | none | show | seen | failed. Revision, headline and body only with show and seen.
     "motd_ack|<rev>"  the player closed that revision; answers as "motd_poll"
   Support log: ub_unc_motd=state=.. tries=.. http=.. rc=.. [own=..] revision=.. acknowledged=.. stored=..
   rc: curl's, or -1 to -3 where the request could not be set up, -4 no thread, -5 not asked (F138, motd_withheld).

   F144: the engine's own TLS. connect.unc-bo2.fun takes only TLS 1.3 and TLS 1.2 with ECDHE-ECDSA, which a Wii U's own TLS
   cannot do: on a console the request above always ended in curl's 35 and no message was ever shown. So when it ends in a
   TLS failure, or could not be set up, the thread asks again through motd_tls.c (BearSSL, the chain checked against two
   carried roots) over a plain TCP socket. own: 1 fetched that way (http and the text are its answer), 0 not tried, else
   why not: -30 coreinit, -31 nsysnet, -32 the host's address, -33 no socket, -34 no connection, -20 to -24 and 1000 + a
   BearSSL error as motd_tls.c says (1031 the stream ended or timed out, 1054 a certificate's dates, 1062 the roots). */
#include "endpoint.h"
typedef __SIZE_TYPE__ Size;
extern int Sys_IsMainThread(void);
extern U32 Sys_Milliseconds(void);
extern void Dvar_SetFromStringByName(const char*,const char*);
/* unc_profile.c: a small text of the console user's, shared by both modes. Bytes read, 0 when there is none, -2 when the
   files cannot be reached now; 0 when written. */
extern int unc_profile_note_read(const char*,char*,U32),unc_profile_note_write(const char*,const char*,U32);
enum{MOTD_REV=16,MOTD_TITLE=64,MOTD_BODY=480,MOTD_RAW=600,MOTD_EVERY_MS=60000,
     MOTD_IDLE=0,MOTD_PENDING,MOTD_NONE,MOTD_READY,MOTD_FAILED};
#define MOTD_HOST "connect.unc-bo2.fun"
#define MOTD_PATH "/api/mod/motd/current"
#define MOTD_URL "https://" MOTD_HOST MOTD_PATH
/* F144: a calendar date as BearSSL counts days, since January 1st of the year 0 (719528 is January 1st, 1970). month 1 to 12. */
static unsigned motd_days(int year,int month,int day){
 year-=month<=2;
 unsigned era=(unsigned)year/400,yoe=(unsigned)year-era*400,doy=(153u*(unsigned)(month+(month>2?-3:9))+2)/5+(unsigned)day-1;
 return era*146097+yoe*365+yoe/4-yoe/100+doy+60;
}
#define MOTD_NOTE "motd-ack-v1.txt"

/* ---- the request (the thread's side) ---- */
static char motd_raw[MOTD_RAW+1];static U32 motd_used;
static long motd_http;static int motd_rc;
static int motd_own;          /* F144: what the engine's own TLS did with this request (the list is at the top) */
static volatile U32 motd_done;
#ifndef UNC_MOTD_NO_TRANSPORT          /* a host test supplies motd_start itself and fills the five words above */
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*);
extern void OSDynLoad_Release(U32);
extern void*curl_easy_init(void);
extern int curl_easy_setopt(void*,int,...),curl_easy_getinfo(void*,int,...);
extern void curl_easy_cleanup(void*);
extern int NSSLCreateContext(int),NSSLDestroyContext(int);
#include "roots.inc"
static U8 motd_thread[4096] __attribute__((aligned(64))),motd_stack[65536] __attribute__((aligned(64))),motd_event[64] __attribute__((aligned(64)));
static U32 motd_core,motd_started;
static int(*motd_create)(void*,int(*)(int,void*),int,void*,void*,U32,int,unsigned short),(*motd_resume)(void*);
static void(*motd_init)(void*,int,int),(*motd_signal)(void*),(*motd_wait)(void*);
static int motd_load(const char*n,U32*h){return !OSDynLoad_Acquire(n,h);}
static int motd_sym(U32 h,const char*n,void*p){return !OSDynLoad_FindExport(h,0,n,p);}
/* one byte more than the limit is never kept: a longer answer ends the transfer and is no message */
static Size motd_receive(char*p,Size size,Size count,void*unused){
 (void)unused;if(!size||count>(MOTD_RAW-motd_used)/size)return 0;
 Size n=size*count;for(Size i=0;i<n;++i)motd_raw[motd_used+i]=p[i];motd_used+=(U32)n;return n;
}
/* F144: the second way to the server, for a console (the first, above the fetch below, is the console's own curl and TLS).
   The same thread: a TCP socket of nsysnet's to port 443, read without waiting (the flag the UDP reads use) and slept on
   in between, twelve seconds at most from the start; motd_tls.c does the TLS and the request over it. The clock for the
   certificates' dates is the console's, which is local time with no zone to be had: it is given twelve hours late, so a
   console whose clock is right never calls a certificate "not yet valid" (it may call one expired up to a day early). */
#include "motd_tls.h"
typedef struct{unsigned short family,port;U8 address[4],padding[8];}MotdSock;
typedef struct{char*name;char**aliases;int type,length;char**addresses;}MotdHost;      /* nsysnet's hostent */
typedef struct{int sec,min,hour,mday,mon,year,wday,yday,msec,usec;}MotdDate;            /* coreinit's OSCalendarTime; mon from 0 */
static int(*own_socket)(int,int,int),(*own_connect)(int,const void*,int),(*own_send)(int,const void*,int,int),(*own_recv)(int,void*,int,int),(*own_close)(int),(*own_error)(void);
static MotdHost*(*own_resolve)(const char*);
static long long(*own_time)(void);static void(*own_sleep)(long long),(*own_calendar)(long long,MotdDate*);
static const U32*(*own_system)(void);
static int own_fd=-1;static long long own_deadline,own_tick_ms;
static int own_io_send(void*c,const unsigned char*b,int n){(void)c;int r=own_send(own_fd,b,n,0);return r>0?r:-1;}
static int own_io_recv(void*c,unsigned char*b,int n){
 (void)c;
 for(;;){
  int r=own_recv(own_fd,b,n,0x20);
  if(r>0)return r;
  if(!r||(own_error&&own_error()!=6)||own_time()>=own_deadline)return -1;       /* closed; an error that is not "nothing yet"; out of time */
  own_sleep(own_tick_ms*10);
 }
}
static int motd_own_fetch(void){
 U32 net=0;int code=-30;
 if(!motd_core&&!motd_load("coreinit.rpl",&motd_core))return code;
 if(!motd_sym(motd_core,"OSGetTime",&own_time)||!motd_sym(motd_core,"OSSleepTicks",&own_sleep)||!motd_sym(motd_core,"OSTicksToCalendarTime",&own_calendar)||
    !motd_sym(motd_core,"OSGetSystemInfo",&own_system))return code;
 code=-31;
 if(!motd_load("nsysnet.rpl",&net))return code;
 if(!motd_sym(net,"socket",&own_socket)||!motd_sym(net,"connect",&own_connect)||!motd_sym(net,"send",&own_send)||!motd_sym(net,"recv",&own_recv)||
    !motd_sym(net,"socketclose",&own_close)||!motd_sym(net,"gethostbyname",&own_resolve))goto done;
 motd_sym(net,"socketlasterr",&own_error);
 {const U32*info=own_system();long long second=info&&info[0]>=4000?(long long)(info[0]/4):62156250;       /* the timer runs at a quarter of the bus clock */
  own_tick_ms=second/1000;own_deadline=own_time()+second*12;}
 code=-32;
 {MotdHost*h=own_resolve(MOTD_HOST);
  if(!h||h->type!=2||h->length!=4||!h->addresses||!h->addresses[0])goto done;
  MotdSock to={0};to.family=2;to.port=443;for(int i=0;i<4;++i)to.address[i]=(U8)h->addresses[0][i];
  code=-33;own_fd=own_socket(2,1,6);if(own_fd<0)goto done;
  code=-34;if(own_connect(own_fd,&to,(int)sizeof(to))<0)goto shut;}
 {long long now=own_time();MotdDate date={0};own_calendar(now,&date);
  unsigned days=motd_days(date.year,date.mon+1,date.mday),seconds=(unsigned)(date.hour*3600+date.min*60+date.sec)+43200;
  if(seconds>=86400){seconds-=86400;++days;}
  /* what makes this handshake's random bytes its own: the tick counter (62 million a second, never the same twice), where
     this run's stack and thread are, and when the connection came up. The message is public; nothing here needs a secret. */
  unsigned char seed[32];U32 parts[8]={(U32)((unsigned long long)now>>32),(U32)now,(U32)(unsigned long)&date,(U32)(unsigned long)motd_thread,
                                        (U32)own_deadline,(U32)own_fd,(U32)date.usec,(U32)date.msec};
  for(unsigned i=0;i<sizeof(seed);++i)seed[i]=(unsigned char)(parts[i/4]>>(8*(i%4)));
  MotdTlsIo io={own_io_send,own_io_recv,0};long http=0;unsigned used=0;
  code=motd_tls_get(&io,MOTD_HOST,MOTD_PATH,seed,sizeof(seed),days,seconds,&http,motd_raw,MOTD_RAW,&used);
  if(!code){motd_http=http;motd_used=used;code=1;}else{motd_http=0;motd_used=0;}}
 shut:own_close(own_fd);own_fd=-1;
 done:OSDynLoad_Release(net);
 return code;
}
static void motd_fetch(void){
 U32 curl=0,net=0;int ctx=-1;void*easy=0;int(*perform)(void*)=0,(*add_root)(int,const U8*,int,int)=0;
 motd_used=0;motd_http=0;motd_rc=-1;motd_own=0;
 if(!motd_load("nlibcurl.rpl",&curl)||!motd_sym(curl,"curl_easy_perform",&perform))goto finish;
 motd_rc=-2;
 if(!motd_load("nsysnet.rpl",&net)||!motd_sym(net,"NSSLAddServerPKIExternal",&add_root))goto finish;
 ctx=NSSLCreateContext(0);if(ctx<0)goto finish;
 {int roots=0;for(U32 i=0;i<sizeof(bridge_roots)/sizeof(*bridge_roots);++i)if(add_root(ctx,bridge_roots[i].bytes,(int)bridge_roots[i].size,0)>=0)++roots;if(!roots)goto finish;}
 motd_rc=-3;easy=curl_easy_init();if(!easy)goto finish;
 /* the options resolve.c uses on a console: the address, the agent, the receiver, no redirect, no proxy, 12 seconds in
    all and 5 to connect, the TLS context with its roots and full verification */
 #define OPT(k,v) do{if(curl_easy_setopt(easy,k,v))goto finish;}while(0)
 OPT(10002,MOTD_URL);OPT(10018,"Unbound-UNC/MOTD1");OPT(20011,motd_receive);OPT(10001,(void*)0);
 OPT(52,0L);OPT(10004,"");OPT(13,12L);OPT(78,5L);
 OPT(210,(long)ctx);OPT(211,7L);
 #undef OPT
 motd_rc=perform(easy);
 if(!motd_rc)curl_easy_getinfo(easy,0x200002,&motd_http);
 finish:if(easy)curl_easy_cleanup(easy);if(ctx>=0)NSSLDestroyContext(ctx);if(net)OSDynLoad_Release(net);if(curl)OSDynLoad_Release(curl);
 /* F144: curl could not be set up, or its TLS failed (35 the handshake, 51 and 60 the certificate, 58, 59 and 77 its own TLS set-up):
    the engine's own TLS asks. A name that does not resolve, no connection or a timeout would end the same way there, and are left. */
 if(motd_rc<0||motd_rc==35||motd_rc==51||motd_rc==58||motd_rc==59||motd_rc==60||motd_rc==77)motd_own=motd_own_fetch();
}
static int motd_worker(int arg,void*p){
 (void)arg;(void)p;
 for(;;){motd_wait(motd_event);motd_fetch();__atomic_store_n(&motd_done,1,__ATOMIC_RELEASE);}
 return 0;
}
static int motd_start(void){
 if(!motd_started){
  if(!motd_core&&!motd_load("coreinit.rpl",&motd_core))return 0;
  if(!motd_sym(motd_core,"OSCreateThread",&motd_create)||!motd_sym(motd_core,"OSResumeThread",&motd_resume)||!motd_sym(motd_core,"OSInitEvent",&motd_init)||
     !motd_sym(motd_core,"OSSignalEvent",&motd_signal)||!motd_sym(motd_core,"OSWaitEvent",&motd_wait))return 0;
  motd_init(motd_event,0,1);
  if(!motd_create(motd_thread,motd_worker,0,0,motd_stack+sizeof(motd_stack),sizeof(motd_stack),20,7))return 0;
  motd_started=1;motd_resume(motd_thread);
 }
 __atomic_store_n(&motd_done,0,__ATOMIC_RELEASE);motd_signal(motd_event);
 return 1;
}
#else
static int motd_start(void);
#endif

/* ---- the answer (the main thread's side) ---- */
static int motd_state,motd_busy,motd_ack_read,motd_ack_unsaved;
static U32 motd_tries,motd_last,motd_stored;
static char motd_rev[MOTD_REV+1],motd_title[MOTD_TITLE+1],motd_body[MOTD_BODY+1],motd_acked[MOTD_REV+1],motd_status[160];

static char*motd_put(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*motd_dec(char*p,long v){char t[24];int i=0;unsigned long n=v<0?(unsigned long)-v:(unsigned long)v;if(v<0)*p++='-';do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}
static int motd_same(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
/* a revision: 1 to 16 digits, not all zero; its length, or 0 */
static U32 motd_revision(const char*s,U32 n){
 if(!n||n>MOTD_REV)return 0;
 int positive=0;for(U32 i=0;i<n;++i){if(s[i]<'0'||s[i]>'9')return 0;if(s[i]!='0')positive=1;}
 return positive?n:0;
}
/* 200's text into revision, headline and body. 0: not a message. */
static int motd_parse(const char*s,U32 n){
 U32 a=0;while(a<n&&s[a]!='\n')++a;
 if(a>=n||!motd_revision(s,a))return 0;
 U32 b=a+1;while(b<n&&s[b]!='\n')++b;
 U32 title=b-a-1;
 if(b>=n||!title||title>MOTD_TITLE)return 0;
 U32 body=n-b-1;
 if(!body||body>MOTD_BODY)return 0;
 for(U32 i=a+1;i<b;++i){unsigned char c=(unsigned char)s[i];if(c<0x20||c>0x7e||c=='^')return 0;}
 for(U32 i=b+1;i<n;++i){unsigned char c=(unsigned char)s[i];if((c<0x20&&c!='\n')||c>0x7e||c=='^')return 0;}
 for(U32 i=0;i<a;++i)motd_rev[i]=s[i];motd_rev[a]=0;
 for(U32 i=0;i<title;++i)motd_title[i]=s[a+1+i];motd_title[title]=0;
 for(U32 i=0;i<body;++i)motd_body[i]=s[b+1+i];motd_body[body]=0;
 return 1;
}
static void motd_publish(void);
/* The revision last acknowledged, read once the files can be reached; one that could not be written is tried again. */
static void motd_storage(void){
 if(!motd_ack_read){
  char text[MOTD_REV+2];int n=unc_profile_note_read(MOTD_NOTE,text,sizeof(text));
  if(n>=0){
   motd_ack_read=1;
   /* what the player acknowledged in this run, before the files could be read, stands */
   if(!motd_acked[0]&&n>0&&motd_revision(text,(U32)n)){for(int i=0;i<n;++i)motd_acked[i]=text[i];motd_acked[n]=0;}
  }
 }
 if(motd_ack_unsaved&&motd_ack_read){
  U32 n=0;while(motd_acked[n])++n;
  if(!unc_profile_note_write(MOTD_NOTE,motd_acked,n)){motd_ack_unsaved=0;++motd_stored;motd_publish();}
 }
}
static void motd_publish(void){
 static const char*const names[]={"idle","pending","none","ready","failed"};
 char*p=motd_put(motd_status,"state=");p=motd_put(p,names[motd_state]);p=motd_put(p," tries=");p=motd_dec(p,(long)motd_tries);
 p=motd_put(p," http=");p=motd_dec(p,motd_busy?0:motd_http);p=motd_put(p," rc=");p=motd_dec(p,motd_busy?0:motd_rc);
 if(!motd_busy&&motd_own){p=motd_put(p," own=");p=motd_dec(p,motd_own);}                       /* F144 */
 p=motd_put(p," revision=");p=motd_put(p,motd_state==MOTD_READY?motd_rev:"-");p=motd_put(p," acknowledged=");p=motd_put(p,motd_acked[0]?motd_acked:"-");
 p=motd_put(p," stored=");p=motd_dec(p,(long)motd_stored);if(motd_ack_unsaved)motd_put(p," unsaved");
 Dvar_SetFromStringByName("ub_unc_motd",motd_status);
}
static void motd_take(void){
 if(!motd_busy||!__atomic_load_n(&motd_done,__ATOMIC_ACQUIRE))return;
 motd_busy=0;
 if(motd_rc&&motd_own!=1)motd_state=MOTD_FAILED;        /* F144: own 1, the engine's own TLS fetched it: http and the text are its answer */
 else if(motd_http==204)motd_state=MOTD_NONE;
 else if(motd_http==200&&motd_used<=MOTD_RAW&&motd_parse(motd_raw,motd_used))motd_state=MOTD_READY;
 else motd_state=MOTD_FAILED;
 motd_publish();
}
static void motd_answer(char*out,U32 cap){
 const char*word=motd_busy?"pending":motd_state==MOTD_NONE?"none":motd_state==MOTD_FAILED?"failed":
                 motd_state==MOTD_READY?(motd_same(motd_rev,motd_acked)?"seen":"show"):"none";
 int message=!motd_busy&&motd_state==MOTD_READY;
 if(cap<8+MOTD_REV+MOTD_TITLE+MOTD_BODY+8){if(cap)*out=0;return;}
 char*p=motd_put(out,"motd\n");p=motd_put(p,word);*p++='\n';
 p=motd_put(p,message?motd_rev:"");*p++='\n';p=motd_put(p,message?motd_title:"");*p++='\n';motd_put(p,message?motd_body:"");
}
/* F138: where the request is not made. On Cemu, the request of a game that the game itself started (a switch between
   Multiplayer and Zombies) died inside the emulator's web library, at its first allocation (2026-11-30, twice). A console
   is not affected. An emulator is known by the support log having been written under content, which a console does not
   allow (diagnostic_log.c); a relaunch by the game's own dvar, which is -1 only in a game started from the system menu. */
extern int pc_log_on_content(void);extern void*Dvar_FindVar(const char*);extern int Dvar_GetInt(const void*);
static int motd_withheld(void){void*d;return pc_log_on_content()&&(d=Dvar_FindVar("wiiu_activeControllerOnRelaunch"))&&Dvar_GetInt(d)!=-1;}
/* The menu's request, answered into out. Main thread only (the element method checks). */
void unc_motd_request(const char*request,char*out,U32 cap){
 if(cap)*out=0;
 if(!Sys_IsMainThread())return;
 motd_storage();
 motd_take();
 if(motd_same(request,"motd")){
  U32 now=Sys_Milliseconds();
  if(!motd_busy&&(!motd_tries||now-motd_last>=MOTD_EVERY_MS)){
   motd_last=now;++motd_tries;
   if(motd_withheld()){motd_rc=-5;motd_own=0;motd_http=0;motd_state=MOTD_NONE;}                 /* F138 */
   else if(motd_start())motd_busy=1;else{motd_rc=-4;motd_own=0;motd_http=0;motd_state=MOTD_FAILED;}
   motd_publish();
  }
 }else if(request[0]=='m'&&request[1]=='o'&&request[2]=='t'&&request[3]=='d'&&request[4]=='_'&&request[5]=='a'&&request[6]=='c'&&request[7]=='k'&&request[8]=='|'){
  const char*rev=request+9;U32 n=0;while(rev[n])++n;
  /* only the revision that is on the screen can be closed */
  if(motd_revision(rev,n)&&!motd_busy&&motd_state==MOTD_READY&&motd_same(rev,motd_rev)&&!motd_same(rev,motd_acked)){
   for(U32 i=0;i<=n;++i)motd_acked[i]=rev[i];
   motd_ack_unsaved=1;motd_storage();motd_publish();
  }
 }else if(!motd_same(request,"motd_poll"))return;
 motd_answer(out,cap);
}
const char*unc_motd_status(void){return motd_status;}
