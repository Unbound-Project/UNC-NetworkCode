/* F89: in a session that is Private alone (a UNC direct match join), the local custom-class lookup is told it is
   System Link, so Choose Class reads the System Link classes; every other session gets the native IsMode answer. */
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned U32;
volatile U32 session_modes;
static int native_calls,main_thread=1,dvar_sets;
static char class_root[64];
int Com_SessionMode_IsMode(int mode){++native_calls;return (session_modes>>mode)&1;}
int Sys_IsMainThread(void){return main_thread;}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strcmp(k,"ub_class_root")){++dvar_sets;snprintf(class_root,sizeof class_root,"%s",v);}}
#include "profile_classes.c"
static int seeded,fail,unready;
static ClassByte settings[6],public_rows[11];
static const int primary[5]={16,2,56,52,64};
unsigned long long saved_cac_root(int c){assert(c==2);return 0x5555555500000001ULL;}
unsigned long long native_public_cac(int c){assert(c==2);return 0xaaaaaaa000000002ULL;}
int native_default_item(int i,int slot){assert((U32)i<5&&slot==0);return unready&&i==2?0:primary[i];}
int native_item_valid(int item){return item>0&&item<256;}
void native_equip_default(const ClassRoot*r,int dst,int src,int globals){
 assert(r->state==(r->buffer==settings?1:2)&&globals==1&&src==dst%5);
 assert((r->buffer==settings&&dst<5)||(r->buffer==public_rows&&dst<10));
 ++seeded;r->buffer[dst]=(ClassByte)(fail&&dst==7?0:primary[src]);
}
int native_class_item(const ClassRoot*r,int i,int slot){assert(slot==0);return r->buffer[i];}
static int ask(U32 modes,int mode){session_modes=modes;native_calls=0;return unc_cac_profile_mode(mode);}
int main(void){
 /* A UNC direct match join: Private alone. The System Link classes, without asking the native test. */
 main_thread=0;
 assert(ask(8,1)==1&&native_calls==0);
 assert(dvar_sets==0); /* off the main thread nothing is logged */
 main_thread=1;
 assert(ask(8,1)==1&&native_calls==0&&dvar_sets==1&&!strcmp(class_root,"system_link_profile"));
 assert(ask(8,1)==1&&dvar_sets==1); /* logged once */
 /* The zombies bit is not a session kind: a ZM direct join is still Private alone. */
 assert(ask(8|16,1)==1&&native_calls==0);
 /* Every other session is native. */
 assert(ask(2|8,1)==1&&native_calls==1);   /* UNC lobby match: System Link + Private */
 assert(ask(4|8,1)==0&&native_calls==1);   /* online private match keeps its online classes */
 assert(ask(4,1)==0&&native_calls==1);     /* online public match */
 assert(ask(2,1)==1&&native_calls==1);     /* System Link */
 assert(ask(1,1)==0&&native_calls==1);     /* offline */
 assert(ask(1|8,1)==0&&native_calls==1);   /* offline private: native (its other test picks the profile) */
 assert(ask(0,1)==0&&native_calls==1);
 /* Any other mode question is passed through, even in a Private-alone session. */
 assert(ask(8,3)==1&&native_calls==1);
 assert(ask(8,2)==0&&native_calls==1);
 settings[5]=public_rows[10]=0xda;
 session_modes=2|16;assert(!unc_seed_classes(2,settings,public_rows));
 session_modes=2|4;assert(!unc_seed_classes(2,settings,public_rows));
 session_modes=2;unready=1;assert(!unc_seed_classes(2,settings,public_rows)&&!seeded);
 unready=0;fail=1;assert(!unc_seed_classes(2,settings,public_rows)&&seeded==13);
 fail=seeded=0;assert(unc_seed_classes(2,settings,public_rows)&&seeded==15);
 for(int i=0;i<10;++i)assert(public_rows[i]==primary[i%5]&&settings[i%5]==primary[i%5]);
 assert(settings[5]==0xda&&public_rows[10]==0xda);
 puts("PASS: F148 checks all five custom defaults, repeats them only on the ten-row public DDL and verifies primary readback");
 puts("PASS: F89 Choose Class reads the System Link classes in a Private-alone session (a UNC direct match join), "
      "logs it once on the main thread, and every other session or mode question gets the native answer");
 return 0;
}
