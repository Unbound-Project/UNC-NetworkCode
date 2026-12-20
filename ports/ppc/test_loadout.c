#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "loadout.c"
volatile U32 active=1,stage=2;int join_local=0;
static int calls,logs;static char passed[256],recorded[181];static const char*id="16";
const char*pc_config_string(int i){assert(i==3);return id;}
void saved_reliable(int l,const char*s){(void)l;++calls;strcpy(passed,s);}
void pc_log_write(void){++logs;}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strcmp(k,"ub_class_command"))strcpy(recorded,v);}
int main(void){
 pc_reliable(0,"mr 0 6 class_smg");assert(!strcmp(passed,"mr 16 6 class_smg")&&!strcmp(passed,recorded));
 id="32";pc_reliable(0,"mr 16 7 custom1");assert(!strcmp(passed,"mr 32 7 custom1"));
 const char*bad[]={"","256","-1","16x","1234"};for(int i=0;i<5;++i){id=bad[i];pc_reliable(0,"mr 0 6 class_smg");assert(!strcmp(passed,"mr 0 6 class_smg"));}
 id="16";const char*commands[]={"mr 0","mr 0 6","mr 0 6 class_smg extra","mr -1 6 class_smg","say hi","mr 0 6 x;quit"};for(int i=0;i<6;++i){pc_reliable(0,commands[i]);assert(!strcmp(passed,commands[i]));}
 active=0;pc_reliable(0,"mr 0 6 class_smg");assert(!strcmp(passed,"mr 0 6 class_smg"));active=1;
 pc_reliable(1,"mr 0 6 class_smg");assert(!strcmp(passed,"mr 0 6 class_smg"));
 stage=1;pc_reliable(0,"mr 0 6 class_smg");assert(!strcmp(passed,"mr 0 6 class_smg"));stage=2;
 char big[256];memset(big,'x',255);big[255]=0;memcpy(big,"mr ",3);pc_reliable(0,big);assert(strlen(recorded)==180&&!strcmp(passed,big));
 puts("PASS: host server ID refreshed across maps; menu/class unchanged; malformed, native, other-local and prejoin commands unchanged");}
