/* UI3. The loose image and the LUI cell handles live in module memory.
   Only a validated one-texture UI material goes to the renderer. Its
   technique and state remain owned by the original loaded UI zone.
   No global DB entry, filename derived from a peer, or texture replacement. */
typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;
typedef __UINTPTR_TYPE__ Addr;
extern void *memcpy(void *,const void *,__SIZE_TYPE__);
extern void *memset(void *,int,__SIZE_TYPE__);
extern int Sys_IsMainThread(void),menu_script_ready(void),atlas_pool_ready(void);
extern void *native_lui_state;
extern int map_fs_enter(void);
extern void map_fs_leave(void),*map_fs_client(void),*map_fs_command(void);
extern int sdc_open_file(void*,void*,const char*,const char*,int*,int);
extern int FSReadFile(void*,void*,void*,U32,U32,int,U32,int),FSCloseFile(void*,void*,int,int);
extern void GX2CalcSurfaceSizeAndAlignment(void*),GX2InitTextureRegs(void*);
extern void DCFlushRange(void*,U32),GX2Invalidate(int,void*,U32);
extern int native_asset_exists(int,const char*),native_asset_default(int,const char*);
extern void *native_find_asset(int,const char*,int,int);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern int atlas_native_register(const char*,void**);
extern void atlas_native_quad(void*,int,const void*,const void*,const void*,int);

#include "port_target.h"
#define ATLAS_NAME "menu_unc_platforms"
#ifndef ATLAS_PTR
#define ATLAS_PTR(p) ((U32)(Addr)(p))
#define ATLAS_ADDR(p) ((U8*)(Addr)(p))
#define ATLAS_VALID(p) ((Addr)(p)>=0x10000000u && (Addr)(p)<0x50000000u && !((Addr)(p)&3))
#define ATLAS_STRING(p) ((Addr)(p)>=0x10000000u && (Addr)(p)<0x50000000u-64)
#endif
enum {WIDTH=256,BYTES=65536,ALIGN=8192,CELLS=12,FULL=11,MAT=104,TEX=16};
#define WORD(p,o) (*(U32*)((U8*)(p)+(o)))
#define HALF(p,o) (*(U16*)((U8*)(p)+(o)))
static const char name[]=ATLAS_NAME;
static U8 storage[BYTES+ALIGN-1] __attribute__((aligned(64)));
U8 atlas_image[0x148] __attribute__((aligned(32)));
static U8 header[64] __attribute__((aligned(64)));
static int pixels_ready;
/* A bounded, main-thread-only summary. Render callbacks only increment
   counters until they reach the cap. No user, host or peer information. */
