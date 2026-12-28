/* F148. The UNC host chooses the profile. Only the owner can change the saved
   preference. A direct join has no trusted lobby until the first game state. */
#include "schema.h"
#include "unc_loader_policy.h"
extern volatile U32 active,session_modes,stage;
extern int join_local,host_enabled(void),unc_local_unlock(void),native_party_in(void*),native_party_host(void*);
extern U8 native_lobby[],client_ui[];
extern const char *native_cl_config_string(int),*native_info_value(const char*,const char*),*mm_dvar_text(const void*);
extern void *Dvar_FindVar(const char*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern int unc_zm_match_self(void),unc_zm_match_stat(int,int);
extern U32 Sys_Milliseconds(void);
enum {SYS_LINK=2,ONLINE=4,ZM=16,PRIMED=9,HOST_NUM=0x9408,MEMBERS=0x208,STRIDE=320,FLAGS=0x114};
static int inherited;
static U32 read32(const U8 *p){return *(const volatile U32*)p;}
static const char *value(const char *key){
 void *d=Dvar_FindVar(key);
 const char*s=d?mm_dvar_text(d):0;
 return s?s:"";
}
static int one(const char*s){return s&&s[0]=='1'&&!s[1];}
static const char *system_info(void){
 if(!active||stage!=2||(session_modes&ONLINE)||(U32)join_local>=4||
    read32(client_ui+join_local*0x464+8)<PRIMED)return 0;
 const char*s=native_cl_config_string(1);
 return s&&*s?s:0;
}
int unc_version_current(void){
 const char*s=system_info();
 return s&&one(native_info_value(s,"uncVer"));
}
int unc_legacy_host(void){
 const char*s=system_info();
 if(!s)return 0;
 const char*v=native_info_value(s,"uncVer");
 return v&&!*v;
}
int unc_match_modified(void){
 return unc_resident_modified()||*value("fs_game");
}
static int lobby_flag(void){
 if(!native_party_in(native_lobby)||native_party_host(native_lobby))return 0;
 U32 host=read32(native_lobby+HOST_NUM);
 if(host>=18)return 0;
 const U8*m=native_lobby+MEMBERS+host*STRIDE;
 return read32(m)>=2&&(read32(m+FLAGS)&0x80)!=0;
}
extern int unc_public_mm_host(void);
int unc_effective_unlock(void){
 if(session_modes&(ZM|ONLINE))return 0;
 if(active){
  const char*s=system_info();
  if(inherited)return 1;
  if(s){
   const char*v=native_info_value(s,"uncUnlock");
   if(v&&*v)return one(v);
  }
  return lobby_flag();
 }
 if(unc_public_mm_host())return 0;
 if(host_enabled()||one(value("ub_unc_host")))return unc_local_unlock();
 /* Native System Link can be selected before a party exists. UNC's home
    menu also runs in this mode and must keep its own selection. */
 if((session_modes&SYS_LINK)&&!one(value("ub_unc_home")))return 1;
 return unc_local_unlock();
}
void unc_policy_leave(void){inherited=0;}
void unc_policy_migrate(void){inherited=unc_effective_unlock();}

static char* decimal(char*p,U32 n){
 char stack[10];int i=0;
 do{stack[i++]=(char)('0'+n%10);n/=10;}while(n);
 while(i)*p++=stack[--i];*p=0;return p;
}
static void publish_zm(void){
 static char old[148];
 char buf[sizeof old],*p=buf;int slot=unc_zm_match_self();
 if((U32)slot<18){
  p=decimal(p,slot);
  for(int i=1;i<=12;++i){
   int count=unc_zm_match_stat(slot,i);
   *p++=',';p=decimal(p,count>0?(U32)count:0);
  }
 }
 *p=0;
 U32 n=0;while(buf[n]&&buf[n]==old[n])++n;
 if(old[n]==buf[n])return;
 for(n=0;n<=(U32)(p-buf);++n)old[n]=buf[n];
 Dvar_SetFromStringByName("ub_unc_zm_row",buf);
}
void unc_policy_frame(void){
 static int last=-1,role=-1;
 static U32 last_zm;
 int current=unc_effective_unlock();
 int who=active?1:(host_enabled()||one(value("ub_unc_host")))?2:0;
 if(current!=last){last=current;Dvar_SetFromStringByName("ub_unc_effective_unlock",current?"1":"0");}
 if(role!=who){role=who;Dvar_SetFromStringByName("ub_unc_role",who==1?"guest":who==2?"host":"");}
 U32 now=Sys_Milliseconds();
 if(now-last_zm>=500){last_zm=now;publish_zm();}
}
