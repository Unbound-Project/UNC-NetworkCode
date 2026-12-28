/* F115: a second list for images.

   The report (Cemu's log, 2026-11-24, Multiplayer, Nuketown 2025, no mod loaded): "Exceeded limit of 5328 'image'
   assets". The game keeps every loaded image in one list of 5,328 records of 0x148 bytes (0x106ced44: the first free
   record, then the records). That match loads 5,374 different images: the stock zones 5,245, our Multiplayer layer
   112, the four DLC loading-screen zones 17.

   Why the list is not simply made longer: the texture streamer and the image pack code know an image by its position
   in that list (DB_GetImageIndex) and keep their own fixed lists by position, about thirty routines and many tables
   (RB_StreamInit alone clears a 5,328-byte table and a 5,328-bit set). All of that stays as it is.

   What F115 does instead: an image the streamer never handles does not need a position. Such an image (no streamed
   parts, byte +0x13c is 0, and streaming off, byte +0xab is 0: 2,149 of the 5,374 above) goes to a second list of
   1,536 records in our own data. Everything else goes to the game's list as before, which now has room.

   The seven hooks, each at the game routine's first instruction:
   - __DB_LinkXAssetEntry__ (links one loaded asset): on its first pass it takes a new record and copies the loaded
     image into it. The hook names that loaded image to the take hook for the length of the call. Not for a name that
     starts with ',' (a reference: the game makes a default entry for it, whose record later receives the real image).
   - __DB_AllocGfxImage__ (take a record; reached through the game's handler table): the named image, if it is not
     streamed and the second list has room, gets a second-list record. Any other request (a streamed image, a default
     entry, a temporary image, the second list full) is the game's own routine.
   - __DB_FreeGfxImage__ (give a record back): a second-list record gets the same four steps the game does (release
     from the streamer, mark the pack list stale, clear its links, clear the streaming byte) and returns to the second
     list. Anything else is the game's own routine.
   - DB_GetImageIndex, DB_GetImageAtIndex, DB_GetImagePartAtIndex (image -> position, position -> image, position of a
     part -> part): for the game's list these are the game's own routines. A second-list image answers one position
     that is kept back from the game's list at the first use and left empty (all zero: no parts, streaming off), so a
     caller that asks about it reads "nothing to stream".
   - __DB_DynamicCloneGfxImage__ (the image handler the game calls just before it copies one record over another: an
     override taking effect, an overridden image coming back when a zone unloads, a default entry receiving its real
     image): if a streamed image is about to land in a second-list record, that record first gets a position of its
     own, taken from the game's list; the three position routines answer for it from then on, and the position goes
     back when the record does. If the game's list has no record left for that, the image is made unstreamed instead
     (it is drawn at the detail it was loaded with) and counted.

   The one copy with no handler call is a default image written over an entry whose zone unloaded
   (DB_UnloadXZoneInternal). Should that ever put a streamed image in a second-list record, the image answers the
   kept-back position (so it is not streamed) and the support log counts it (late=).

   Threads: records are taken, given back and copied only under the game's database lock (critical section 0x46), as
   in the game. The position routines only read.

   Support log: ub_img_pool= (image_pool_status). */
typedef unsigned int U32;
typedef unsigned short U16;
typedef unsigned char U8;
typedef __SIZE_TYPE__ UP;
enum{REC=0x148,MAIN=5328,EXTRA=1536,FLAG=0xab,PARTS=0x13c,PART0=0xb8,PART=0x2c,IMAGE=9};
typedef struct{U32 type;void*header;}Asset;          /* the start of the game's asset entry */

extern void*saved_image_alloc(void*pool);
extern void saved_image_free(void*pool,void**header);
extern U32 saved_image_index(const void*image);
extern void*saved_image_at(U32 index);
extern void*saved_image_part_at(U32 index);
extern void*saved_link_entry(Asset*entry,int second);
extern void saved_image_clone(void**from,void**to,int method);
extern void native_stream_release(void*image,int wait);   /* R_Stream_ReleaseImage: does nothing when byte +0xab is 0 */
extern void native_ipak_stale(void);                      /* IPak_MarkAdjacencyInfoAsStale */
extern void native_ipak_clear(void*image);                /* IPak_ClearAdjacencyInfo: does nothing when byte +0xab is 0 */
extern const char*native_asset_name(const Asset*asset);   /* DB_GetXAssetName */
extern U8 native_image_pool[];                            /* the game's list */

static U8 extra[EXTRA*REC] __attribute__((aligned(8)));
static U16 next_free[EXTRA];       /* the second list's free records, chained; EXTRA ends the chain */
static U16 proxy_of[EXTRA];        /* a second-list record's own position in the game's list + 1, or 0 */
static U16 proxy_extra[MAIN];      /* for such a position: the second-list record + 1, or 0 */
static U8 used[EXTRA];
static U32 ready,enabled,free_head,in_use,peak,full,proxies,demoted,late,twice,reserved_index;
const void*unc_image_pending;      /* the loaded image the linker is about to copy into a new record, or 0 */

