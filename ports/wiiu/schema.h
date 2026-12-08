#include "endpoint.h"
typedef struct { const char*name;int offset,size,bits;U8 hint,pad[3]; } Field;
typedef struct {const Field*fields;U32 count,skip;U32 reserved[2];const U32*masks;U32 rowSize,rows,mbits;} List;
extern const List pc_entity_lists[22];extern const U32 pc_schema_crc,pc_schema_cold_crc;
extern U32 selected_schema_crc;
#if __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(Field)==20,"Cafe NetField ABI");
_Static_assert(sizeof(List)==36,"Cafe NetFieldList ABI");
#endif
