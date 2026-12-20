#include <assert.h>
#include <stdio.h>
#include "unc_loader_policy.h"

volatile unsigned char native_mod_current[128],native_mod_zone[256];
volatile unsigned native_mod_pack[2];

int main(void){
 assert(!unc_resident_modified());
 native_mod_current[0]='a';assert(unc_resident_modified());
 native_mod_current[0]=0;native_mod_zone[0]='m';assert(unc_resident_modified());
 native_mod_zone[0]=0;native_mod_pack[1]=2;
 assert(!unc_resident_modified());
 native_mod_pack[0]=1;assert(!unc_resident_modified());
 native_mod_pack[0]=2;assert(unc_resident_modified());
 native_mod_pack[1]=0;assert(!unc_resident_modified());
 puts("PASS: resident mod folder, fastfile and published loose assets block progression");
 return 0;
}
