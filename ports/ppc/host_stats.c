#include "endpoint.h"
#include "stats_layout.h"
extern volatile U32 session_modes;
#include "profile_items.inc"
#define STATS_BYTES 0xc400
#define NATIVE_BITS (stats_layout(session_modes).native_bits)
#define PC_BITS (stats_layout(session_modes).pc_bits)
#define NATIVE_VERSION (stats_layout(session_modes).native_version)
#define PC_VERSION (stats_layout(session_modes).pc_version)
#define PLAN (stats_layout(session_modes).spans)
#define PLAN_COUNT (stats_layout(session_modes).count)
static U32 be(const U8*p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
static U32 crc(const U8*p,U32 n){U32 c=~0u;for(U32 i=0;i<n;++i){c^=p[i];for(int j=0;j<8;++j)c=(c>>1)^(0xedb88320u&(0u-(c&1)));}return ~c;}
static int header(const U8*p,U32 v){return p&&be(p+4)==v&&!p[10]&&p[11]==2&&p[12]==0xbe&&p[13]==0xef;}
static int disjoint(const U8*a,const U8*b){__UINTPTR_TYPE__ x=(__UINTPTR_TYPE__)a,y=(__UINTPTR_TYPE__)b;return x>y?x-y>=STATS_BYTES:y-x>=STATS_BYTES;}
static void copyspan(const U8*s,U8*d,U32 so,U32 to,U32 n){so+=384;to+=384;for(U32 i=0;i<n;++i){U32 a=so+i,b=to+i;U8 m=(U8)(1u<<(b&7));d[b>>3]=(U8)((d[b>>3]&~m)|(((s[a>>3]>>(a&7))&1)?m:0));}}
static int plan_ok(void){for(U32 i=0;i<PLAN_COUNT;++i)if(PLAN[i][0]>NATIVE_BITS||PLAN[i][2]>NATIVE_BITS-PLAN[i][0]||PLAN[i][1]>PC_BITS||PLAN[i][2]>PC_BITS-PLAN[i][1])return 0;return 1;}
/* Payload preparation only. Caller MUST run audited native checksum/finalize
   before SV accepts this buffer. Never use a persistent local profile as dst.
   defaults is a clean native remote-client template, not the host's profile. */
int host_stats_from_pc(const U8*pc,U32 n,const U8*defaults,U8*out,U32 cap){
 if(n!=STATS_BYTES||cap!=STATS_BYTES||!out||!header(pc,PC_VERSION)||!header(defaults,NATIVE_VERSION)||!disjoint(pc,out)||!disjoint(defaults,out)||!plan_ok())return 0;
 U32 expected=crc(pc+4,(PC_BITS+384+7)/8-4),got=(U32)pc[0]|(U32)pc[1]<<8|(U32)pc[2]<<16|(U32)pc[3]<<24;if(got!=expected)return 0;
 for(U32 i=0;i<STATS_BYTES;++i)out[i]=defaults[i];
 for(U32 j=0;j<PLAN_COUNT;++j)copyspan(pc,out,PLAN[j][1],PLAN[j][0],PLAN[j][2]);
 if(!(session_modes&16))profile_translate_online_classes(out,0);
 for(int i=0;i<4;++i)out[i]=0;return 1;
}
/* Retain the peer's original PC-only fields when preparing a PC stat response.
   PC baseline ownership must be tied to the current peer generation. */
int host_stats_to_pc(const U8*native,U32 n,const U8*pc_baseline,U8*out,U32 cap){
 if(n!=STATS_BYTES||cap!=STATS_BYTES||!out||!header(native,NATIVE_VERSION)||!header(pc_baseline,PC_VERSION)||!disjoint(native,out)||!disjoint(pc_baseline,out)||!plan_ok())return 0;
 for(U32 i=0;i<STATS_BYTES;++i)out[i]=pc_baseline[i];
 for(U32 j=0;j<PLAN_COUNT;++j)copyspan(native,out,PLAN[j][0],PLAN[j][1],PLAN[j][2]);
 if(!(session_modes&16))profile_translate_online_classes(out,1);
 U32 c=crc(out+4,(PC_BITS+384+7)/8-4);for(int i=0;i<4;++i)out[i]=(U8)(c>>(8*i));return 1;
}

#include "profile_plan.inc"
/* PC System Link sends profile_mp.ddl, not online stats.ddl. All 379
   native leaves match; PC's appended preferredping has no native consumer.
   DDL_ResetAndAssociateBuffer profile headers do not carry the online stats
   CRC. Never validate or finalize an offline profile using stats.ddl. */
/* A PC Zombies client outside online mode appends its local quest and perk records to the System Link profile: "ZMBK" at 0xb400,
   then text (zm_bank_store_notretail.cpp ZmBankStore_AppendToStats). Zombies keeps no profile payload, so the tail is
   accepted and ignored; anywhere else the profile is exactly 849 bytes. */
static int offline_length(const U8*src,U32 n){
 return n==849||((session_modes&16)&&n>0xb404&&n<=STATS_BYTES&&src[0xb400]=='Z'&&src[0xb401]=='M'&&src[0xb402]=='B'&&src[0xb403]=='K');
}
int host_profile_from_pc(const U8*src,U32 n,U8*out,U32 cap){
 if(!offline_length(src,n)||cap!=STATS_BYTES||!out||!header(src,49)||!disjoint(src,out))return 0;
 for(U32 i=0;i<STATS_BYTES;++i)out[i]=0;
 /* Current PC Zombies sends its MP-shaped offline executable profile.
    It contains no Zombies progression. Create a remote-only empty ZM stats
    template rather than reinterpret MP class fields as ZM stats. Native CRC
    finalization remains mandatory; persistent player data is never written. */
 if(session_modes&16){out[7]=50;out[11]=2;out[12]=0xbe;out[13]=0xef;return 1;}
 out[7]=48;out[11]=2;out[12]=0xbe;out[13]=0xef;
 for(U32 j=0;j<sizeof(profile_plan)/sizeof(*profile_plan);++j)
  copyspan(src,out,profile_plan[j][1],profile_plan[j][0],profile_plan[j][2]);
 profile_translate_classes(out,3601,5,0);return 1;
}
/* Detailed validation before the existing full-stats converter. */
const char*host_stats_validate(const U8*src,U32 n){
 if(!src||n<48)return "header_too_short";
 if(src[10]||src[11]!=2||src[12]!=0xbe||src[13]!=0xef)return "invalid_ddl_marker";
 U32 v=be(src+4);
 if(v==49)return offline_length(src,n)?0:"offline_profile_length";
 if(v!=PC_VERSION)return "unsupported_ddl_version";
 if(n!=STATS_BYTES)return "online_stats_length";
 U32 got=(U32)src[0]|(U32)src[1]<<8|(U32)src[2]<<16|(U32)src[3]<<24;
 return got==crc(src+4,(PC_BITS+384+7)/8-4)?0:"online_stats_crc";
}

/* Observed PC direct-connect startup: the online/stable upload buffer is
   entirely zero before stats initialization. This is NOT a version-zero DDL.
   Normalize only this exact empty input into a fresh remote-client template;
   never reinterpret nonzero malformed payloads or copy the host's profile. */
int host_stats_reset_empty(const U8*src,U32 n,U8*out,U32 cap){
 if(!src||n!=STATS_BYTES||cap!=STATS_BYTES||!out||!disjoint(src,out))return 0;
 for(U32 i=0;i<n;++i)if(src[i])return 0;
 for(U32 i=0;i<STATS_BYTES;++i)out[i]=0;
 /* Matches audited DDL_ResetAndAssociateBuffer for native MP stats239.
    Caller finalizes the native stats CRC before making the buffer available. */
 out[7]=(U8)NATIVE_VERSION;out[11]=2;out[12]=0xbe;out[13]=0xef;return 1;
}
