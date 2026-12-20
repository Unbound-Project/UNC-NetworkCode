/* F101: room for 160 client fields per set, and a stop instead of a corrupt table when a set is full.

   cf_capacity.py moves the client-field sets behind the game's 0x48ac-byte block and makes each hold 160 field
   pointers (PC's limit) instead of 128. The block is then 0x6740 bytes, and the game's own blocks, static storage of
   the old size, cannot hold it. So each game state (the server's, each local client's) gets one of the blocks
   below. A game state reaches its block through a pointer at its +4, which the game sets when a match starts
   (G_InitGame, CG_Init). Every function that reaches a set is entered through here, and the first thing done is to
   put our block in place of the game's, so the patched code never reads past a block of the old size. The game's
   block is left as it was; nothing reads its sets any more.

   A block is tied to the game's block it replaces, so the same game state gets the same block every match.

   The stock code stores field number "count" without testing the count; field 129 of a set overwrote what follows
   the set. Registering into a full set now stops with a message that names the set and the field (as PC does at its
   own limit, "Failed to alloc client field"), before anything is written. */
#include "endpoint.h"
#include "cf_capacity.h"
#define CF_BLOCKS 6
extern void*OSGetThreadSpecific(int);
extern unsigned short native_bgs_slot;
extern void native_com_error(int,const char*,...);
extern const char*native_cf_set_name(int);
extern void saved_cf_init(void),saved_cf_shutdown(void),saved_cf_sort(void),saved_cf_finalize(void);
extern U32 saved_cf_version(const char*,const char*);
extern void*saved_cf_get(int,const char*,int);
extern void*saved_cf_register(int,const char*,U32,U32,U32,U32,U32,U32);
extern U32 saved_cf_process(int,int,int,void*,void*,int,int);

static U32 cf_blocks[CF_BLOCKS][CF_BLOCK_BYTES/4];
static U8*volatile cf_stock[CF_BLOCKS];
static int cf_ours(const U8*p){return p>=(const U8*)cf_blocks&&p<(const U8*)cf_blocks+sizeof cf_blocks;}
/* Give this thread's game state its bigger block. -> 1 when the set code may run: the game state has our block (then
   *block is it), or has none (the game's own null test follows). 0 after the error below. */
static int cf_enter(U8**block){
 U8*tls=OSGetThreadSpecific(0),*bgs=tls?*(U8**)(tls+native_bgs_slot):0;
 *block=0;
 if(!bgs)return 1;
 U8**at=(U8**)(bgs+4),*now=*at;
 if(!now)return 1;
 if(!cf_ours(now)){
  int i=0;
  while(i<CF_BLOCKS&&cf_stock[i]!=now&&!__sync_bool_compare_and_swap(&cf_stock[i],(U8*)0,now))++i;
  if(i==CF_BLOCKS){native_com_error(1,"Client fields: more than %d game states",CF_BLOCKS);return 0;}
  now=*at=(U8*)cf_blocks[i];
 }
 *block=now;return 1;
}
void unc_cf_init(void){U8*b;if(cf_enter(&b))saved_cf_init();}
void unc_cf_shutdown(void){U8*b;if(cf_enter(&b))saved_cf_shutdown();}
void unc_cf_sort(void){U8*b;if(cf_enter(&b))saved_cf_sort();}
void unc_cf_finalize(void){U8*b;if(cf_enter(&b))saved_cf_finalize();}
U32 unc_cf_version(const char*set,const char*field){U8*b;return cf_enter(&b)?saved_cf_version(set,field):0;}
void*unc_cf_get(int set,const char*name,int quiet){U8*b;return cf_enter(&b)?saved_cf_get(set,name,quiet):0;}
U32 unc_cf_process(int set,int client,int a,void*before,void*after,int b,int c){
 U8*block;return cf_enter(&block)?saved_cf_process(set,client,a,before,after,b,c):0;
}
void*unc_cf_register(int set,const char*name,U32 a,U32 b,U32 c,U32 d,U32 e,U32 f){
 U8*block;
 if(!cf_enter(&block))return 0;
 if(block&&(U32)set<CF_SETS&&*(U32*)(block+CF_RECORDS+4+(U32)set*CF_STRIDE)>=CF_CAPACITY&&!saved_cf_get(set,name,0)){
  /* A field the set already holds is updated in place and needs no room; only a new one is refused. */
  native_com_error(1,"Client field set '%s' is full (%d fields): cannot register %s",native_cf_set_name(set),CF_CAPACITY,name);
  return 0;
 }
 return saved_cf_register(set,name,a,b,c,d,e,f);
}
