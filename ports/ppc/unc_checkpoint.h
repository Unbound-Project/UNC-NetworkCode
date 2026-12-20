/* Family 2 candidate library. Deliberately separate from the 2.2.2 client.
 * The packet dispatcher must authenticate UMS1 before passing a chunk here.
 * A native validator must approve the loaded map, script checksums, DDL and
 * segment framing. Neither a verified envelope nor a vote implies this. */
#ifndef UNC_CHECKPOINT_H
#define UNC_CHECKPOINT_H
#include "unc_migrate.h"
enum { CK_PREFIX=16, CK_HEADER=0x480, CK_BODY=0x180000,
       CK_LIMIT=CK_PREFIX+CK_HEADER+CK_BODY, CK_CHUNK=1024, CK_SLOTS=18,
       CK_AGE=30000, CK_READY=60000, CK_ELECTION=45000 };
enum { CK_EMPTY,CK_ASSEMBLING,CK_STAGED,CK_RESTORING,CK_RUNNING,CK_FAILED };
enum { CK_END_GAME,CK_LEAVE_GAME,CK_QUIT };
typedef struct {
 U32 advertised,locked,modified,unlock,zm,players,capacity;
 char name[49],pin[5],playlist[16],revision[17],map[33],mode[17],location[25],group[25];
} CkListing;
typedef struct {
 U64 id;
 U32 ip,port;
 U8 token[16],role,family;
} CkSeat;
typedef struct {
 U64 session;
 U32 epoch,serial,election,mask,voters,candidates,donor;
 U32 map_crc,script_crc[3],migration_count;
 CkSeat seat[CK_SLOTS];
 CkListing listing;
} CkPlan;
typedef struct {
 U8 *bytes;
 U32 capacity,total,received,born,loaded_at,stage,admitted,winner;
 U32 connection[CK_SLOTS];
 U8 present[(CK_LIMIT+CK_CHUNK*8-1)/(CK_CHUNK*8)];
 CkPlan plan;
} CkTransfer;
typedef struct {
 /* Read from the same successful native save call. The body is pointed to
    by MemoryFile and is not the memory directly after SaveHeader. */
 const U8 *header,*body;
 U32 used,capacity;
 int overflow;
} CkSaveView;
typedef struct {
 U32 (*checksum)(const U8*,U32,U32);
 /* Coordinates of the uncompressed navigation record are native schema
    information. Never search arbitrarily for an all-ones word in the body. */
 int (*validate)(const U8*,U32,const CkPlan*);
 int (*capture)(const CkPlan*,CkSaveView*);
 int (*restore)(const U8*,U32,U32,const CkPlan*);
 int (*pause_zombies)(void);
 int (*protect)(U32);
 int (*callback)(void);
 int (*advertise)(const CkListing*);
 int (*next_epoch)(U32);
 void (*abort_restore)(void);
} CkEngine;
typedef struct {U32 fenced,quit,started,epoch;U64 session,winner;} CkDonor;
int ck_listing_equal(const CkListing*,const CkListing*);
int ck_navigation(int zm,int writing,U32 *record,int *keep_map);
int ck_begin(CkTransfer*,U8*,U32,U32,const CkPlan*,U32);
int ck_capture(CkTransfer*,U8*,U32,const CkPlan*,U32,const CkEngine*);
int ck_chunk(CkTransfer*,U64,U32,U32,U32,U32,const U8*,U32,U32,const CkEngine*);
int ck_takeover(CkTransfer*,const CkPlan*,U32,U32,U32,U32,const CkEngine*);
int ck_admit(CkTransfer*,U32,U64,U32,U32,U32,U32,const U8*,U32);
int ck_depart(CkDonor*,const CkTransfer*,int,U32,U32);
int ck_drain(CkDonor*,U64,U32,U64,U32);
#endif
