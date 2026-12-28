#define UNC_BADGES_TEST 1
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "userinfo.c"
volatile U32 active=1,stage=2,session_modes=8;
int join_local, running, main_thread=1;
U8 client_ui[4*0x464] __attribute__((aligned(4)));
U32 unc_native_userinfo_modified=0x80,clock_ms=1000,records,probes;
/* Little-endian native test fixture: an installed DLC2 record, an uninstalled
 * DLC3 record and a bogus provider bit. None of these are forced flags. */
const U8 unc_native_pack_metadata[PACK_ROWS*RECORD_BYTES] __attribute__((aligned(4)))={
    [0]=32,[AVAILABLE_BYTE]=1, [RECORD_BYTES]=64,
    [2*RECORD_BYTES+1]=2,[2*RECORD_BYTES+AVAILABLE_BYTE]=1,
};
static char source[1024]="\\name\\test\\xPGroupMask\\0",sent_mask[20],reason[60];
static int opens, have_dlc1=1, missing_hydro, have_zm0, have_dlc3, have_dlc4, fail_all;
int is_server_running(void){return running;}
int Sys_IsMainThread(void){return main_thread;}
U32 Sys_Milliseconds(void){return clock_ms;}
const char *unc_native_info_string(int local,int mask){(void)local;(void)mask;++opens;return source;}
void pc_log_write(void){++records;}
static void record_badge(const char*,const char*);
void Dvar_SetFromStringByName(const char*k,const char*v){
    record_badge(k,v);
    if(!strcmp(k,"ub_pc_content_sent"))snprintf(sent_mask,sizeof(sent_mask),"%s",v);
    if(!strcmp(k,"ub_pc_content_info"))snprintf(reason,sizeof(reason),"%s",v);
}
int mm_pack_zone_available(const char*s){
    ++probes;
    if(fail_all)return 0;
    if(!strcmp(s,"mp_nuketown_2020"))return 1;
    if(!strcmp(s,"zm_nuked"))return have_zm0;
    for(unsigned i=2;i<sizeof(install_proof)/sizeof(*install_proof);++i)
        for(unsigned j=0;j<6;++j)
            if(!strcmp(s,install_proof[i].files[j])){
                if(i==2)return have_dlc1 && !(missing_hydro && !strcmp(s,"mp_hydro"));
                if(i==3)return 0;
                return i==4?have_dlc3:have_dlc4;
            }
    assert(0);return 0;
}
static const char*rank_token;
const char*unc_rank_token(void){return rank_token;}
void saved_info(char*info,const char*k,const char*v){
    assert((!strcmp(k,"availableMapPackFlags")||!strcmp(k,"plat")||!strcmp(k,"uncRank")) && info!=source);
    size_t len=strlen(info);assert(len+strlen(k)+strlen(v)+3<1024);
    sprintf(info+len,"\\%s\\%s",k,v);
}
static void reset(void){active=0;unc_client_info_frame();active=1;}
static void expect_mask(unsigned value) {
    unsigned before=probes, written=opens; char want[80];
    sprintf(want,"\\name\\test\\xPGroupMask\\0\\availableMapPackFlags\\%u\\plat\\WIIU",value);
    assert(!strcmp(unc_client_info_string(join_local,2),want));
    assert(written+1==(unsigned)opens && probes>=before && !strcmp(source,"\\name\\test\\xPGroupMask\\0"));
}
static int original_packs(void) {
    /* Clean front end: no live weapon-table or ownership service dependency.
     * A complete installed DLC1 is enough for item 19's retail DLC check. */
    expect_mask(54); assert((54 & 16) && !strcmp(sent_mask,"54"));
    unsigned reads=probes;expect_mask(54); assert(probes==reads);
    for(int i=0;i<240;++i){clock_ms+=16;unc_client_info_frame();} assert(probes==reads);
    reset();missing_hydro=1;expect_mask(38);assert(!(38&16)); /* partial != whole pack */
    missing_hydro=0;have_zm0=1;have_dlc3=1;have_dlc4=1;
    client_ui[8]=8;clock_ms+=2000;unc_client_info_frame();
    assert(unc_native_userinfo_modified==0x82);expect_mask(254);
    reads=probes;unc_native_userinfo_modified=0x80;
    for(int i=0;i<300;++i){clock_ms+=16;unc_client_info_frame();}
    assert(probes==reads && unc_native_userinfo_modified==0x80);
    reset();fail_all=1;expect_mask(34); /* native DLC2 + original */
    for(unsigned i=0;i<sizeof(install_proof)/sizeof(*install_proof);++i)
        assert((install_proof[i].bit&SHARED_PACKS)==install_proof[i].bit);
    reads=probes;unsigned writes=records;
    assert(unc_client_info_string(1,2)==source && unc_client_info_string(0,1)==source);
    stage=3;assert(unc_client_info_string(0,2)==source);stage=2;
    running=1;assert(unc_client_info_string(0,2)==source);running=0;
    main_thread=0;assert(unc_client_info_string(0,2)==source);main_thread=1;
    session_modes|=16;assert(!strcmp(unc_client_info_string(0,2),"\\name\\test\\xPGroupMask\\0\\plat\\WIIU"));session_modes&=~16u;
    session_modes|=4;assert(unc_client_info_string(0,2)==source);session_modes&=~4u;
    active=0;assert(unc_client_info_string(0,2)==source);active=1;
    assert(reads==probes && writes==records);
    memset(source,'a',sizeof(source)-1);source[sizeof(source)-1]=0;
    assert(unc_client_info_string(0,2)==source&&!strcmp(reason,"native_userinfo_no_headroom"));
    assert(unc_client_info_string(0,2)==source&&records==writes+1);
    puts("PASS: initial PC MP pack info before precache, native/complete/partial/missing packs, late mount/update dirty bit, cache, buffer headroom, stock/host/ZM isolation");
    return 0;
}

#include "test_badges.inc"
