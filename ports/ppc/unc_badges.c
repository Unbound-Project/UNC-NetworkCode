/* UI1. Self-reported display hints only. No changes to rank, party packets,
 * config strings, directory data, migration, player names or command parsing. */
#include "port_target.h"
#include "endpoint.h"
#include "unc_badges.h"
extern volatile U32 active,stage,session_modes;
extern int join_local,primary_client(void),local_used(int),host_enabled(void);
extern int Sys_IsMainThread(void),is_server_running(void),native_local_slot(int),native_cg_client_num(int);
extern U8 client_ui[],native_lobby[],*host_clients;
extern int native_party_in(void *),native_party_host(void *),pc_party_follow_joined(void),party_xuid_local(unsigned long long);
extern void *Dvar_FindVar(const char *);
extern const char *Dvar_GetString(const void *);
extern void Dvar_SetFromStringByName(const char *,const char *);
extern void saved_info(char *,const char *,const char *),native_sv_send_command(int,int,const char *);
extern const char *native_info_value(const char *,const char *),*native_cl_config_string(int),*native_va(const char *,...);

enum { B_MAX=18,B_LINK=2,B_ONLINE=4,B_SV_STRIDE=0x4e100,B_USERINFO=0x730,
       B_TEST=0x40288,B_ACTIVE=5,B_RELIABLE=1,B_PLAYER=0x143,
       B_MAX_ENTRY=8,B_UID=22 };
static const char *const b_game[]={"","WIIU","PC","APK","NX","NX2","PS3","XBOX","X360","IOS","VITA"};
/* 'nx' is ambiguous in the directory. No conversion between the two namespaces. */
static const char *const b_directory[]={"","wiiu","pc","apk","android","nx2","switch","ps3","xbox",
                                       "x360","ios","vita","macos","mac","linux","lin","lhh"};
static int b_eq(const char *a,const char *b){
 if(!a||!b)return 0;
 while(*a&&*a==*b){++a;++b;}
 return *a==*b;
}
static U8 b_code(const char *s){
 for(U8 i=1;i<sizeof(b_game)/sizeof(*b_game);++i)if(b_eq(b_game[i],s))return i;
 return 0;
}
static int b_host(void){
 return !active&&(session_modes&B_LINK)&&!(session_modes&B_ONLINE)&&host_enabled()&&is_server_running();
}
static int b_join(void){return active&&stage==2&&!(session_modes&B_ONLINE);}

/* Mask 2 sites 021386e4 (connect/resend), 0213be78 and 0213c0bc (later userinfo).
 * Build after the original rank and map pack logic has run. The connect caller
 * copies into 1024 bytes, then adds protocol, netfieldchk, sessionmode, challenge,
 * invited, xuid, qport, migrating and via pc_info uncMigCap, uncMigToken, steamid.
 * Keep 320 bytes free even if all of those are sent. Never edit the native buffer. */
const char *unc_badge_userinfo(int local,int mask,const char *s){
 static char out[1024];
 if(mask!=2||(U32)local>=4||!s||!*s||!Sys_IsMainThread()||(session_modes&B_ONLINE))return s;
 if(active){
  if(!b_join()||local!=join_local||is_server_running())return s;
 }else{
  if(!(session_modes&B_LINK)||!is_server_running())return s;
  /* The first loopback connect can precede the next host_frame. */
  if(!host_enabled()){
   void *d=Dvar_FindVar("ub_unc_host");
   if(!d||!b_eq("1",Dvar_GetString(d)))return s;
  }
 }
 U32 n=0;
 while(n<sizeof(out)&&s[n])++n;
 if(n+sizeof("\\plat\\" UNC_PLAYER_ID)+320u>sizeof(out))return s;
 for(U32 i=0;i<=n;++i)out[i]=s[i];
 saved_info(out,"plat",UNC_PLAYER_ID);
 return out;
}

/* A successful listing join supplies just one host platform. Do not bind until
 * the party confirms one unique present remote host. A migration, removal,
 * duplicate, host change or departure permanently revokes that binding. */
