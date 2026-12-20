/* Host test of unc_chat.c (F131): the two chat server commands a Windows server sends, as the console's server-command hook has
   them. The game is stand-ins: the session, the game's localize routine and its message feed. The linked PowerPC is not run here. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "unc_chat.c"
volatile U32 active;static int link_session;int unc_link_session(void){return link_session;}
static const char*localized;static char asked[40],asked_text[200];static int asked_type=-1;
const char*native_localize_text(const char*text,const char*what,int type){
 assert(strlen(what)<sizeof(asked)&&strlen(text)<sizeof(asked_text));strcpy(asked,what);strcpy(asked_text,text);asked_type=type;return localized;
}
static const char*missing;static int lookups;
const char*native_string(const char*name){assert(*name);++lookups;return missing&&!strcmp(name,missing)?0:"text";}
static char feed[400];static int feed_local=-1,feeds;
void native_game_message(int local,const char*text){assert(strlen(text)<CHAT_MAX&&strlen(text)<sizeof(feed));strcpy(feed,text);feed_local=local;++feeds;}
static char status[64];
void Dvar_SetFromStringByName(const char*k,const char*v){assert(!strcmp(k,"ub_unc_chat")&&strlen(v)<sizeof(status));strcpy(status,v);}
static int give(int local,const char*letter,const char*text){const char*w[2]={letter,text};feed[0]=0;return unc_chat_command(local,2,w);}
/* the text G_SayTo builds */
#define LINE(colour,name,state,team,message) "\x14" "GAME_CHAT_MESSAGE" "\x15" colour "\x15" name "\x14" state "\x14" team "\x15" "^7" message
int main(void){
 const char*all=LINE("^8","Alex","GAME_PLAYING","","hello there"),*team=LINE("^9","Alex","GAME_DEAD","GAME_TEAM","push B");
 /* outside a UNC session: not taken, nothing asked of the game */
 assert(!give(0,"+",all)&&!give(0,"j",team)&&!feeds&&asked_type==-1&&!status[0]);
 /* in a join to a Windows host: the game's own localize, with the Windows client's labels, and the line in the message feed */
 active=1;localized="^8Alex^7: hello there";
 assert(give(2,"+",all)==1&&feeds==1&&feed_local==2&&!strcmp(feed,"^8Alex^7: hello there")&&!strcmp(asked,"chat message")&&!strcmp(asked_text,all)&&asked_type==0);
 localized="^9Alex^7 (Dead)(Team): push B";
 assert(give(0,"j",team)==1&&feeds==2&&!strcmp(feed,"^9Alex^7 (Dead)(Team): push B")&&!strcmp(asked,"team chat message")&&!strcmp(status,"2 0 0"));
 /* the escape character and every other control character are taken out; at most 127 characters */
 localized="a\x19" "b\x14" "c\n";assert(give(0,"+",all)==1&&!strcmp(feed,"abc"));
 {static char big[300];memset(big,'x',299);localized=big;assert(give(0,"+",all)==1&&strlen(feed)==CHAT_MAX-1);}
 /* the console's tables without the chat strings (nothing comes back, or an empty line): the line is put together from the literal parts */
 localized=0;assert(give(1,"+",all)==1&&feed_local==1&&!strcmp(feed,"^8Alex^7: ^7hello there"));
 localized="";assert(give(1,"j",team)==1&&!strcmp(feed,"(Team) ^9Alex^7: ^7push B")&&!strcmp(status,"6 2 0"));
 /* odd shapes: plain text, a name and a message only, references only (nothing to show: taken, not shown) */
 localized=0;assert(give(0,"+","just text")==1&&!strcmp(feed,"just text"));
 assert(give(0,"+","\x15" "Alex" "\x15" "hi")==1&&!strcmp(feed,"Alex^7: hi"));
 {int before=feeds;assert(give(0,"+","\x14" "GAME_CHAT_MESSAGE" "\x14" "GAME_DEAD")==1&&feeds==before&&give(0,"+","")==1&&feeds==before&&!strcmp(status,"8 4 2"));}
 /* a string the console does not have: the game's routine is not asked (it would show the reference's name), the line is put
    together; an empty reference (no team string) names nothing and is not looked up */
 localized="SHOULD NOT SHOW";missing="GAME_DEAD";asked_type=-1;
 assert(give(0,"j",team)==1&&asked_type==-1&&!strcmp(feed,"(Team) ^9Alex^7: ^7push B"));
 lookups=0;assert(give(0,"+",all)==1&&asked_type==0&&lookups==2&&!strcmp(feed,"SHOULD NOT SHOW"));       /* GAME_CHAT_MESSAGE and GAME_PLAYING; the empty one not */
 missing="GAME_CHAT_MESSAGE";asked_type=-1;assert(give(0,"+",all)==1&&asked_type==-1&&!strcmp(feed,"^8Alex^7: ^7hello there"));
 {static char longref[120];longref[0]=0x14;memset(longref+1,'A',100);asked_type=-1;missing=0;assert(give(0,"+",longref)==1&&asked_type==-1);}   /* a reference too long to be one */
 missing=0;
 /* a session UNC's rules apply to (this console hosting, say), with no join active */
 active=0;link_session=1;localized="^8Alex^7: gg";assert(give(0,"+",all)==1&&!strcmp(feed,"^8Alex^7: gg"));link_session=0;assert(!give(0,"+",all));
 /* only the two letters, alone in their word, with a text */
 active=1;
 {const char*w[2]={"+",all};int before=feeds;assert(!unc_chat_command(0,1,w)&&!unc_chat_command(0,2,0)&&!give(0,"++",all)&&!give(0,"f",all)&&!give(0,"J",all)&&!give(0,"",all)&&feeds==before);
  w[1]=0;assert(!unc_chat_command(0,2,w));w[0]=0;assert(!unc_chat_command(0,2,w));}
 puts("PASS: chat from the server (F131): say and say_team lines through the game's localize routine into the message feed, the Windows client's labels and limits; "
      "put together from the literal parts when the console's tables give nothing; only in a UNC session; nothing else taken");
 return 0;
}
