#ifndef UNC_STATS_LAYOUT_H
#define UNC_STATS_LAYOUT_H
/* Exact loaded MP and ZM DDL definitions. Payload offsets are bits after
 * the 48-byte header. Array members are matched by name, never ordinal. */
#include "stats_plan.inc"
#include "zm_stats_plan.inc"
typedef struct {
 U32 native_version,pc_version,native_bits,pc_bits,count;
 const U32 (*spans)[3];
} StatsLayout;
static StatsLayout stats_layout(U32 modes){
 StatsLayout s;
 if(modes&16){s=(StatsLayout){50,54,316354,328365,sizeof(zm_stats_plan)/sizeof(*zm_stats_plan),zm_stats_plan};}
 else{s=(StatsLayout){239,244,389688,394892,sizeof(stats_plan)/sizeof(*stats_plan),stats_plan};}
 return s;
}
#endif
