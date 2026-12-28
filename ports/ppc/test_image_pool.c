/* Host test of image_pool.c (F115). The game's list is a stand-in with the game's layout rules that matter here:
   5,328 records of 0x148 bytes, the first free record handed out first, a part at +0xb8 + 0x2c * (0..2). The game's
   linker is a stand-in that takes a record and copies the loaded image into it, as the game's first pass does. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "image_pool.c"

U8 native_image_pool[16+MAIN*REC];
#define RECORD(i) (native_image_pool+16+(UP)(i)*REC)
static U8*main_free[MAIN];
static int main_free_n,link_calls,clone_calls,nest;
static char calls[256];
static const void*seen_pending,*clear_seen;
static U32 clear_index;
static const char*current_name;
static void note(char c){size_t n=strlen(calls);if(n+1<sizeof calls){calls[n]=c;calls[n+1]=0;}}   /* each check clears it first; the fill loops overrun it */
static int in_main(const void*p){return (const U8*)p>=RECORD(0)&&(const U8*)p<RECORD(MAIN);}

void*saved_image_alloc(void*pool){assert(pool==native_image_pool);note('A');return main_free_n?main_free[--main_free_n]:0;}
void saved_image_free(void*pool,void**header){U8*image=*header;assert(pool==native_image_pool&&in_main(image));note('F');image[FLAG]=0;main_free[main_free_n++]=image;}
U32 saved_image_index(const void*image){assert(in_main(image));return (U32)(((const U8*)image-RECORD(0))/REC);}
void*saved_image_at(U32 i){return RECORD(i);}
void*saved_image_part_at(U32 i){return RECORD(i/3)+PART0+(i%3)*PART;}
void saved_image_clone(void**from,void**to,int method){(void)from;(void)to;(void)method;++clone_calls;}
void native_stream_release(void*image,int wait){(void)image;assert(!wait);note('r');}
void native_ipak_stale(void){note('s');}
void native_ipak_clear(void*image){note('c');clear_seen=image;clear_index=unc_image_index(image);}
const char*native_asset_name(const Asset*asset){(void)asset;return current_name;}
static U8*load(int flag,int parts,const char*name);
void*saved_link_entry(Asset*entry,int second){
 U8*record;
 ++link_calls;seen_pending=unc_image_pending;
 if(nest){nest=0;assert(in_main(load(1,1,"inner")));}          /* a link inside a link: the outer one's image is still named afterwards */
 if(second||entry->type!=IMAGE)return 0;
 record=unc_image_alloc(native_image_pool);
 if(record)memcpy(record,entry->header,REC);
 return record;
}
static U8*load(int flag,int parts,const char*name){
 U8 source[REC];Asset entry={IMAGE,source};
 memset(source,0x5a,REC);source[FLAG]=(U8)flag;source[PARTS]=(U8)parts;
 current_name=name;
 return unc_link_entry(&entry,0);
}
static int own(const U8*image){return slot_of(image)>=0&&proxy_of[slot_of(image)];}