typedef unsigned long long BadgeXuid;
static struct {U8 selected,bound,shown;U32 slot;BadgeXuid id;} b_party;
void unc_badge_select(const char *plat){
 b_party.bound=b_party.selected=0;
 if(plat)for(U8 i=1;i<sizeof(b_directory)/sizeof(*b_directory);++i)
  if(b_eq(b_directory[i],plat)){b_party.selected=i;break;}
}
static U32 b_read(const U8 *p){return *(const volatile U32 *)p;}
static BadgeXuid b_xuid(const U8 *p){return ((BadgeXuid)b_read(p+0x30)<<32)|b_read(p+0x34);}
static int b_confirm_party(void){
 if(!b_party.selected)return 0;
 if(!active||stage!=3||(session_modes&B_ONLINE)||!pc_party_follow_joined()||
    !native_party_in(native_lobby)||native_party_host(native_lobby)){
  if(b_party.bound||(active&&stage==2))unc_badge_select(0);
  return 0;
 }
 U32 slot=b_read(native_lobby+0x9408);
 if(slot>=B_MAX)goto lost;
 const U8 *row=native_lobby+0x208+320*slot;
 if(row[0]<2)goto lost;
 BadgeXuid id=b_xuid(row);
 if(!id||party_xuid_local(id))goto lost;
 if(b_party.bound&&(slot!=b_party.slot||id!=b_party.id))goto lost;
 for(U32 i=0;i<B_MAX;++i)if(i!=slot){
  const U8 *other=native_lobby+0x208+320*i;
  if(other[0]>=2&&b_xuid(other)==id)goto lost;
 }
 if(!b_party.bound){
  b_party.slot=slot;b_party.id=id;b_party.bound=1;
  /* Match the exact string produced by 023c8954..8974 for data.xuid.
   * No lossy round trip via Lua numbers. Publish the platform last. */
  if(b_party.shown)Dvar_SetFromStringByName("ub_unc_party_host_plat","");
  Dvar_SetFromStringByName("ub_unc_party_host_xuid",native_va("%lld",(long long)id));
  Dvar_SetFromStringByName("ub_unc_party_host_plat",b_directory[b_party.selected]);
  b_party.shown=1;
 }
 return 1;
lost:
 unc_badge_select(0);return 0;
}
static void b_party_frame(void){
 if(!b_confirm_party()&&b_party.shown){
  Dvar_SetFromStringByName("ub_unc_party_host_plat","");
  Dvar_SetFromStringByName("ub_unc_party_host_xuid","");
  b_party.shown=0;
 }
}

static char *b_put(char *p,const char *s){while(*s)*p++=*s++;return p;}
static char *b_entry(char *p,int i,char sep,U8 code){
 if(i>=10)*p++='1';
 *p++=(char)('0'+i%10);*p++=sep;
 return b_put(p,b_game[code]);
}

/* Server owns sv.clients and the reliable queue. Send one complete replacement
 * after a change, even when all surviving peers have unknown codes. A late
 * stream must be ACTIVE before delivery. Include local loopback so host and
 * remote seats use the same ordered config-string/command stream. */
static struct {U32 humans,dirty;U8 force,current[B_MAX],reported[B_MAX];} b_sv;
static U32 b_map_epoch;
static U8 b_report(int i,const char *info){
 return native_local_slot(i)?b_code(UNC_PLAYER_ID):info?b_code(native_info_value(info,"plat")):0;
}
void unc_badge_sv_info(int slot,const char *info){
 if((U32)slot>=B_MAX||!host_clients||!b_host())return;
 b_sv.reported[slot]=b_report(slot,info);
 b_sv.dirty|=1u<<slot;
}
void unc_badge_sv_new_game(void){
 b_sv.humans=b_sv.dirty=0;b_sv.force=1;
 for(int i=0;i<B_MAX;++i)b_sv.current[i]=b_sv.reported[i]=0;
 __atomic_fetch_add(&b_map_epoch,1,__ATOMIC_RELEASE);
}
void unc_badge_sv_gamestate(void){b_sv.force=1;}
void unc_badge_sv_tick(int count){
 if(!host_clients||(U32)(count-1)>=B_MAX||!b_host())return;
 U32 humans=0;
 for(int i=0;i<count;++i){
  const U8 *p=host_clients+(U32)i*B_SV_STRIDE;
  if(b_read(p)==B_ACTIVE&&!b_read(p+B_TEST))humans|=1u<<i;
 }
 int changed=b_sv.force||humans!=b_sv.humans;
 if(!changed&&!b_sv.dirty)return;
 for(int i=0;i<B_MAX;++i){
  U32 bit=1u<<i;
  U8 code=0;
  if(humans&bit){
   /* Fresh read on admission, including clients staged before host_enabled. */
   if(b_sv.force||!(b_sv.humans&bit))
    code=b_report(i,(const char *)(host_clients+(U32)i*B_SV_STRIDE+B_USERINFO));
   else code=(b_sv.dirty&bit)?b_sv.reported[i]:b_sv.current[i];
  }
  if(code!=b_sv.current[i]){changed=1;b_sv.current[i]=code;}
 }
 b_sv.humans=humans;b_sv.dirty=b_sv.force=0;
 if(!changed||!humans)return;
 char cmd[7+B_MAX*B_MAX_ENTRY],*p=b_put(cmd,"t6plat");
 for(int i=0;i<count;++i)if(b_sv.current[i]){
  *p++=' ';p=b_entry(p,i,' ',b_sv.current[i]);
 }
 *p=0;
 for(int i=0;i<count;++i)if(humans&(1u<<i))native_sv_send_command(i,B_RELIABLE,cmd);
}

/* Main client side. No network text is copied into dvars or issued as a
 * command. Distinguish an unknown alphanumeric ID (omit that seat) from a
 * broken table (reject the entire message without disturbing the old one). */
