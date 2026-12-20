#include "endpoint.h"
typedef struct {int hash,index;} DdlHash;
typedef struct {const char*name;int size,offset,type,externalIndex,rangeLimit,serverDelta,clientDelta,arraySize,enumIndex,permission;} DdlMember;
typedef struct {const char*name;int size,count;const DdlMember*members;const DdlHash*hashes;} DdlStruct;
typedef struct DdlDef {int version,size;const DdlStruct*structs;int count;const void*enums;int enum_count;const struct DdlDef*next;} DdlDef;
extern const DdlDef pc_ddl_v30;
#if __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(DdlHash)==8,"Cafe DDL hash ABI");
_Static_assert(sizeof(DdlMember)==44,"Cafe DDL member ABI");
_Static_assert(sizeof(DdlStruct)==20,"Cafe DDL struct ABI");
_Static_assert(sizeof(DdlDef)==28,"Cafe DDL definition ABI");
#endif
