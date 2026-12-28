/* Appended to staged test_userinfo.c, using its own native stubs. */
#include <stdarg.h>
#include "unc_badges.c"
static int on,requested,in_party,joined,own_party,reads_sv;
static int local_seat[4]={0,-1,-1,-1};
static char sv[B_MAX*B_SV_STRIDE] __attribute__((aligned(4)));
U8 *host_clients=(U8*)sv;
U8 native_lobby[0x9600] __attribute__((aligned(4)));
static char table[180],party_id[30],party_platform[20],wire[200];
static const char *ids[B_MAX];
static U32 writes_b,sends_b,recipients;
static void record_badge(const char *k,const char *v){
 if(!strcmp(k,"ub_unc_platforms")){assert(strlen(v)<sizeof table);strcpy(table,v);++writes_b;}
 if(!strcmp(k,"ub_unc_party_host_plat")){assert(strlen(v)<sizeof party_platform);strcpy(party_platform,v);}
 if(!strcmp(k,"ub_unc_party_host_xuid")){assert(strlen(v)<sizeof party_id);strcpy(party_id,v);}
}
int primary_client(void){return 0;}
int local_used(int j){return local_seat[j]>=0;}
int native_cg_client_num(int j){assert(local_used(j));return local_seat[j];}
int native_local_slot(int n){return n==0;}
int host_enabled(void){return on;}
int native_party_in(void *p){assert(p==native_lobby);return in_party;}
int native_party_host(void *p){assert(p==native_lobby);return own_party;}
int pc_party_follow_joined(void){return joined;}
int party_xuid_local(unsigned long long x){return x==42;}
void *Dvar_FindVar(const char *s){assert(!strcmp(s,"ub_unc_host"));return &requested;}
const char *Dvar_GetString(const void *k){assert(k==&requested);return requested?"1":"0";}
const char *native_va(const char *fmt,...){
 static char out[80];va_list ap;va_start(ap,fmt);vsnprintf(out,sizeof out,fmt,ap);va_end(ap);return out;
}
void native_sv_send_command(int n,int reliable,const char *s){
 assert((U32)n<B_MAX&&reliable==B_RELIABLE&&strlen(s)<sizeof wire);
 assert(!strncmp(s,"t6plat",6));++sends_b;recipients|=1u<<n;strcpy(wire,s);
}
const char *native_info_value(const char *s,const char *k){
 assert(!strcmp(k,"plat"));++reads_sv;
 return !strncmp(s,"\\plat\\",6)?s+6:"";
}
const char *native_cl_config_string(int i){assert((U32)(i-B_PLAYER)<B_MAX);return ids[i-B_PLAYER];}
static void status_ui(int i,U32 v){*(U32*)(client_ui+i*0x464+8)=v;}
static void test_connect(void){
 strcpy(source,"\\name\\test");session_modes=B_LINK;active=1;stage=2;
 rank_token="ur1.5.1";
 const char *s=unc_client_info_string(0,2);
 assert(strstr(s,"\\availableMapPackFlags\\34\\uncRank\\ur1.5.1\\plat\\WIIU"));
 assert(!strcmp(source,"\\name\\test"));
 assert(!strcmp(s,unc_client_info_string(0,2))); /* resend */
 session_modes|=16;
 assert(!strcmp(unc_client_info_string(0,2),"\\name\\test\\plat\\WIIU"));
 active=0;running=1;
 assert(unc_client_info_string(0,2)==source);
 requested=1;
 assert(!strcmp(unc_client_info_string(0,2),"\\name\\test\\plat\\WIIU"));
 requested=0;on=1;session_modes=B_LINK;
 assert(!strcmp(unc_client_info_string(1,2),"\\name\\test\\plat\\WIIU"));
 session_modes|=B_ONLINE;assert(unc_client_info_string(0,2)==source);
 session_modes=B_LINK;
 memset(source,'a',695);source[695]=0;assert(unc_client_info_string(0,2)==source);
 source[693]=0;assert(strstr(unc_client_info_string(0,2),"\\plat\\WIIU"));
 active=1;on=running=0;
}
static void test_party(void){
 unc_badge_reset();stage=3;session_modes=B_LINK;
 *(U32*)(native_lobby+0x9408)=1;
 U8 *m=native_lobby+0x208+320;
 m[0]=2;*(U32*)(m+0x30)=0x200000;*(U32*)(m+0x34)=1;
 unc_badge_select("switch");unc_badge_frame();assert(!party_platform[0]);
 joined=in_party=1;
 unc_badge_frame();assert(!strcmp(party_platform,"switch")&&!strcmp(party_id,"9007199254740993"));
 *(U32*)(m+0x34)=3;
 unc_badge_frame();assert(!*party_platform&&!*party_id);
 *(U32*)(m+0x34)=1;unc_badge_frame();assert(!*party_platform);
 unc_badge_select("nx");unc_badge_frame();assert(!*party_platform);
 unc_badge_select("PC");unc_badge_frame();assert(!*party_platform);
 unc_badge_select("pc");unc_badge_frame();assert(!strcmp(party_platform,"pc"));
 memcpy(m+320,m,320);unc_badge_frame();assert(!*party_platform);
 m[320]=0;unc_badge_frame();assert(!*party_platform);
 *(U32*)(m+0x30)=0;*(U32*)(m+0x34)=42;
 unc_badge_select("wiiu");unc_badge_frame();assert(!*party_platform);
 *(U32*)(m+0x30)=0x80000000u;*(U32*)(m+0x34)=0;
 unc_badge_select("macos");unc_badge_frame();assert(!strcmp(party_id,"-9223372036854775808"));
 stage=2;unc_badge_frame();assert(!*party_platform&&!*party_id);
 stage=3;unc_badge_frame();assert(!*party_platform);
 stage=2;
}
static void test_reader(void){
 const char *cmd[]={"t6plat","0","PC","1","APK","17","NX2","4","UNK"};
 ids[0]="1 local";ids[1]="0123456789abcdef 4 rank";ids[17]="-1234567890000000123 ok";
 assert(!unc_badge_command(0,9,cmd));status_ui(0,10);
 assert(!unc_badge_command(1,9,cmd));
 session_modes=B_LINK|16;assert(unc_badge_command(0,9,cmd));unc_badge_frame();
 assert(!strcmp(table,"0=WIIU;1=APK;17=NX2;"));
 U32 before=writes_b;
 for(int n=0;n<300;++n)unc_badge_frame();
 assert(writes_b==before);
 const char *bad[]={"t6plat","0","PC","2","NX"};
 const char *slots[]={"18","-1","1;","01","","0","999999","1x",0};
 for(U32 i=0;i<sizeof(slots)/sizeof(*slots);++i){
  bad[3]=slots[i];assert(unc_badge_command(0,5,bad));unc_badge_frame();assert(writes_b==before);
 }
 bad[3]="2";
 const char *codes[]={"12345","","A;","PC ","\\PC",0};
 for(U32 i=0;i<sizeof(codes)/sizeof(*codes);++i){
  bad[4]=codes[i];assert(unc_badge_command(0,5,bad));unc_badge_frame();assert(writes_b==before);
 }
 assert(unc_badge_command(0,4,bad));assert(unc_badge_command(0,39,bad));unc_badge_frame();assert(writes_b==before);
 ids[1]="0123456789abcdef changed name";unc_badge_frame();assert(writes_b==before);
 ids[1]="0123456789abcdee new occupant";unc_badge_frame();assert(!strcmp(table,"0=WIIU;17=NX2;"));
 ids[17]="";unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 ids[17]="abcd peer";unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 assert(unc_badge_command(0,9,cmd));unc_badge_frame();assert(strstr(table,"17=NX2;"));
 assert(unc_badge_command(0,3,cmd));unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 for(U32 i=1;i<sizeof(b_game)/sizeof(*b_game);++i){
  cmd[4]=b_game[i];assert(unc_badge_command(0,5,cmd));unc_badge_frame();
  char expected[40];sprintf(expected,"0=WIIU;1=%s;",b_game[i]);assert(!strcmp(table,expected));
 }
 cmd[4]="UNK";assert(unc_badge_command(0,5,cmd));unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 cmd[4]="VITA";ids[1]="";assert(unc_badge_command(0,5,cmd));unc_badge_frame();
 ids[1]="aa";unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 assert(unc_badge_command(0,5,cmd));unc_badge_frame();assert(strstr(table,"1=VITA;"));
 unc_badge_reset();unc_badge_frame();assert(!strcmp(table,"0=WIIU;"));
 assert(unc_badge_command(0,5,cmd));unc_badge_frame();unc_badge_sv_new_game();unc_badge_frame();
 assert(!strcmp(table,"0=WIIU;"));
 status_ui(0,0);unc_badge_frame();assert(!*table);
}
static void seat(int i,int status,int bot,const char *code){
 U8 *s=host_clients+i*B_SV_STRIDE;*(U32*)s=status;*(U32*)(s+B_TEST)=bot;
 sprintf((char*)s+B_USERINFO,"\\plat\\%s",code);
 unc_badge_sv_info(i,(const char*)s+B_USERINFO);
}
static void test_sender(void){
 active=0;session_modes=B_LINK|16;on=running=1;status_ui(0,10);
 unc_badge_sv_new_game();
 seat(0,5,0,"PC");seat(1,4,0,"APK");seat(2,5,1,"NX");seat(3,5,0,"WIIU;cmd");
 unc_badge_sv_tick(8);
 assert(sends_b==2&&recipients==9&&!strcmp(wire,"t6plat 0 WIIU"));
 int calls=reads_sv;
 for(int i=0;i<300;++i)unc_badge_sv_tick(8);
 assert(sends_b==2&&reads_sv==calls);
 seat(1,5,0,"APK");unc_badge_sv_tick(8);assert(sends_b==5&&!strcmp(wire,"t6plat 0 WIIU 1 APK"));
 seat(1,5,0,"APK");unc_badge_sv_tick(8);assert(sends_b==5);
 seat(1,5,0,"PS3");unc_badge_sv_tick(8);assert(sends_b==8&&!strcmp(wire,"t6plat 0 WIIU 1 PS3"));
 const char *stream[]={"t6plat","0","WIIU","1","PS3"};
 assert(unc_badge_command(0,5,stream));unc_badge_frame();assert(!strcmp(table,"0=WIIU;1=PS3;"));
 seat(1,0,0,"PS3");unc_badge_sv_tick(8);assert(sends_b==10&&!strcmp(wire,"t6plat 0 WIIU"));
 seat(1,5,0,"");unc_badge_sv_tick(8);assert(sends_b==13&&!strcmp(wire,"t6plat 0 WIIU"));
 unc_badge_sv_gamestate();unc_badge_sv_tick(8);assert(sends_b==16);
 session_modes=B_LINK;
 for(int i=0;i<18;++i)seat(i,5,0,"WIIU");
 recipients=0;unc_badge_sv_tick(18);
 assert(sends_b==34&&recipients==0x3ffff&&strlen(wire)==140);
 char *t=strtok(wire," ");int n=0;const char *words[37];
 while(t){assert(n<37);words[n++]=t;t=strtok(0," ");}
 assert(n==37);
 for(int i=0;i<18;++i)ids[i]="AA55 known";
 assert(unc_badge_command(0,n,words));unc_badge_frame();assert(strlen(table)==134&&strstr(table,"17=WIIU;"));
 on=0;unc_badge_frame();assert(!*table);
}
int main(void){
 assert(!original_packs());
 test_connect();test_party();test_reader();test_sender();
 puts("PASS: UI1 userinfo/MP/ZM/loopback, party signed XUID binding, host change, stale and unknowns, bounded t6plat, seat retirement, map reset, bot filtering, disconnect, late joins, no-op frames, full 18-seat stream");
 return 0;
}