static int b_parse(int argc,const char *const *argv,U8 out[B_MAX]){
 if(argc<1||argc>1+2*B_MAX||!(argc&1)||!argv||!b_eq("t6plat",argv[0]))return 0;
 U32 seen=0;
 for(int i=0;i<B_MAX;++i)out[i]=0;
 for(int k=1;k<argc;k+=2){
  const char *s=argv[k],*v=argv[k+1];
  if(!s||*s<'0'||*s>'9'||!v||!*v)return 0;
  int slot=*s-'0';
  if(s[1]){
   if(slot!=1||s[1]<'0'||s[1]>'7'||s[2])return 0;
   slot=10+s[1]-'0';
  }
  if(seen&(1u<<slot))return 0;
  seen|=1u<<slot;
  for(int j=0;v[j];++j)
   if(j>=4||!((v[j]>='A'&&v[j]<='Z')||(v[j]>='a'&&v[j]<='z')||(v[j]>='0'&&v[j]<='9')))return 0;
  out[slot]=b_code(v);
 }
 return 1;
}
static struct {
 U8 code[B_MAX],display[B_MAX],dirty,started;
 U32 epoch,mask,own;
 char uid[B_MAX][B_UID];
} b_cl;
static void b_clear(void){
 b_cl.mask=0;b_cl.dirty=1;
 for(int i=0;i<B_MAX;++i){b_cl.code[i]=0;b_cl.uid[i][0]=0;}
}
void unc_badge_reset(void){
 unc_badge_select(0);
 b_clear();
}
static void b_generation(void){
 U32 epoch=__atomic_load_n(&b_map_epoch,__ATOMIC_ACQUIRE);
 if(epoch!=b_cl.epoch){b_clear();b_cl.epoch=epoch;}
}
static int b_ready(int local){
 if((U32)local>=4||local!=primary_client())return 0;
 U32 state=b_read(client_ui+(U32)local*0x464+8);
 return (state==9||state==10)&&((b_join()&&local==join_local)||b_host());
}
/* Player config strings begin with the XUID. Bind to its exact first
 * token, independent of name, team, clan, rank and sorted position. */
static int b_ident(int slot,char *uid){
 const char *s=native_cl_config_string(B_PLAYER+slot);
 if(!s)return 0;
 U32 i=0;int not_zero=0;
 for(;*s&&*s!=' ';++s){
  if(i>=B_UID-1)return 0;
  char c=*s;
  if((c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f'))not_zero|=c!='0';
  else if(!(c=='-'&&!i)&&!((c=='x'||c=='X')&&i==1&&uid[0]=='0'))return 0;
  uid[i++]=c;
 }
 uid[i]=0;
 return not_zero;
}
int unc_badge_command(int local,int count,const char *const *words){
 if(count<=0||!words||!b_eq("t6plat",words[0])||!b_ready(local))return 0;
 U8 next[B_MAX];
 if(!b_parse(count,words,next))return 1;
 b_generation();
 b_clear();
 for(int i=0;i<B_MAX;++i)if(next[i]){
  if(!b_ident(i,b_cl.uid[i]))b_cl.uid[i][0]=0;
  b_cl.code[i]=next[i];b_cl.mask|=1u<<i;
 }
 return 1;
}
static void b_display(U32 own){
 int changed=!b_cl.started;
 for(int i=0;i<B_MAX;++i){
  U8 code=(own&(1u<<i))?b_code(UNC_PLAYER_ID):b_cl.code[i];
  if(code!=b_cl.display[i]){changed=1;b_cl.display[i]=code;}
 }
 b_cl.started=1;b_cl.dirty=0;b_cl.own=own;
 if(!changed)return;
 char out[1+B_MAX*B_MAX_ENTRY],*p=out;
 for(int i=0;i<B_MAX;++i)if(b_cl.display[i]){
  p=b_entry(p,i,'=',b_cl.display[i]);*p++=';';
 }
 *p=0;Dvar_SetFromStringByName("ub_unc_platforms",out);
}
void unc_badge_frame(void){
 b_party_frame();
 b_generation();
 if(!active&&!host_enabled()&&!b_cl.dirty&&!b_cl.mask&&!b_cl.own&&b_cl.started)return;
 if(!b_ready(primary_client())){
  if(b_cl.mask)b_clear();
  b_display(0);
  return;
 }
 U32 own=0;
 for(int j=0;j<4;++j)if(b_read(client_ui+(U32)j*0x464+8)==10&&local_used(j)){
  int seat=native_cg_client_num(j);
  if((U32)seat<B_MAX)own|=1u<<seat;
 }
 if(b_cl.mask)for(int i=0;i<B_MAX;++i)if(b_cl.mask&(1u<<i)){
  char now[B_UID];
  /* If command and initial config arrived together, allow one main-frame
   * bind. Never carry unresolved data to a later occupant. */
  if(!b_ident(i,now)||(b_cl.uid[i][0]&&!b_eq(b_cl.uid[i],now))){
   b_cl.code[i]=0;b_cl.mask&=~(1u<<i);b_cl.uid[i][0]=0;
  }else if(!b_cl.uid[i][0])*b_put(b_cl.uid[i],now)=0;
 }
 b_display(own);
}
