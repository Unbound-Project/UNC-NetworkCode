#ifndef UNC_MM_CATALOG_H
#define UNC_MM_CATALOG_H
#include "endpoint.h"
typedef struct {char id[16],name[64],modes[256],maps[1024],icon[64];} MMPlaylist;
typedef struct {
 MMPlaylist rows[32],pending[32];
 char wanted[17],revision[17],pending_revision[17],nonce[24];
 U32 mask,received,serial;int count,pending_count,pending_version,waiting;
} MMCatalog;
int mm_id(const char*),mm_revision(const char*),mm_legacy(const char*);
void mm_catalog_begin(MMCatalog*,const char*,U32);
int mm_catalog_take(MMCatalog*,const char*,U32,int,U32);
const MMPlaylist*mm_catalog_find(const MMCatalog*,const char*,const char*);
int mm_join_metadata(const char*,char*,char*);
int mm_fallback(MMPlaylist*,const char*);
#endif