static int streamed(const U8*image){return image[FLAG]||image[PARTS];}
static int slot_of(const void*image){
 UP at=(UP)image,base=(UP)extra;
 if(at<base||at>=base+sizeof(extra))return -1;
 return (int)((at-base)/REC);
}
static void start(void*pool){
 U8*kept;
 ready=1;
 for(U32 i=0;i<EXTRA;++i)next_free[i]=(U16)(i+1);
 free_head=EXTRA;                                   /* nothing offered until a position is kept back */
 kept=saved_image_alloc(pool);
 if(!kept)return;
 for(U32 i=0;i<REC;++i)kept[i]=0;
 reserved_index=saved_image_index(kept);
 if(reserved_index>=MAIN)return;
 free_head=0;enabled=1;
}

void*unc_image_alloc(void*pool){
 const U8*source=unc_image_pending;
 unc_image_pending=0;
 if(!ready)start(pool);
 if(source&&enabled&&!streamed(source)){
  if(free_head<EXTRA){
   U32 e=free_head;
   free_head=next_free[e];used[e]=1;proxy_of[e]=0;
   if(++in_use>peak)peak=in_use;
   native_ipak_stale();                              /* the game's take routine does this first, every time */
   return extra+e*REC;
  }
  ++full;
 }
 return saved_image_alloc(pool);
}

void unc_image_free(void*pool,void**header){
 U8*image=header?*header:0;
 int e=slot_of(image);
 if(e<0){saved_image_free(pool,header);return;}
 if(!used[e]){++twice;return;}
 native_stream_release(image,0);native_ipak_stale();native_ipak_clear(image);image[FLAG]=0;
 if(proxy_of[e]){
  U32 i=proxy_of[e]-1u;
  void*slot=saved_image_at(i);
  proxy_of[e]=0;proxy_extra[i]=0;--proxies;
  saved_image_free(pool,&slot);                      /* its position goes back to the game's list */
 }
 used[e]=0;next_free[e]=(U16)free_head;free_head=(U32)e;--in_use;
}

extern U8 atlas_image[0x148];
int atlas_pool_ready(void){return enabled;}
U32 unc_image_index(const void*image){
 if(image==atlas_image)return reserved_index;
 int e=slot_of(image);
 if(e<0)return saved_image_index(image);
 if(proxy_of[e])return proxy_of[e]-1u;
 if(streamed(image))++late;
 return reserved_index;
}
void*unc_image_at(U32 index){
 if(index<MAIN&&proxy_extra[index])return extra+(proxy_extra[index]-1u)*REC;
 return saved_image_at(index);
}
void*unc_image_part_at(U32 index){
 U32 image=index/3u;
 if(image<MAIN&&proxy_extra[image])return extra+(proxy_extra[image]-1u)*REC+PART0+(index%3u)*PART;
 return saved_image_part_at(index);
}

/* A second-list record that is about to hold a streamed image gets a position of its own. 1 = it has one, or it is
   not a second-list record; 0 = the game's list had none to give. */
static int promote(U8*image){
 int e=slot_of(image);
 U8*slot;U32 i;
 if(e<0||!used[e]||proxy_of[e])return 1;
 slot=saved_image_alloc(native_image_pool);
 if(!slot)return 0;
 i=saved_image_index(slot);
 if(i>=MAIN)return 0;
 slot[FLAG]=0;slot[PARTS]=0;
 proxy_extra[i]=(U16)(e+1);proxy_of[e]=(U16)(i+1u);++proxies;
 return 1;
}
static void demote(U8*image){
 native_stream_release(image,0);
 image[FLAG]=0;image[PARTS]=0;++demoted;
}
void unc_image_clone(void**from,void**to,int method){
 U8*f=from?*from:0,*t=to?*to:0;
 saved_image_clone(from,to,method);
 if(!f||!t||f==t)return;
 if(streamed(f)&&!promote(t))demote(f);              /* the game now copies f's record over t's */
 if(method==2&&streamed(t)&&!promote(f))demote(t);   /* a swap: t's record also lands in f's */
}

void*unc_link_entry(Asset*entry,int second){
 const void*before=unc_image_pending;
 void*linked;
 unc_image_pending=0;
 if(!second&&entry&&entry->type==IMAGE&&entry->header){
  const char*name=native_asset_name(entry);
  if(name&&*name!=',')unc_image_pending=entry->header;
 }
 linked=saved_link_entry(entry,second);
 unc_image_pending=before;
 return linked;
}

static char*word(char*p,const char*s){while(*s)*p++=*s++;return p;}
static char*number(char*p,U32 v){
 char digits[10];int n=0;
 do{digits[n++]=(char)('0'+v%10u);v/=10u;}while(v);
 while(n)*p++=digits[--n];
 return p;
}
const char*image_pool_status(void){
 static char text[128];
 char*p=text;
 if(!ready)return "not used yet";
 p=number(word(p,"extra="),in_use);*p++='/';p=number(p,enabled?EXTRA:0);
 p=number(word(p," peak="),peak);p=number(word(p," full="),full);p=number(word(p," own="),proxies);
 p=number(word(p," unstreamed="),demoted);p=number(word(p," late="),late);p=number(word(p," twice="),twice);
 p=number(word(p," kept="),reserved_index);
 *p=0;
 return text;
}
