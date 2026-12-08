/* F131: text chat from the match's server, shown on the console.

   A Windows player types say or say_team. The server (the Windows host, or this console as host: its own G_Say 0x022d0160
   and G_SayTo 0x022cffa8 are in the binary) sends every listener one reliable server command (G_SayTo):
       +  "<text>"     everybody's chat
       j  "<text>"     team chat
   where <text> is a localized message: \x14 starts a string reference, \x15 a literal part:
       \x14GAME_CHAT_MESSAGE \x15<team colour> \x15<name> \x14<GAME_PLAYING | GAME_DEAD | GAME_SPECTATOR> \x14<team string> \x15^<colour><message>

   The Windows client handles both in CG_DeployServerCommand: SEH_LocalizeTextMessage(text, "chat message" or "team chat
   message", LOCMSG_SAFE), at most 127 characters, CG_RemoveChatEscapeChar (0x19), CG_AddToTeamChat. The console's
   CG_DeployServerCommand 0x020c92c8 has no case for either letter and no chat window: the line was dropped. Here the same
   steps run with the console's own SEH_LocalizeTextMessage 0x02489840, and the line goes to the game's message feed
   (CG_GameMessage 0x0206a2ec, where the console's own "f" command puts a localized line). The console never showed chat, so
   its string tables may not hold the chat strings: each reference is looked up first (SEH_StringEd_GetString), and with one
   missing, or nothing back from the routine, the line is put together from the literal parts: name, message.

   Only in a UNC session (a join to a Windows host, or a session UNC's rules apply to). Anywhere else the command goes to the
   game's handler as before. Called from unc_cg_deploy (unc_award.c), the client's server-command hook. Receive only: the
   console has no way to type a line. */
typedef unsigned char U8;
typedef unsigned U32;
enum{CHAT_MAX=128,LOCMSG_SAFE=0,REF=0x14,LITERAL=0x15,ESCAPE=0x19};
extern volatile U32 active;                                                    /* direct.c: a session with a Windows host */
extern int unc_link_session(void);                                             /* unc_profile.c */
extern const char*native_localize_text(const char*,const char*,int);          /* SEH_LocalizeTextMessage */
extern const char*native_string(const char*);                                  /* SEH_StringEd_GetString 0x02489248: a reference's text, or 0 */
extern void native_game_message(int,const char*);                             /* CG_GameMessage */
extern void Dvar_SetFromStringByName(const char*,const char*);
static U32 shown,composed,empty;      /* lines shown; of those, put together here; lines with nothing to show */
static char*put(char*d,char*end,const char*s,U32 n){for(U32 i=0;i<n&&d<end;++i)*d++=s[i];return d;}
/* name: message, from the literal parts of the server's text (the last is "^<colour><message>", the one before it the name,
   the one before that the name's colour). Text with no parts at all is shown as it is. */
static void compose(char*out,const char*raw,int team){
 const char*part[8];U32 size[8],parts=0;char*d=out,*end=out+CHAT_MAX-1;const char*p=raw;
 while(*p){
  int literal=*p!=REF;const char*a=*p==REF||*p==LITERAL?p+1:p,*e=a;
  while(*e&&*e!=REF&&*e!=LITERAL)++e;
  if(literal&&e>a&&parts<8){part[parts]=a;size[parts]=(U32)(e-a);++parts;}
  p=e;
 }
 if(team)d=put(d,end,"(Team) ",7);
 if(parts>=3){d=put(d,end,part[parts-3],size[parts-3]);d=put(d,end,part[parts-2],size[parts-2]);d=put(d,end,"^7: ",4);d=put(d,end,part[parts-1],size[parts-1]);}
 else if(parts==2){d=put(d,end,part[0],size[0]);d=put(d,end,"^7: ",4);d=put(d,end,part[1],size[1]);}
 else if(parts==1)d=put(d,end,part[0],size[0]);
 else d=out;
 *d=0;
}
/* does the console have every string the text refers to? (an empty reference names nothing) */
static int known(const char*raw){
 for(const char*p=raw;*p;){
  int ref=*p==REF;const char*a=*p==REF||*p==LITERAL?p+1:p,*e=a;char name[64];U32 n=0;
  while(*e&&*e!=REF&&*e!=LITERAL)++e;
  if(ref&&e>a){
   if((U32)(e-a)>=sizeof(name))return 0;
   for(;a+n<e;++n)name[n]=a[n];
   name[n]=0;
   if(!native_string(name))return 0;
  }
  p=e;
 }
 return 1;
}
static void publish(void){
 char b[40],*p=b;const U32 v[3]={shown,composed,empty};
 for(int i=0;i<3;++i){char t[12];int n=0;U32 x=v[i];do{t[n++]=(char)('0'+x%10);x/=10;}while(x);while(n)*p++=t[--n];*p++=i<2?' ':0;}
 Dvar_SetFromStringByName("ub_unc_chat",b);
}
/* A server command as the hook has it: w[0] the letter, w[1] the text. 1: it was a chat line of a UNC session, shown or not;
   the game's handler, which knows neither letter, does not get it. */
int unc_chat_command(int local,int count,const char*const*w){
 char text[CHAT_MAX];const char*s;U32 n=0,k=0;int team;
 if(count<2||!w||!w[0]||!w[1]||w[0][1]||(w[0][0]!='+'&&w[0][0]!='j'))return 0;
 if(!active&&!unc_link_session())return 0;
 team=w[0][0]=='j';
 /* the game's routine only where the console's tables hold every string the text names: with one missing it would show the
    reference's name in the line, or nothing */
 s=known(w[1])?native_localize_text(w[1],team?"team chat message":"chat message",LOCMSG_SAFE):0;
 if(s&&*s){for(;n<CHAT_MAX-1&&s[n];++n)text[n]=s[n];text[n]=0;}
 else{compose(text,w[1],team);++composed;}
 /* CG_RemoveChatEscapeChar, and no other control character reaches the message feed */
 for(n=0;text[n];++n)if((U8)text[n]>=32&&(U8)text[n]!=ESCAPE)text[k++]=text[n];
 text[k]=0;
 if(k){native_game_message(local,text);++shown;}else{++empty;if(!s||!*s)--composed;}
 publish();
 return 1;
}
