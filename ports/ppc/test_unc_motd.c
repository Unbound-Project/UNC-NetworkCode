/* Host test of unc_motd.c (F133): the message of the day's answer, its 60-second rule and its acknowledgement. The request
   itself (the thread, curl, TLS) is a stand-in here: the test says what came back. The linked PowerPC is not run here. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define UNC_MOTD_NO_TRANSPORT
#include "unc_motd.c"
static int main_thread=1,starts,start_ok=1;static U32 clock_ms=1000;
int Sys_IsMainThread(void){return main_thread;}
U32 Sys_Milliseconds(void){return clock_ms;}
static char dvar[200];
void Dvar_SetFromStringByName(const char*k,const char*v){assert(!strcmp(k,"ub_unc_motd")&&strlen(v)<sizeof(dvar));strcpy(dvar,v);}
/* F138: where the support log went and what the game says about how it was started */
static int on_content,relaunch=-1,relaunch_known=1;
int pc_log_on_content(void){return on_content;}
void*Dvar_FindVar(const char*n){assert(!strcmp(n,"wiiu_activeControllerOnRelaunch"));return relaunch_known?&relaunch:0;}
int Dvar_GetInt(const void*d){assert(d==&relaunch);return relaunch;}
static int motd_start(void){if(!start_ok)return 0;++starts;__atomic_store_n(&motd_done,0,__ATOMIC_RELEASE);return 1;}
/* the note file */
static char note[32];static int note_state=-2,note_reads,note_writes,write_ok=1;      /* -2: the files cannot be reached; 0: no note; else its length */
int unc_profile_note_read(const char*name,char*out,U32 cap){
 assert(!strcmp(name,"motd-ack-v1.txt")&&cap>=18);++note_reads;
 if(note_state<0)return -2;
 memcpy(out,note,(size_t)note_state);return note_state;
}
int unc_profile_note_write(const char*name,const char*text,U32 n){
 assert(!strcmp(name,"motd-ack-v1.txt")&&n&&n<=16);++note_writes;
 if(!write_ok)return -1;
 memcpy(note,text,n);note[n]=0;note_state=(int)n;return 0;
}
static char out[2560];
static const char*ask(const char*request){memset(out,'?',sizeof(out));unc_motd_request(request,out,sizeof(out));return out;}
/* what the thread would leave behind */
static void arrive(int rc,long http,const char*text){
 motd_rc=rc;motd_http=http;motd_used=(U32)strlen(text);assert(motd_used<=MOTD_RAW);memcpy(motd_raw,text,motd_used);
 __atomic_store_n(&motd_done,1,__ATOMIC_RELEASE);
}
static void arrive_bytes(const char*bytes,U32 n){motd_rc=0;motd_http=200;motd_used=n;memcpy(motd_raw,bytes,n);__atomic_store_n(&motd_done,1,__ATOMIC_RELEASE);}
static int refused(const char*text){clock_ms+=60000;ask("motd");arrive(0,200,text);return !strcmp(ask("motd_poll"),"motd\nfailed\n\n\n");}
int main(void){
 /* not the main thread: nothing; a word that is not a request: nothing; asked where it stands before any entry: no message */
 main_thread=0;assert(!ask("motd")[0]&&!starts);main_thread=1;
 assert(!ask("status")[0]&&!ask("")[0]&&!starts);
 assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&!starts);
 /* the menu was entered: one request; while it is out the menu is told so, and asking does not send another */
 assert(!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==1);
 assert(!strcmp(ask("motd_poll"),"motd\npending\n\n\n")&&!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==1);
 assert(strstr(dvar,"state=idle tries=1 http=0 rc=0 revision=- acknowledged=- stored=0"));
 /* 204: no announcement */
 arrive(0,204,"");assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&strstr(dvar,"state=none tries=1 http=204 rc=0"));
 /* entered again inside the minute: the last answer, no request; after it: a new one */
 clock_ms+=59999;assert(!strcmp(ask("motd"),"motd\nnone\n\n\n")&&starts==1);
 clock_ms+=1;assert(!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==2);
 /* 200: revision, headline, body; later line feeds stay in the body */
 arrive(0,200,"42\nWelcome to UNC Online\nFind a match in your favorite playlist,\nor join an open lobby.\n");
 assert(!strcmp(ask("motd_poll"),"motd\nshow\n42\nWelcome to UNC Online\nFind a match in your favorite playlist,\nor join an open lobby.\n"));
 assert(strstr(dvar,"state=ready tries=2 http=200 rc=0 revision=42 acknowledged=- stored=0"));
 /* closing it: only the revision on the screen, and only once; the files cannot be reached, so it is kept for this run */
 assert(strstr(ask("motd_ack|41"),"motd\nshow\n42\n")&&strstr(ask("motd_ack|4x"),"motd\nshow\n")&&strstr(ask("motd_ack|"),"motd\nshow\n")&&!note_writes);
 assert(strstr(ask("motd_ack|42"),"motd\nseen\n42\nWelcome to UNC Online\n")&&!note_writes&&strstr(dvar,"acknowledged=42 stored=0 unsaved"));
 assert(strstr(ask("motd_poll"),"motd\nseen\n42\n"));
 /* the files can be reached later and hold an older revision: what was closed in this run stands and is written */
 strcpy(note,"7");note_state=1;
 assert(strstr(ask("motd_poll"),"motd\nseen\n42\n")&&note_writes==1&&!strcmp(note,"42")&&strstr(ask("motd_ack|42"),"motd\nseen\n")&&note_writes==1);
 {int r=note_reads;ask("motd_poll");ask("motd_poll");assert(note_reads==r);}                 /* read once */
 assert(strstr(dvar,"acknowledged=42 stored=1")&&!strstr(dvar,"unsaved"));
 /* a new revision is shown although an older one was acknowledged; the write fails, and is tried again at the next request */
 clock_ms+=60000;ask("motd");arrive(0,200,"43\nSecond\nBody");
 assert(!strcmp(ask("motd_poll"),"motd\nshow\n43\nSecond\nBody"));
 write_ok=0;assert(strstr(ask("motd_ack|43"),"motd\nseen\n43\n")&&!strcmp(note,"42")&&strstr(dvar,"unsaved"));
 write_ok=1;assert(strstr(ask("motd_poll"),"motd\nseen\n43\n")&&!strcmp(note,"43")&&!strstr(dvar,"unsaved"));
 /* the same revision again later: still seen. Withdrawn (204): nothing */
 clock_ms+=60000;ask("motd");arrive(0,200,"43\nSecond\nBody");assert(strstr(ask("motd_poll"),"motd\nseen\n43\n"));
 clock_ms+=60000;ask("motd");arrive(0,204,"");assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&!strcmp(ask("motd_ack|43"),"motd\nnone\n\n\n"));
 /* F138: an emulator's relaunched game makes no request and is told there is no message; a console's relaunched game and an
    emulator's first game ask as before */
 {int s=starts;
  on_content=1;relaunch=4;clock_ms+=60000;assert(!strcmp(ask("motd"),"motd\nnone\n\n\n")&&starts==s&&strstr(dvar,"state=none")&&strstr(dvar,"http=0 rc=-5"));
  assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&starts==s);
  on_content=0;clock_ms+=60000;assert(!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==s+1);arrive(0,204,"");ask("motd_poll");
  on_content=1;relaunch=-1;clock_ms+=60000;assert(!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==s+2);arrive(0,204,"");ask("motd_poll");
  on_content=1;relaunch=4;relaunch_known=0;clock_ms+=60000;assert(!strcmp(ask("motd"),"motd\npending\n\n\n")&&starts==s+3);arrive(0,204,"");ask("motd_poll");
  on_content=0;relaunch=-1;relaunch_known=1;}
 /* what is not a message: a request that failed, another status, a redirect, and every malformed text */
 clock_ms+=60000;ask("motd");arrive(28,0,"");assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n")&&strstr(dvar,"state=failed")&&strstr(dvar,"rc=28"));
 clock_ms+=60000;ask("motd");arrive(0,301,"43\nSecond\nBody");assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n"));
 clock_ms+=60000;ask("motd");arrive(0,500,"");assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n"));
 assert(refused("")&&refused("44")&&refused("44\n")&&refused("44\nTitle")&&refused("44\nTitle\n")&&refused("\nTitle\nBody")&&refused("44\n\nBody"));
 assert(refused("0\nTitle\nBody")&&refused("000\nTitle\nBody")&&refused("4a\nTitle\nBody")&&refused("-4\nTitle\nBody")&&refused("12345678901234567\nTitle\nBody"));
 assert(refused("44\nTi^1tle\nBody")&&refused("44\nTitle\nBo^2dy")&&refused("44\nTitle\nBody\r\n")&&refused("44\nTi\ttle\nBody")&&refused("44\nTitle\nBo\x7f""dy")&&refused("44\r\nTitle\nBody"));
 {char t[700];
  strcpy(t,"44\n");memset(t+3,'T',65);strcpy(t+68,"\nBody");assert(refused(t));                             /* a headline of 65 */
  strcpy(t,"44\nTitle\n");memset(t+9,'b',481);t[490]=0;assert(refused(t));                                /* a body of 481 */
  strcpy(t,"1234567890123456\n");memset(t+17,'T',64);strcpy(t+81,"\n");memset(t+82,'b',480);t[562]=0;     /* the largest message there is */
  clock_ms+=60000;ask("motd");arrive(0,200,t);assert(strstr(ask("motd_poll"),"motd\nshow\n1234567890123456\nTTTT")&&strlen(out)==5+5+17+65+480);}
 /* a NUL inside the text */
 clock_ms+=60000;ask("motd");arrive_bytes("44\nTi\0le\nBody",13);assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n"));
 /* the request could not be started: failed, and asked again after the minute */
 start_ok=0;clock_ms+=60000;{int s=starts;assert(!strcmp(ask("motd"),"motd\nfailed\n\n\n")&&starts==s&&strstr(dvar,"rc=-4"));}
 start_ok=1;clock_ms+=60000;assert(!strcmp(ask("motd"),"motd\npending\n\n\n"));
 /* an answer buffer too small for the largest message gets nothing */
 {char small[64]="?";unc_motd_request("motd_poll",small,sizeof(small));assert(!small[0]);}
 /* F144: the engine's own TLS answered where curl's handshake failed (rc 35, own 1): its answer is the answer; where it failed
    too, the request failed and the log says why; and the day count the certificates' dates are checked with */
 arrive(0,204,"");ask("motd_poll");
 clock_ms+=60000;ask("motd");motd_own=1;arrive(35,200,"44\nOwn\nBody");
 assert(!strcmp(ask("motd_poll"),"motd\nshow\n44\nOwn\nBody")&&strstr(dvar,"state=ready")&&strstr(dvar,"http=200 rc=35 own=1 revision=44"));
 clock_ms+=60000;ask("motd");motd_own=1;arrive(35,204,"");assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&strstr(dvar,"state=none")&&strstr(dvar,"http=204 rc=35 own=1 revision=-"));
 clock_ms+=60000;ask("motd");motd_own=1062;arrive(35,0,"");assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n")&&strstr(dvar,"state=failed")&&strstr(dvar,"http=0 rc=35 own=1062 revision=-"));
 clock_ms+=60000;ask("motd");motd_own=1;arrive(35,200,"not a message");assert(!strcmp(ask("motd_poll"),"motd\nfailed\n\n\n"));
 clock_ms+=60000;ask("motd");motd_own=0;arrive(0,204,"");assert(!strcmp(ask("motd_poll"),"motd\nnone\n\n\n")&&!strstr(dvar,"own="));
 assert(motd_days(1970,1,1)==719528&&motd_days(2000,1,1)==719528+10957&&motd_days(2000,3,1)==719528+11017&&motd_days(2024,2,29)==719528+19782);
 assert(motd_days(2026,12,6)==719528+20793&&motd_days(2027,1,1)==motd_days(2026,12,31)+1&&motd_days(2028,3,1)==motd_days(2028,2,28)+2);
 assert(!strcmp(unc_motd_status(),dvar));
 puts("PASS: the message of the day (F133): one request per entry and per minute, 204 and 200 told apart, every malformed text refused, a revision shown until it is acknowledged, the acknowledgement kept in the run and written when the files can be reached");
 return 0;
}
