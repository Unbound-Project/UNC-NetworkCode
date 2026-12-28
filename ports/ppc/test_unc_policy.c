#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _MSC_VER
// The fixture runs on one thread. Its simulated loader never writes concurrently.
#define __atomic_load_n(address, order) (*(address))
#endif
#include "unc_policy.c"
volatile unsigned char native_mod_current[128],native_mod_zone[256];
volatile unsigned native_mod_pack[2];
volatile U32 active,session_modes,stage;
int join_local;
_Alignas(4) U8 native_lobby[0xb400];
_Alignas(4) U8 client_ui[0x1200];
static int party,leader,preference,hosting,now,slot=-1,writes;
static const char *home="1",*host="",*mod="",*info="",*ver="",*flag="";
static char row[148],role_text[12];
void *Dvar_FindVar(const char *k){
 if(!strcmp(k,"ub_unc_home"))return (void*)home;
 if(!strcmp(k,"ub_unc_host"))return (void*)host;
 if(!strcmp(k,"fs_game"))return (void*)mod;
 assert(0);return 0;
}
const char *mm_dvar_text(const void*v){return v;}
void Dvar_SetFromStringByName(const char*k,const char*v){
 assert(strcmp(k,"ub_unc_unlock_all"));
 if(!strcmp(k,"ub_unc_zm_row")){++writes;strcpy(row,v);}
 else if(!strcmp(k,"ub_unc_role"))strcpy(role_text,v);
 else assert(!strcmp(k,"ub_unc_effective_unlock"));
}
int native_party_in(void*p){assert(p==native_lobby);return party;}
int native_party_host(void*p){assert(p==native_lobby);return leader;}
static int public_mm;int unc_public_mm_host(void){return public_mm;}
int unc_local_unlock(void){return preference;}
int host_enabled(void){return hosting;}
U32 Sys_Milliseconds(void){return now;}
const char*native_cl_config_string(int i){assert(i==1);return info;}
const char*native_info_value(const char*s,const char*k){
 assert(s==info);return !strcmp(k,"uncVer")?ver:flag;
}
int unc_zm_match_self(void){return slot;}
int unc_zm_match_stat(int c,int i){assert(c==slot&&i>=1&&i<=12);return i;}
static void set32(U8*p,U32 n){memcpy(p,&n,4);}
int main(void){
 session_modes=2;assert(!unc_effective_unlock());home="0";assert(unc_effective_unlock());
 session_modes=6;assert(!unc_effective_unlock());session_modes=2;
 host="1";assert(!unc_effective_unlock());preference=1;assert(unc_effective_unlock());
 public_mm=1;assert(!unc_effective_unlock()&&preference);mod="mods/test";assert(unc_match_modified());
 mod="";public_mm=0;assert(unc_effective_unlock()&&preference);
 host="";party=1;active=1;stage=3;assert(!unc_effective_unlock());
 U8*m=native_lobby+MEMBERS+3*STRIDE;
 set32(native_lobby+HOST_NUM,3);set32(m+FLAGS,0x84);assert(!unc_effective_unlock());
 set32(m,2);assert(unc_effective_unlock());set32(native_lobby+HOST_NUM,18);assert(!unc_effective_unlock());
 set32(native_lobby+HOST_NUM,3);stage=2;info="game";ver="1";
 assert(!unc_version_current()&&!unc_legacy_host());
 set32(client_ui+8,9);assert(unc_version_current()&&!unc_legacy_host());
 ver="1x";assert(!unc_version_current()&&!unc_legacy_host());ver="2";assert(!unc_version_current()&&!unc_legacy_host());
 ver="";assert(unc_legacy_host());info="";assert(!unc_legacy_host());info="game";ver="1";
 flag="0";assert(!unc_effective_unlock());flag="1";party=0;assert(unc_effective_unlock());
 unc_policy_migrate();flag="";assert(unc_effective_unlock());unc_policy_leave();assert(!unc_effective_unlock());
 assert(!unc_match_modified());mod="mods/test";assert(unc_match_modified());
 mod="";native_mod_current[0]='a';assert(unc_match_modified());native_mod_current[0]=0;
 native_mod_pack[0]=2;native_mod_pack[1]=1;assert(unc_match_modified());native_mod_pack[0]=0;assert(!unc_match_modified());
 session_modes=18;flag="1";assert(!unc_effective_unlock());
 slot=3;now=500;unc_policy_frame();assert(!strcmp(role_text,"guest")&&!strcmp(row,"3,1,2,3,4,5,6,7,8,9,10,11,12"));
 now=1000;unc_policy_frame();assert(writes==1);slot=-1;now=1500;unc_policy_frame();assert(!*row&&writes==2);
 active=0;session_modes=2;home="1";assert(unc_effective_unlock()&&preference);
 puts("PASS: host MP flag, inactive seats, System Link, version isolation, transfer policy, mod veto, ZM report and saved preference");
}