int main(void){
 U8*a,*b,*c,*d,*e,*t,*x,*z,*m;U32 kept,i;int n;char want[160];
 memset(native_image_pool,0xee,sizeof native_image_pool);
 for(i=0;i<MAIN;++i)main_free[i]=RECORD(MAIN-1-i);
 main_free_n=MAIN;
 assert(!strcmp(image_pool_status(),"not used yet"));

 /* ---- the first use keeps one position back, empty; an image with no parts and streaming off goes to the second list ---- */
 a=load(0,0,"plain");
 assert(a&&!in_main(a)&&slot_of(a)==0&&a[0]==0x5a&&a[REC-1]==0x5a&&main_free_n==MAIN-1&&!strcmp(calls,"As"));
 kept=unc_image_index(a);
 assert(kept==0&&reserved_index==0);
 for(i=0;i<REC;++i)assert(!RECORD(0)[i]);
 assert(RECORD(1)[0]==0xee&&unc_image_pending==0&&seen_pending!=0);

 /* ---- anything the streamer handles, a reference, and a request with no image named use the game's list ---- */
 b=load(1,3,"streamed");c=load(0,2,"parts only");d=load(2,0,"flag only");
 assert(b==RECORD(1)&&c==RECORD(2)&&d==RECORD(3)&&unc_image_index(b)==1&&unc_image_at(1)==b&&unc_image_part_at(3*1+2)==b+PART0+2*PART);
 e=load(0,0,",reference");
 assert(e==RECORD(4)&&seen_pending==0);
 t=unc_image_alloc(native_image_pool);
 assert(t==RECORD(5)&&in_use==1&&main_free_n==MAIN-6);
 {U8 source[REC]={0};Asset other={5,source},again={IMAGE,source};
  n=in_use;unc_link_entry(&other,0);assert(seen_pending==0&&in_use==(U32)n);           /* another kind of asset */
  unc_link_entry(&again,1);assert(seen_pending==0&&in_use==(U32)n&&unc_image_pending==0);}   /* the second pass takes nothing */
 nest=1;x=load(0,0,"outer");
 assert(!in_main(x)&&slot_of(x)==1&&main_free_n==MAIN-7&&unc_image_pending==0);

 /* ---- positions: the game's own for its list; the kept-back one for the second list ---- */
 assert(unc_image_index(x)==kept&&unc_image_index(d)==3&&unc_image_at(kept)==RECORD(0)&&unc_image_part_at(0)==RECORD(0)+PART0&&late==0);
 a[FLAG]=1;assert(unc_image_index(a)==kept&&late==1);a[FLAG]=0;                          /* counted, never given a position by a reader */

 /* ---- before the game copies a streamed image into a second-list record, the record gets a position of its own ---- */
 n=main_free_n;
 unc_image_clone((void**)&b,(void**)&a,1);
 assert(clone_calls==1&&own(a)&&main_free_n==n-1&&proxies==1);
 i=unc_image_index(a);
 assert(i==7&&i!=kept&&unc_image_at(i)==a&&unc_image_part_at(3*i)==a+PART0&&unc_image_part_at(3*i+1)==a+PART0+PART&&unc_image_part_at(3*i+2)==a+PART0+2*PART);
 assert(unc_image_at(i+1)==RECORD(i+1)&&unc_image_at(i-1)==RECORD(i-1)&&unc_image_part_at(3*i+3)==RECORD(i+1)+PART0&&!RECORD(i)[FLAG]&&!RECORD(i)[PARTS]);
 memcpy(a,b,REC);                                                                       /* the game's copy */
 unc_image_clone((void**)&b,(void**)&a,1);assert(proxies==1&&main_free_n==n-1&&unc_image_index(a)==i&&late==1);
 unc_image_clone((void**)&e,(void**)&x,1);assert(!own(x)&&main_free_n==n-1);            /* not streamed: nothing to do */
 unc_image_clone((void**)&x,(void**)&b,0);assert(main_free_n==n-1);                      /* into the game's list: nothing to do */
 unc_image_clone(0,0,0);unc_image_clone((void**)&a,(void**)&a,2);assert(clone_calls==6&&proxies==1);                       /* the game's handler runs every time, first */
 /* a swap moves both ways */
 unc_image_clone((void**)&x,(void**)&b,2);assert(own(x)&&proxies==2&&unc_image_index(x)==8);   /* b's image lands in x's record */
 z=load(0,0,"second plain");assert(slot_of(z)==2);
 unc_image_clone((void**)&c,(void**)&z,2);assert(own(z)&&proxies==3&&unc_image_index(z)==9);   /* c's image lands in z's record */

 /* ---- giving a second-list record back: the game's four steps, its own position returned, the record reused ---- */
 calls[0]=0;n=main_free_n;
 unc_image_free(native_image_pool,(void**)&a);
 assert(!strcmp(calls,"rscF")&&clear_seen==a&&clear_index==i&&!a[FLAG]&&proxies==2&&main_free_n==n+1&&unc_image_at(i)==RECORD(i)&&unc_image_part_at(3*i+1)==RECORD(i)+PART0+PART);
 calls[0]=0;unc_image_free(native_image_pool,(void**)&a);assert(!calls[0]&&twice==1&&main_free_n==n+1);   /* given back twice: ignored, counted */
 assert(load(0,0,"reuse")==a&&!own(a)&&unc_image_index(a)==kept);
 calls[0]=0;unc_image_free(native_image_pool,(void**)&d);assert(!strcmp(calls,"F")&&main_free_n==n+2);      /* the game's list: the game's routine alone */
 calls[0]=0;unc_image_free(native_image_pool,(void**)&z);assert(!strcmp(calls,"rscF")&&proxies==1);
 calls[0]=0;z=load(0,0,"again");unc_image_free(native_image_pool,(void**)&z);assert(!strcmp(calls,"srsc"));     /* no position of its own: nothing goes back to the game's list */

 /* ---- the second list full: the game's list takes the rest ---- */
 for(n=0;;++n){m=load(0,0,"fill");assert(m);if(in_main(m))break;}
 assert(in_use==EXTRA&&full==1&&peak==EXTRA&&n==(int)EXTRA-2);
 snprintf(want,sizeof want,"extra=%d/%d peak=%d full=1 own=1 unstreamed=0 late=1 twice=1 kept=0",EXTRA,EXTRA,EXTRA);
 assert(!strcmp(image_pool_status(),want));

 /* ---- the game's list empty as well: no record, as in the game; a streamed image bound for the second list is made unstreamed ---- */
 while(main_free_n)assert(load(1,1,"streamed fill"));
 assert(!load(1,1,"one too many")&&!load(0,0,"one too many"));
 m=RECORD(100);m[FLAG]=1;m[PARTS]=2;z=extra+5*REC;
 assert(used[5]&&!own(z));
 calls[0]=0;unc_image_clone((void**)&m,(void**)&z,1);
 assert(!own(z)&&demoted==1&&!m[FLAG]&&!m[PARTS]&&!strcmp(calls,"Ar"));
 m[FLAG]=1;z=extra+6*REC;
 unc_image_clone((void**)&z,(void**)&m,2);assert(!own(z)&&demoted==2&&!m[FLAG]);
 assert(strstr(image_pool_status()," unstreamed=2 "));
 puts("PASS: image lists (F115): second list, kept-back position, own positions, give back, both lists full");
 return 0;
}

unsigned char atlas_image[0x148];
