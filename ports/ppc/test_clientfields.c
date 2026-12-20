#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "clientfields.c"
volatile U32 active,stage,session_modes;U32 clientfield_server_hash;
static int server,compares,prints;static U8 fields[3][64];
static const char*names[512]={"missile_swarm","tazered","float_test"};
static int thread=1;
static const char*host_request="0";
/* F111: the dvars a host's table is found by (zm_labelled); an empty text here = the dvar does not exist */
static const char*test_map="",*test_type="",*test_place="";
void*Dvar_FindVar(const char*n){
 if(!strcmp(n,"ub_unc_host"))return (void*)1;
 if(!strcmp(n,"mapname"))return *test_map?(void*)2:0;
 if(!strcmp(n,"g_gametype"))return *test_type?(void*)3:0;
 if(!strcmp(n,"ui_zm_mapstartlocation"))return *test_place?(void*)4:0;
 assert(!strcmp(n,"ui_mapname")||!strcmp(n,"ui_gametype"));return 0;
}
const char*Dvar_GetString(const void*d){return d==(void*)1?host_request:d==(void*)2?test_map:d==(void*)3?test_type:test_place;}
void*OSGetCurrentThread(void){return (void*)(__UINTPTR_TYPE__)thread;}
int is_server_running(void){return server;}
const char*SL_ConvertToString(U32 id){assert(id<512);return names[id];}
void OSReport(const char*f,...){(void)f;}
void CL_ConsolePrint(int a,int b,const char*s,int d,int e,int f){(void)a;(void)b;(void)d;(void)e;(void)f;assert(strstr(s,"Clientfields"));++prints;}
void Dvar_SetFromStringByName(const char*a,const char*b){(void)a;assert(strlen(b)<128);}
U32 Com_BlockChecksumKey32(const void*p,U32 n,U32 crc){
 const U8*b=p;crc=~crc;for(U32 i=0;i<n;++i){crc^=b[i];for(int j=0;j<8;++j)crc=(crc>>1)^((0u-(crc&1))&0xedb88320u);}return ~crc;
}
static U32 be(U32 crc,U32 n){U8 b[4];for(int i=0;i<4;++i)b[i]=(U8)(n>>(24-8*i));return Com_BlockChecksumKey32(b,4,crc);}
U32 saved_clientfield_crc(const void*f,U32 crc){
 const char*n=SL_ConvertToString(*(const unsigned short*)((const U8*)f+12));U32 t=word(f,20);
 crc=Com_BlockChecksumKey32(n,(U32)strlen(n),crc);crc=be(crc,word(f,48));crc=be(crc,t);
 if(t==1){crc=be(crc,word(f,24));crc=be(crc,word(f,28));}return be(crc,t);
}
U32 saved_clientfield_hash(void*s){U32 crc=0;if(s==fields){for(int i=0;i<3;++i)crc=pc_clientfield_crc(fields[i],crc);}else{CafeFieldSystem*sys=s;for(int g=0;g<12;++g)for(U32 i=0;i<sys->sets[g].count;++i)crc=pc_clientfield_crc(sys->sets[g].fields[i],crc);}return crc;}
void saved_clientfield_compare(U32 crc){assert(crc==last_local||!direct());++compares;}
static void set(int i,int off,U32 n){memcpy(fields[i]+off,&n,4);}
#include "test_zm_clientfields.inc"
#include "test_zm_catalog.inc"
#include "test_zm_forced.inc"
int main(void){
 for(int i=0;i<3;++i){unsigned short id=(unsigned short)i;memcpy(fields[i]+12,&id,2);set(i,48,(U32)(i+1));}
 set(2,20,1);set(2,24,0xbf800000);set(2,28,0x3f800000);
 U32 native=pc_clientfield_hash(fields);assert(!hash_thread);
 active=1;stage=1;assert(pc_clientfield_hash(fields)==native);
 stage=2;U32 pc=pc_clientfield_hash(fields);assert(pc!=native&&last_native==native&&last_count==3&&!hash_thread);
 assert(pc_clientfield_crc(fields[0],0)==saved_clientfield_crc(fields[0],0));
 hash_thread=(void*)1;thread=2;assert(pc_clientfield_crc(fields[0],0)==saved_clientfield_crc(fields[0],0));thread=1;pc_clientfield_reset();assert(!hash_thread);
 clientfield_server_hash=pc;pc_clientfield_compare(pc);assert(valid&&last_server==pc&&compares==1);
 clientfield_server_hash=pc^1;pc_clientfield_compare(pc);assert(compares==2&&last_server!=last_local);
 server=1;assert(pc_clientfield_hash(fields)==native);server=0;active=0;assert(pc_clientfield_hash(fields)==native);
 pc_clientfield_compare(native);assert(compares==3);assert(prints==2);
 test_zm_layout();
 test_zm_catalog();
 test_zm_forced();
 printf("PASS: native=%08x pc=%08x; scoped byte-order hash, float ranges, original mismatch check, inactive/server fallback, thread isolation; Town real-field remapping, PC packed values, idempotence, host/client, unknown rejection\n",native,pc);
 return 0;
}

unsigned short native_bgs_slot;void*OSGetThreadSpecific(int n){(void)n;return 0;}U32 saved_host_clientfield_get(void){return 0;}