static const char *stage="start";
static int fs_result;
static unsigned selected,registrations,draws,rejected,reported,check_frames;
static void record(unsigned *count){
 unsigned n=__atomic_load_n(count,__ATOMIC_RELAXED);
 if(n<99)__atomic_compare_exchange_n(count,&n,n+1,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED);
}
static char *number(char *p,char tag,unsigned x,int negative){
 char buf[10];unsigned i=0;
 *p++=' ';*p++=tag;
 if(negative){*p++='-';x=0u-x;}
 do{buf[i++]=(char)('0'+x%10);x/=10;}while(x);
 while(i)*p++=buf[--i];
 return p;
}
static void report(int force){
 unsigned r=__atomic_load_n(&registrations,__ATOMIC_RELAXED);
 unsigned d=__atomic_load_n(&draws,__ATOMIC_RELAXED);
 unsigned k=__atomic_load_n(&rejected,__ATOMIC_RELAXED);
 unsigned state=r|(d<<8)|(k<<16);
 if(!force && reported==state)return;
 reported=state;
 char buf[128],*p=buf;
 for(const char *s=stage;*s;++s)*p++=*s;
 p=number(p,'F',(unsigned)fs_result,fs_result<0);
 p=number(p,'A',WORD(atlas_image,56),0);
 p=number(p,'P',WORD(atlas_image,60),0);
 p=number(p,'S',WORD(atlas_image,52)>>16,0);
 p=number(p,'M',selected,0);
 p=number(p,'R',r,0);p=number(p,'D',d,0);p=number(p,'K',k,0);
 *p=0;
 Dvar_SetFromStringByName("ub_unc_atlas_status",buf);
}
static U32 be32(const U8 *p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
static int slot_header(const U8 *p){
 static const U32 values[]={0x55424931,WIDTH,WIDTH,1,0x32,4,BYTES,0};
 for(unsigned i=0;i<8;++i)if(be32(p+4*i)!=values[i])return 0;
 return 1;
}
/* UBI1 is also used by map_image.c. The file consists of a big-endian
   32-byte descriptor and exactly one tiled level. Never upload the header.
   Once published, no loader path can write the pixel buffer again. */
static int read_pixels(U8 *dst){
 stage="busy";
 if(!map_fs_enter())return -1;
 void *client=map_fs_client(),*block=map_fs_command();
 int fd=-1,ok=0;
 stage="open";
 fs_result=sdc_open_file(client,block,"/vol/content/" ATLAS_NAME ".ub","r",&fd,-1);
 if(!fs_result){
  do{
   stage="head";
   fs_result=FSReadFile(client,block,header,1,32,fd,0,-1);
   if(fs_result!=32 || !slot_header(header))break;
   stage="data1";fs_result=FSReadFile(client,block,dst,1,32768,fd,0,-1);
   if(fs_result!=32768)break;
   stage="data2";fs_result=FSReadFile(client,block,dst+32768,1,32768,fd,0,-1);
   if(fs_result!=32768)break;
   stage="end";fs_result=FSReadFile(client,block,header,1,1,fd,0,-1);
   ok=fs_result==0 || fs_result==-2; /* Cafe FS_STATUS_END */
   if(ok)fs_result=0;
  }while(0);
  int close=FSCloseFile(client,block,fd,-1);
  if(close){fs_result=close;stage="close";ok=0;}
 }
 map_fs_leave();
 return ok;
}
/* The upper swizzle halfword holds first non-macro mip metadata. Stock
   Cafe single-level 2D tiled BC images use 13 (no transition). Accept
   that and zero/one, while requiring zero lower pipe/bank bits. */
static int surface_ok(const U32 *s){
 return s[0]==1 && s[1]==WIDTH && s[2]==WIDTH && s[3]==1 && s[4]==1 &&
        s[5]==0x32 && !s[6] && s[7]==1 && s[8]==BYTES && !s[10] &&
        s[12]==4 && (s[13]==0 || s[13]==0x10000 || s[13]==0xd0000) &&
        s[14]>=256 && s[14]<=ALIGN && !(s[14]&(s[14]-1)) && s[15]==64;
}
static int load_pixels(void){
 if(pixels_ready)return 1;
 stage="gx2";fs_result=0;
 U8 *pixels=(U8*)(((Addr)storage+ALIGN-1)&~(Addr)(ALIGN-1));
 U32 *s=(U32*)atlas_image;
 memset(atlas_image,0,sizeof atlas_image);
 s[0]=1;s[1]=WIDTH;s[2]=WIDTH;s[3]=1;s[4]=1;s[5]=0x32;s[7]=1;s[12]=4;
 s[30]=1;s[32]=1;s[33]=0x00010203; /* native T6 format 9, table 10164e1c */
 GX2CalcSurfaceSizeAndAlignment(s);
 if(!surface_ok(s) || ((Addr)pixels&(s[14]-1)))return 0;
 int result=read_pixels(pixels);
 if(result!=1)return result;
 s[9]=ATLAS_PTR(pixels);
 /* One level, no mip buffer. Follow Image_AllocPixels_Wiiu and ffbuild. */
 s[11]=ATLAS_PTR(pixels+BYTES);
 stage="regs";GX2InitTextureRegs(s);
 if(!surface_ok(s) || s[9]!=ATLAS_PTR(pixels) || !s[9] ||
    s[29] || s[30]!=1 || s[31] || s[32]!=1 || s[33]!=0x00010203)return 0;
 atlas_image[0x9c]=3;
 WORD(atlas_image,0xa0)=BYTES;
 HALF(atlas_image,0xa4)=WIDTH;HALF(atlas_image,0xa6)=WIDTH;HALF(atlas_image,0xa8)=1;
 atlas_image[0xaa]=1;
 WORD(atlas_image,0xb0)=s[9];WORD(atlas_image,0xb4)=9;
 WORD(atlas_image,0x140)=ATLAS_PTR(name);
 U32 hash=0;
 for(unsigned i=0;name[i];++i)hash=hash*33u^((U8)name[i]|32u);
 WORD(atlas_image,0x144)=hash;
 DCFlushRange(pixels,BYTES);
 GX2Invalidate(2,pixels,BYTES);
 pixels_ready=1;
 return 1;
}

/* Each live binding owns the material and color-map descriptor. Copying
   that descriptor retains the UI sampler. The original is never changed.
   DB material records are fixed pool slots. Avoid chasing any zone pointer
   when verifying an old slot after unload or replacement. */
typedef struct {
 U8 material[MAT],texture[TEX];
 const U8 *source;
 const void *vm;
 U32 sourceName,sourceTable,generation;
} Binding;
static Binding bindings[2] __attribute__((aligned(32)));
static Binding *active;
static unsigned next_binding,wait_frames,generation,last_generation;
static unsigned file_failures,vm_frames;
static const void *pending_vm;
static int published=-1;
static int equal(const char *a,const char *b){
 while(*a && *a==*b){++a;++b;}
 return *a==*b;
}
static int current(const Binding *b){
 if(b->generation!=__atomic_load_n(&generation,__ATOMIC_ACQUIRE) || !b->vm || b->vm!=native_lui_state)return 0;
 const U8 *m=b->source;
 return WORD(m,0)==b->sourceName && WORD(m,4)==WORD(b->material,4) && m[0x48]==1 &&
        WORD(m,0x54)==b->sourceTable && WORD(m,0x50)==WORD(b->material,0x50) &&
        WORD(m,0x58)==WORD(b->material,0x58) && WORD(m,0x5c)==WORD(b->material,0x5c) &&
        WORD(m,0x60)==WORD(b->material,0x60);
}
static int bind_template(Binding *b,const char *key){
 if(!native_asset_exists(6,key))return 0;
 stage="default";
 if(native_asset_default(6,key))return 0;
 stage="mat";
 const U8 *m=native_find_asset(6,key,0,-1);
 if(!ATLAS_VALID(m) || m[0x48]!=1)return 0;
 const U8 *table=ATLAS_ADDR(WORD(m,0x54)),*tech=ATLAS_ADDR(WORD(m,0x50));
 const char *actual=(const char*)ATLAS_ADDR(WORD(m,0));
 stage="name";
 if(!ATLAS_STRING(actual) || !equal(actual,key))return 0;
 stage="texture";
 if(!ATLAS_VALID(table) || !ATLAS_VALID(ATLAS_ADDR(WORD(table,12))))return 0;
 stage="tech";
 if(!ATLAS_VALID(tech) || !ATLAS_VALID(ATLAS_ADDR(WORD(tech,0x10))))return 0;
 stage="states";
 if(!ATLAS_VALID(ATLAS_ADDR(WORD(m,0x5c))))return 0;
 stage="stale";
 b->source=m;
 b->sourceName=WORD(m,0);b->sourceTable=WORD(m,0x54);
 memcpy(b->material,m,MAT);
 memcpy(b->texture,table,TEX);
 WORD(b->material,0)=ATLAS_PTR(name);
 WORD(b->material,0x54)=ATLAS_PTR(b->texture);
 WORD(b->texture,12)=ATLAS_PTR(atlas_image);
 return current(b) && ATLAS_ADDR(WORD(b->material,0x54))==b->texture &&
        ATLAS_ADDR(WORD(b->texture,12))==atlas_image && WORD(atlas_image,0x24)!=0 &&
        !atlas_image[0xab] && !atlas_image[0x13c];
}
static void publish(int ready){
 if(ready!=published){
  if(ready)Dvar_SetFromStringByName("ub_unc_local_plat",UNC_PLAYER_ID);
  Dvar_SetFromStringByName("ub_unc_atlas",ready?"1":"0");
  published=ready;
 }
 report(1);
}
void atlas_detach(void){
 __atomic_fetch_add(&generation,1u,__ATOMIC_ACQ_REL);
 __atomic_store_n(&active,(Binding*)0,__ATOMIC_RELEASE);
 if(Sys_IsMainThread() && published==1){stage="detach";publish(0);}
}
static void refresh(void){
 unsigned epoch=__atomic_load_n(&generation,__ATOMIC_ACQUIRE);
 if(last_generation!=epoch || pending_vm!=native_lui_state){
  last_generation=epoch;published=-1;wait_frames=0;file_failures=0;
  pending_vm=native_lui_state;vm_frames=0;
 }
 if(wait_frames){if(wait_frames!=~0u)--wait_frames;return;}
 selected=0;
 if(!native_lui_state || !atlas_pool_ready()){
  stage=native_lui_state?"pool":"vm";publish(0);wait_frames=30;return;
 }
 int loaded=load_pixels();
 if(loaded!=1){
  publish(0);
  /* Do not poll a missing optional file on every frame. Retry twice to
     tolerate transient mount/content availability, then wait for reload. */
  wait_frames=loaded<0?8:++file_failures==1?60:file_failures==2?240:~0u;
  return;
 }
 Binding *b=&bindings[next_binding&1];
 b->generation=epoch;
 b->vm=native_lui_state;
 stage="absent";
 if(bind_template(b,"menu_mp_lobby_locked"))selected=1;
 else if(bind_template(b,"ui_arrow_right"))selected=2;
 else if(bind_template(b,"white"))selected=3;
 else{
  publish(0);wait_frames=120;return;
 }
 ++next_binding;
 __atomic_store_n(&active,b,__ATOMIC_RELEASE);
 if(epoch!=__atomic_load_n(&generation,__ATOMIC_ACQUIRE)){
  __atomic_store_n(&active,(Binding*)0,__ATOMIC_RELEASE);
  publish(0);return;
 }
 stage="ready";check_frames=0;publish(1);
}
void atlas_enter(void){
 atlas_detach();
 if(Sys_IsMainThread())refresh();
}
void atlas_frame(void){
 if(!Sys_IsMainThread())return;
 Binding *b=__atomic_load_n(&active,__ATOMIC_ACQUIRE);
 if(b && current(b)){
  if(++check_frames>=30){check_frames=0;report(0);}
  return;
 }
 if(b){
  __atomic_compare_exchange_n(&active,&b,(Binding*)0,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
  stage="stale";publish(0);
 }
 /* The UI can create a VM before the modsmenu callback is observable.
    Let a stable VM warm up without depending on the script's return value. */
 if(!menu_script_ready()){
  if(!native_lui_state)return;
  unsigned epoch=__atomic_load_n(&generation,__ATOMIC_ACQUIRE);
  if(pending_vm!=native_lui_state || last_generation!=epoch){
   pending_vm=native_lui_state;last_generation=epoch;vm_frames=0;
   wait_frames=0;file_failures=0;published=-1;stage="warm";publish(0);
  }
  if(vm_frames<8){++vm_frames;return;}
 }
 refresh();
}

/* Opaque LUI image keys. LUIElement_SetImage stores the pointer and dirties
   the cached quad. DrawRectangle tests flags at +4 before dispatch. Its
   immediate and cached calls both lower the key to the one real material.
   The keys themselves never hold or forward any zone pointers. */
typedef struct { U32 label,flags,pad[24]; } Cell;
static Cell cells[CELLS+1];
static Binding *live_binding(void){
 Binding *b=__atomic_load_n(&active,__ATOMIC_ACQUIRE);
 if(!b || current(b))return b;
 __atomic_compare_exchange_n(&active,&b,(Binding*)0,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
 return 0;
}
static int key_index(const char *key){
 unsigned i=0;
 for(;name[i];++i)if(name[i]!=key[i])return -1;
 if(!key[i])return FULL;
 if(key[i++]!='_')return -1;
 if(key[i]=='h' && key[i+1]=='a' && key[i+2]=='n' && key[i+3]=='d' && !key[i+4])return 12;
 if(key[i]>='0' && key[i]<='9' && !key[i+1])return key[i]-'0';
 if(key[i]=='1' && key[i+1]=='0' && !key[i+2])return 10;
 return -2;
}
int atlas_register(const char *key,void **out){
 int i=key?key_index(key):-1;
 if(i==-1)return atlas_native_register(key,out);
 if(!out)return 0;
 *out=0;
 Binding *b=live_binding();
 if(i<0 || !b)return 0;
 cells[i].label=ATLAS_PTR(name);
 cells[i].flags=WORD(b->material,4);
 *out=&cells[i];
 record(&registrations);
 return 1;
}
/* Native UI commands immediately copy 48 bytes of positions, 32 bytes of
   UVs and 4 bytes of packed color per quad. Translate into bounded local
   storage so repeated replay never remaps a cached UV a second time.
   Keep stack allocation and validity checks off the ordinary UI path. */
static __attribute__((noinline)) void submit_cell(Addr off,int n,const U8 *xyz,
                                                 const float *uv,const U8 *color,int layer){
 Binding *b=live_binding();
 if(!b || n<=0 || n>32767 || !xyz || !uv || !color || off%sizeof(Cell)){
  record(&rejected);return;
 }
 unsigned i=(unsigned)(off/sizeof(Cell));
 record(&draws);
 if(i==FULL){atlas_native_quad(b->material,n,xyz,uv,color,layer);return;}
 const float u=(float)(i&3)*0.25f+0.5f/256.0f;
 const float v=(float)(i>>2)*0.25f+0.5f/256.0f;
 const float span=63.0f/256.0f;
 enum { CHUNK=8 };
 float mapped[CHUNK*8];
 while(n){
  int count=n>CHUNK?CHUNK:n;
  for(int j=0;j<count*8;j+=2){
   mapped[j]=u+uv[j]*span;
   mapped[j+1]=v+uv[j+1]*span;
  }
  atlas_native_quad(b->material,count,xyz,mapped,color,layer);
  n-=count;
  if(!n)break;
  xyz+=count*48;uv+=count*8;color+=count*4;
 }
}
void atlas_quad(void *key,int n,const void *xyz,const void *uv,const void *color,int layer){
 Addr off=(Addr)key-(Addr)cells;
 if(off>=sizeof cells){
  atlas_native_quad(key,n,xyz,uv,color,layer);
  return;
 }
 submit_cell(off,n,xyz,uv,color,layer);
}
