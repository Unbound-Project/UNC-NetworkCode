/* Offline family-2 implementation. Caller owns the immutable, committed roster
 * and separate buffers for held and pending snapshots. No global save storage
 * is reserved in the follower RPL. All native calls require an explicit adapter. */
#include "unc_checkpoint.h"
#include "unc_mig_crypto.h"

static const U8 prefix[CK_PREFIX]={'U','N','C','F',2,2,1,0,0xd5,0xad,0xab,0x69,0,0,0,0};
static U32 big(const U8*p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
static int text_equal(const char*a,const char*b,U32 size){
 for(U32 i=0;i<size;i++){if(a[i]!=b[i])return 0;if(!a[i])return 1;}
 return 0;
}
int ck_listing_equal(const CkListing*a,const CkListing*b){
 #define TEXT(k) text_equal(a->k,b->k,sizeof(a->k))
 return a&&b&&a->advertised==b->advertised&&a->locked==b->locked&&a->modified==b->modified&&
        a->unlock==b->unlock&&a->zm==b->zm&&a->players==b->players&&a->capacity==b->capacity&&
        TEXT(name)&&TEXT(pin)&&TEXT(playlist)&&TEXT(revision)&&TEXT(map)&&TEXT(mode)&&TEXT(location)&&TEXT(group);
 #undef TEXT
}
static U32 count(U32 mask){
 U32 n=0;while(mask){mask&=mask-1;++n;}return n;
}
static int allowed(const CkPlan*p){
 if(!p||!p->session||!p->serial||!p->epoch||p->epoch==~0u||!p->election||p->donor>=CK_SLOTS||
    !p->voters||!p->candidates||(p->voters&~p->mask)||(p->candidates&~p->voters)||
    !(p->mask>>p->donor&1)||(p->voters>>p->donor&1))return 0;
 const CkListing*l=&p->listing;
 if(!ck_listing_equal(l,l)||!l->map[0]||!l->mode[0]||l->capacity>(l->zm?8:CK_SLOTS)||
    !l->capacity||p->mask>>l->capacity||l->players!=count(p->mask)||l->locked>1||
    l->modified>1||l->unlock>1||l->zm>1||l->advertised>1||(l->unlock&&(!l->modified||l->zm)))return 0;
 if(l->locked){
  if(l->pin[4])return 0;
  for(int i=0;i<4;++i)if(l->pin[i]<'0'||l->pin[i]>'9')return 0;
 }else if(l->pin[0])return 0;
 for(U32 i=0;i<l->capacity;++i)if(p->mask>>i&1){
  const CkSeat*s=&p->seat[i];
  if(!s->id||!s->port||s->port>65535||!mig_private_ip(s->ip)||
     (s->role!=2&&s->role!=3)||(s->family!=1&&s->family!=2))return 0;
  if((i==p->donor||(p->candidates>>i&1))&&(s->family!=2||s->role!=3))return 0;
  U32 nz=0;for(int k=0;k<16;k++)nz|=s->token[k];if(!nz)return 0;
  for(U32 j=0;j<i;++j)if(p->mask>>j&1){
   const CkSeat*t=&p->seat[j];
   if(s->id==t->id||(s->ip==t->ip&&s->port==t->port)||same(s->token,t->token,16))return 0;
  }
 }
 return 1;
}
static int identical(const CkPlan*a,const CkPlan*b){
 if(!allowed(b)||a->session!=b->session||a->epoch!=b->epoch||a->serial!=b->serial||
    a->migration_count!=b->migration_count||a->map_crc!=b->map_crc||a->script_crc[0]!=b->script_crc[0]||a->script_crc[1]!=b->script_crc[1]||
    a->script_crc[2]!=b->script_crc[2]||
    a->election!=b->election||a->donor!=b->donor||a->voters!=b->voters||a->mask!=b->mask||
    a->candidates!=b->candidates||!ck_listing_equal(&a->listing,&b->listing))return 0;
 for(U32 i=0;i<CK_SLOTS;i++)if(a->mask>>i&1){
  const CkSeat*s=&a->seat[i],*t=&b->seat[i];
  if(s->ip!=t->ip||s->port!=t->port||s->id!=t->id||s->role!=t->role||
     s->family!=t->family||!same(s->token,t->token,16))return 0;
 }
 return 1;
}
int ck_navigation(int zm,int writing,U32*record,int*keep_map){
 if(!record||!keep_map)return 0;
 if(writing&&zm)*record=0xffffffffu;
 *keep_map=*record==0xffffffffu;
 return !*keep_map||zm;
}
/* Seven MemFile segments, each prefixed by its inclusive byte count. Each
   compressed block inside a segment counts only the bytes after its length.
   This checks the envelope before the map-aware schema validator sees it. */
static int segments(const U8*body,U32 size){
 U32 cursor=0;
 for(int index=0;index<7;index++){
  if(size-cursor<4)return 0;
  U32 span=big(body+cursor);
  if(span<4||span>size-cursor||(index==6&&span==4))return 0;
  U32 end=cursor+span;
  cursor+=4;
  while(cursor<end){
   if(end-cursor<4)return 0;
   U32 bytes=big(body+cursor);cursor+=4;
   if(!bytes||bytes>end-cursor)return 0;
   cursor+=bytes;
  }
 }
 return cursor==size;
}
static int validate(CkTransfer*t,const CkEngine*e){
 if(!e||!e->checksum||!e->validate||!t||!t->bytes||t->total<=CK_HEADER+CK_PREFIX||
    t->total>t->capacity||t->total>CK_LIMIT||!same(t->bytes,prefix,CK_PREFIX))return 0;
 const U8*h=t->bytes+CK_PREFIX;
 U32 size=t->total-CK_HEADER-CK_PREFIX;
 if(big(h)!=0x49||big(h+4)!=t->plan.map_crc||big(h+12)!=t->plan.migration_count||big(h+0x10)||big(h+0x434)||
    big(h+0x2b0)!=0x81f||big(h+0x45c)!=size||!segments(h+CK_HEADER,size))return 0;
 for(int i=0;i<3;i++)if(big(h+0x14+4*i)!=t->plan.script_crc[i])return 0;
 return text_equal((const char*)h+0x20,t->plan.listing.map,sizeof t->plan.listing.map)&&
        text_equal((const char*)h+0x1a0,t->plan.listing.mode,sizeof t->plan.listing.mode)&&
        big(h+8)==e->checksum(h+CK_HEADER,size,0)&&e->validate(h,size+CK_HEADER,&t->plan);
}
static int finish(CkTransfer*t,const CkEngine*e){
 if(!validate(t,e)){t->stage=CK_FAILED;return 0;}
 t->stage=CK_STAGED;return 1;
}
int ck_begin(CkTransfer*t,U8*storage,U32 capacity,U32 total,const CkPlan*p,U32 now){
 if(!t||!storage||total<=CK_HEADER+CK_PREFIX||total>capacity||total>CK_LIMIT||
    !allowed(p)||t->stage==CK_RESTORING||t->stage==CK_RUNNING)return 0;
 t->bytes=storage;t->capacity=capacity;t->total=total;t->plan=*p;
 t->born=now;t->stage=CK_ASSEMBLING;t->received=t->admitted=0;
 for(U32 i=0;i<sizeof t->present;++i)t->present[i]=0;
 return 1;
}
int ck_capture(CkTransfer*t,U8*buf,U32 cap,const CkPlan*p,U32 now,const CkEngine*e){
 if(!e||!e->capture||!ck_begin(t,buf,cap,CK_HEADER+CK_PREFIX+1,p,now))return 0;
 for(int i=0;i<CK_PREFIX;++i)buf[i]=prefix[i];
 CkSaveView v={0};
 if(!e->capture(p,&v)||v.overflow||!v.header||!v.body||!v.used||
    v.used>v.capacity||v.used>CK_BODY||v.used>cap-CK_HEADER-CK_PREFIX||big(v.header+0x45c)!=v.used){
  t->stage=CK_FAILED;return 0;
 }
 for(U32 i=0;i<CK_HEADER;++i)buf[CK_PREFIX+i]=v.header[i];
 for(U32 i=0;i<v.used;++i)buf[CK_PREFIX+CK_HEADER+i]=v.body[i];
 t->total=t->received=CK_HEADER+v.used+CK_PREFIX;
 return finish(t,e);
}
int ck_chunk(CkTransfer*t,U64 session,U32 epoch,U32 serial,U32 sender,U32 offset,
             const U8*data,U32 size,U32 now,const CkEngine*e){
 if(!t||t->stage!=CK_ASSEMBLING||!data||t->plan.session!=session||t->plan.epoch!=epoch||
    t->plan.serial!=serial||t->plan.donor!=sender||now-t->born>CK_AGE||
    offset%CK_CHUNK||offset>=t->total)return 0;
 U32 remain=t->total-offset,index=offset/CK_CHUNK;
 if(size!=(remain<CK_CHUNK?remain:CK_CHUNK))return 0;
 U8*word=t->present+(index>>3),bit=(U8)(1u<<(index&7));
 if(*word&bit)return same(data,t->bytes+offset,size);
 for(U32 i=0;i<size;++i)t->bytes[offset+i]=data[i];
 *word|=bit;t->received+=size;
 return t->received<t->total||finish(t,e);
}
int ck_takeover(CkTransfer*t,const CkPlan*committed,U32 winner,U32 votes,U32 allocated,U32 now,const CkEngine*e){
 if(!t||t->stage!=CK_STAGED||winner>=CK_SLOTS||!identical(&t->plan,committed)||
    now-t->born>CK_AGE||!(t->plan.candidates>>winner&1)||(votes&~t->plan.voters)||
    !(votes>>winner&1)||count(votes)*2<=count(t->plan.voters)||!validate(t,e))return 0;
 const CkListing*l=&t->plan.listing;
 U32 limit=allocated<l->capacity?allocated:l->capacity;
 if(!limit||(t->plan.mask>>limit)||!e->restore||!e->abort_restore||!e->callback||
    !e->next_epoch||(l->advertised&&!e->advertise)||(l->zm&&(!e->pause_zombies||!e->protect)))return 0;
 t->stage=CK_RESTORING;
 if(!e->restore(t->bytes+CK_PREFIX,t->total-CK_PREFIX,limit,&t->plan))goto fail;
 if(l->zm){
  if(!e->pause_zombies())goto fail;
  for(U32 i=0;i<limit;++i)if((t->plan.mask>>i&1)&&i!=t->plan.donor&&!e->protect(i))goto fail;
 }
 /* The script callback starts the countdown that releases the temporary protections. */
 if(!e->callback()||(l->advertised&&!e->advertise(l))||!e->next_epoch(t->plan.epoch+1))goto fail;
 t->winner=winner;t->loaded_at=now;t->stage=CK_RUNNING;return 1;
fail:
 e->abort_restore();t->stage=CK_FAILED;return 0;
}
int ck_admit(CkTransfer*t,U32 slot,U64 id,U32 ip,U32 port,U32 challenge,U32 connection,const U8*proof,U32 now){
 if(!t||t->stage!=CK_RUNNING||slot>=CK_SLOTS||slot==t->winner||slot==t->plan.donor||
    !connection||!proof||now-t->loaded_at>CK_READY||!(t->plan.mask>>slot&1))return 0;
 const CkSeat*s=&t->plan.seat[slot];
 if(s->id!=id||s->ip!=ip||s->port!=port)return 0;
 U8 msg[40]={'u','n','c','m','i','g','1'},mac[16];
 wr64(msg+7,t->plan.session);wr32(msg+15,t->plan.epoch);msg[19]=(U8)slot;
 wr64(msg+20,id);wr32(msg+28,challenge);wr64(msg+32,t->plan.seat[t->winner].id);
 hmac16(s->token,16,msg,sizeof(msg),0,0,mac);
 if(!same(mac,proof,16))return 0;
 if(t->admitted>>slot&1)return t->connection[slot]==connection;
 for(U32 i=0;i<CK_SLOTS;i++)if((t->admitted>>i&1)&&t->connection[i]==connection)return 0;
 t->connection[slot]=connection;t->admitted|=1u<<slot;return 1;
}
int ck_depart(CkDonor*d,const CkTransfer*t,int action,U32 winner,U32 now){
 if(!d||d->fenced||!t||t->stage!=CK_STAGED||now-t->born>CK_AGE||
    (action!=CK_QUIT&&action!=CK_LEAVE_GAME)||(action==CK_LEAVE_GAME&&!t->plan.listing.playlist[0])||
    winner>=CK_SLOTS||!(t->plan.candidates>>winner&1))return 0;
 d->fenced=1;d->started=now;d->quit=action==CK_QUIT;d->session=t->plan.session;
 d->epoch=t->plan.epoch;d->winner=t->plan.seat[winner].id;return 1;
}
/* 1 asks the main loop to keep polling standby only. Never resume a fenced server. */
int ck_drain(CkDonor*d,U64 session,U32 epoch,U64 ready,U32 now){
 if(!d||!d->fenced||d->fenced==2)return 0;
 if(now-d->started>=CK_ELECTION||(session==d->session&&epoch==d->epoch&&ready==d->winner)){
  d->fenced=2;return 0;
 }
 return 1;
}
